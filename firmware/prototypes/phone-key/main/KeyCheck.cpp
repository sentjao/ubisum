#include "KeyCheck.h"
#include "KeyStore.h"

#include <cinttypes>
#include <cstdio>
#include <cstring>

#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "psa/crypto.h"

#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

extern "C" void ble_store_config_init(void);

namespace phonekey::KeyCheck {

namespace {

// ---------------------------------------------------------------------------
// Constants

constexpr size_t   kNonceLen     = 16;
constexpr size_t   kResponseLen  = 32;   // HMAC-SHA256
constexpr uint16_t kAdvItvlUnits = 48;   // 48 * 0.625 ms = 30 ms; fast, to help the phone
constexpr uint32_t kDisconnectDelayUs = 200'000;  // let the write response leave first
constexpr uint32_t kPairDisconnectDelayUs = 1'000'000;  // let the phone finish its side of bonding
// v0.6: the nonce is pushed to the phone as a notification once the link is
// encrypted, and pushed again until the phone answers. The phone sends no
// request before that, so it cannot race the encryption (17.10 / 25.10:
// a read in that window could hang until the 30 s limit). Repeats cover a
// notification that arrived before the phone had registered for it.
constexpr uint64_t kNonceRepeatUs = 300'000;
constexpr uint8_t  kAttErrKeyBad = 0x80;  // application error: HMAC mismatch

// Controller-generated resolvable private address; identity = public MAC.
constexpr uint8_t kOwnAddrType = BLE_OWN_ADDR_RPA_PUBLIC_DEFAULT;

// Random 128-bit UUIDs, unrelated to any product name. Seen only after
// connecting: the check advertisement carries no UUID (HLD 10.1).
// a144dffb-9535-4b9c-a60c-be34e2cdbb50
const ble_uuid128_t kServiceUuid = BLE_UUID128_INIT(
    0x50, 0xbb, 0xcd, 0xe2, 0x34, 0xbe, 0x0c, 0xa6,
    0x9c, 0x4b, 0x35, 0x95, 0xfb, 0xdf, 0x44, 0xa1);
// 15b39ab7-8ad5-4f23-a739-866410bb09fe
const ble_uuid128_t kNonceUuid = BLE_UUID128_INIT(
    0xfe, 0x09, 0xbb, 0x10, 0x64, 0x86, 0x39, 0xa7,
    0x23, 0x4f, 0xd5, 0x8a, 0xb7, 0x9a, 0xb3, 0x15);
// 91176494-8f4d-4c86-a4a6-d3f1daf52e25. Notify only, no read, no encryption
// flag: the client configuration descriptor then needs no encryption either,
// so an iPhone may subscribe before the link is encrypted without racing it.
// The nonce itself is sent only over an encrypted link (sendNonce()).
const ble_uuid128_t kNonceNotifyUuid = BLE_UUID128_INIT(
    0x25, 0x2e, 0xf5, 0xda, 0xf1, 0xd3, 0xa6, 0xa4,
    0x86, 0x4c, 0x4d, 0x8f, 0x94, 0x64, 0x17, 0x91);
// 9f8f431e-424e-4bc6-983f-ee3800018e28
const ble_uuid128_t kResponseUuid = BLE_UUID128_INIT(
    0x28, 0x8e, 0x01, 0x00, 0x38, 0xee, 0x3f, 0x98,
    0xc6, 0x4b, 0x4e, 0x42, 0x1e, 0x43, 0x8f, 0x9f);

// ---------------------------------------------------------------------------
// State. Touched by the NimBLE host task (GAP/GATT callbacks) and by the
// console / loop tasks (start, stop), so guarded by one recursive mutex.

enum class Mode { Idle, Pairing, Checking };

SemaphoreHandle_t s_lock;
SemaphoreHandle_t s_done;          // given when a check ends
esp_timer_handle_t s_disconnectTimer;
esp_timer_handle_t s_limitTimer;   // keyCheckLimitS, independent of advertising
esp_timer_handle_t s_nonceTimer;   // repeats the nonce notification

Mode     s_mode = Mode::Idle;
uint16_t s_conn = BLE_HS_CONN_HANDLE_NONE;
uint16_t s_nonceNotifyHandle = 0;  // value handle, filled by NimBLE at registration
bool     s_encrypted = false;      // the current link is encrypted
uint32_t s_nonceSends = 0;         // notifications sent in this check
int64_t  s_startUs = 0;            // start of the advertising window
uint8_t  s_nonce[kNonceLen];
CheckResult s_result{};
uint32_t s_checkNumber = 0;
int      s_bondsAtPairStart = 0;

struct Lock {
    Lock()  { xSemaphoreTakeRecursive(s_lock, portMAX_DELAY); }
    ~Lock() { xSemaphoreGiveRecursive(s_lock); }
};

int32_t elapsedMs() {
    return static_cast<int32_t>((esp_timer_get_time() - s_startUs) / 1000);
}

void printAddr(const char* label, const ble_addr_t& a) {
    printf("%s %02x:%02x:%02x:%02x:%02x:%02x (type %u)", label,
           a.val[5], a.val[4], a.val[3], a.val[2], a.val[1], a.val[0], a.type);
}

int gapEvent(ble_gap_event* event, void* arg);

// ---------------------------------------------------------------------------
// HMAC

bool verifyResponse(const uint8_t* response, size_t len) {
    uint8_t secret[KeyStore::kSecretLen];
    if (!KeyStore::loadSecret(secret)) {
        printf("check #%" PRIu32 ": no secret set, use 'secret'\n", s_checkNumber);
        return false;
    }

    uint8_t message[kNonceLen + KeyStore::kTrackerIdLen];
    memcpy(message, s_nonce, kNonceLen);
    KeyStore::trackerId(message + kNonceLen);

    psa_key_attributes_t attr = PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_type(&attr, PSA_KEY_TYPE_HMAC);
    psa_set_key_bits(&attr, KeyStore::kSecretLen * 8);
    psa_set_key_algorithm(&attr, PSA_ALG_HMAC(PSA_ALG_SHA_256));
    psa_set_key_usage_flags(&attr, PSA_KEY_USAGE_VERIFY_MESSAGE);

    mbedtls_svc_key_id_t key;
    if (psa_import_key(&attr, secret, sizeof(secret), &key) != PSA_SUCCESS) {
        memset(secret, 0, sizeof(secret));
        return false;
    }
    memset(secret, 0, sizeof(secret));

    // psa_mac_verify compares in constant time.
    psa_status_t st = psa_mac_verify(key, PSA_ALG_HMAC(PSA_ALG_SHA_256),
                                     message, sizeof(message), response, len);
    psa_destroy_key(key);
    return st == PSA_SUCCESS;
}

// ---------------------------------------------------------------------------
// Ending a check

void finishCheck(bool keyOk) {
    Lock lock;
    if (s_mode != Mode::Checking) return;
    s_result.keyOk = keyOk;
    s_mode = Mode::Idle;
    esp_timer_stop(s_limitTimer);  // harmless if not running
    esp_timer_stop(s_nonceTimer);  // harmless if not running
    ble_gap_adv_stop();            // harmless if not advertising

    if (keyOk) {
        printf("check #%" PRIu32 ": KEY OK t=%" PRId32 " ms (connect %" PRId32
               ", encrypt %" PRId32 ", nonce %" PRId32 ", nonce sent %" PRIu32 "x)\n",
               s_result.number, s_result.keyOkMs, s_result.connectMs,
               s_result.encryptMs, s_result.nonceMs, s_nonceSends);
    } else {
        printf("check #%" PRIu32 ": NOT FOUND in %" PRIu32 " ms (connect %" PRId32
               ", encrypt %" PRId32 ", nonce sent %" PRIu32 "x)\n",
               s_result.number, kCheckLimitMs, s_result.connectMs, s_result.encryptMs, s_nonceSends);
    }
    // One machine-readable line per check for the bench table.
    printf("RESULT,%" PRIu32 ",%d,%" PRId32 ",%" PRId32 ",%" PRId32 ",%" PRId32 "\n",
           s_result.number, keyOk ? 1 : 0, s_result.connectMs, s_result.encryptMs,
           s_result.nonceMs, s_result.keyOkMs);
    xSemaphoreGive(s_done);
}

// The limit holds even if a phone connected but never proved the key.
void checkLimitReached(void*) {
    Lock lock;
    if (s_mode != Mode::Checking) return;
    finishCheck(false);
    if (s_conn != BLE_HS_CONN_HANDLE_NONE) {
        ble_gap_terminate(s_conn, BLE_ERR_REM_USER_CONN_TERM);
    }
}

void disconnectNow(void*) {
    Lock lock;
    if (s_conn != BLE_HS_CONN_HANDLE_NONE) {
        ble_gap_terminate(s_conn, BLE_ERR_REM_USER_CONN_TERM);
    }
}

// ---------------------------------------------------------------------------
// Nonce notification (v0.6)

// Pushes the nonce to the connected phone. Only during a check and only over
// an encrypted link: the nonce never leaves in clear text. The phone reads
// nothing; its first request is the answer, after encryption.
void sendNonce() {
    if (s_mode != Mode::Checking || s_conn == BLE_HS_CONN_HANDLE_NONE || !s_encrypted) return;
    os_mbuf* om = ble_hs_mbuf_from_flat(s_nonce, kNonceLen);
    if (om == nullptr) return;  // out of buffers: the next repeat tries again
    // Sent whether or not the phone wrote the subscription descriptor: Android
    // delivers it once the app registered for the characteristic; a bond keeps
    // an iPhone's subscription. The function frees om in every case.
    const int rc = ble_gatts_notify_custom(s_conn, s_nonceNotifyHandle, om);
    if (rc != 0) {
        printf("nonce notification failed, rc=%d\n", rc);
        return;
    }
    ++s_nonceSends;
    if (s_result.nonceMs < 0) {
        s_result.nonceMs = elapsedMs();
    }
}

void repeatNonce(void*) {
    Lock lock;
    sendNonce();
}

// ---------------------------------------------------------------------------
// Advertising

bool advertise(bool pairing, uint32_t durationMs) {
    ble_hs_adv_fields fields{};
    if (pairing) {
        // Pairing window only: discoverable, with a name, so the app can find us.
        fields.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
        const char* name = ble_svc_gap_device_name();
        fields.name = reinterpret_cast<const uint8_t*>(name);
        fields.name_len = strlen(name);
        fields.name_is_complete = 1;
    }
    // Check mode: fields stay empty. No name, no UUID, no manufacturer data,
    // not even flags (HLD 10.1, criterion P8).
    int rc = ble_gap_adv_set_fields(&fields);
    if (rc != 0) {
        printf("adv_set_fields failed, rc=%d\n", rc);
        return false;
    }

    ble_gap_adv_params params{};
    params.conn_mode = BLE_GAP_CONN_MODE_UND;
    params.disc_mode = pairing ? BLE_GAP_DISC_MODE_GEN : BLE_GAP_DISC_MODE_NON;
    params.itvl_min = kAdvItvlUnits;
    params.itvl_max = kAdvItvlUnits;

    rc = ble_gap_adv_start(kOwnAddrType, nullptr, static_cast<int32_t>(durationMs),
                           &params, gapEvent, nullptr);
    if (rc != 0) {
        printf("adv_start failed, rc=%d\n", rc);
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// GAP events (NimBLE host task)

int gapEvent(ble_gap_event* event, void*) {
    Lock lock;
    ble_gap_conn_desc desc;

    switch (event->type) {
    case BLE_GAP_EVENT_CONNECT:
        if (event->connect.status != 0) {
            printf("connect failed, status=%d\n", event->connect.status);
            return 0;
        }
        s_conn = event->connect.conn_handle;
        s_encrypted = false;
        if (s_mode == Mode::Checking && s_result.connectMs < 0) {
            s_result.connectMs = elapsedMs();
        }
        if (ble_gap_conn_find(s_conn, &desc) == 0) {
            printf("connected t=%" PRId32 " ms; ", elapsedMs());
            printAddr("our", desc.our_ota_addr);
            printAddr("; peer", desc.peer_ota_addr);
            printf("\n");
        }
        // Ask a bonded phone to encrypt right away instead of waiting for
        // its "insufficient encryption" on the first read.
        ble_gap_security_initiate(s_conn);
        return 0;

    case BLE_GAP_EVENT_DISCONNECT:
        printf("disconnected t=%" PRId32 " ms, reason=0x%x\n",
               elapsedMs(), event->disconnect.reason);
        s_conn = BLE_HS_CONN_HANDLE_NONE;
        s_encrypted = false;
        esp_timer_stop(s_nonceTimer);  // harmless if not running
        if (s_mode == Mode::Checking) {
            // Dropped before the key was proven: keep advertising for the
            // rest of the window.
            int32_t left = static_cast<int32_t>(kCheckLimitMs) - elapsedMs();
            if (left > 0) {
                advertise(false, static_cast<uint32_t>(left));
            } else {
                finishCheck(false);
            }
        } else if (s_mode == Mode::Pairing) {
            s_mode = Mode::Idle;
        }
        return 0;

    case BLE_GAP_EVENT_ADV_COMPLETE:
        // BLE_HS_ETIMEOUT: the window ran out without a connection.
        if (event->adv_complete.reason == BLE_HS_ETIMEOUT) {
            if (s_mode == Mode::Checking) {
                finishCheck(false);
            } else if (s_mode == Mode::Pairing) {
                printf("pairing window closed\n");
                s_mode = Mode::Idle;
            }
        }
        return 0;

    case BLE_GAP_EVENT_ENC_CHANGE:
        if (ble_gap_conn_find(event->enc_change.conn_handle, &desc) != 0) return 0;
        if (event->enc_change.status != 0) {
            printf("encryption failed, status=%d\n", event->enc_change.status);
            return 0;
        }
        s_encrypted = true;
        if (s_mode == Mode::Checking && s_result.encryptMs < 0) {
            s_result.encryptMs = elapsedMs();
        }
        if (s_mode == Mode::Checking) {
            // The link is ready: the nonce goes now and then every 300 ms
            // until the phone answers or the check ends.
            sendNonce();
            esp_timer_stop(s_nonceTimer);  // a second encryption of the same link
            esp_timer_start_periodic(s_nonceTimer, kNonceRepeatUs);
        }
        printf("encrypted t=%" PRId32 " ms, bonded=%d; ", elapsedMs(), desc.sec_state.bonded);
        printAddr("peer identity", desc.peer_id_addr);
        printf("\n");
        if (s_mode == Mode::Pairing && desc.sec_state.bonded) {
            // Either a new bond, or an already bonded phone that reconnected
            // by itself (autoConnect) while the window was open.
            const int bonds = bondCount();
            if (bonds > s_bondsAtPairStart) {
                printf("PAIRED (new bond). Bonds on tracker: %d\n", bonds);
            } else {
                printf("bonded phone reconnected; no new bond. Bonds on tracker: %d\n", bonds);
            }
            // Close the window now, otherwise the mode stays "pairing" while
            // the phone holds the link, and "check" answers "busy".
            s_mode = Mode::Idle;
            ble_gap_adv_stop();
            esp_timer_start_once(s_disconnectTimer, kPairDisconnectDelayUs);
        }
        return 0;

    case BLE_GAP_EVENT_REPEAT_PAIRING:
        // The phone lost its bond but we still have ours. Replace it only
        // in the pairing window; otherwise refuse.
        if (s_mode != Mode::Pairing) {
            printf("repeat pairing refused outside the pairing window\n");
            return BLE_GAP_REPEAT_PAIRING_IGNORE;
        }
        if (ble_gap_conn_find(event->repeat_pairing.conn_handle, &desc) == 0) {
            ble_store_util_delete_peer(&desc.peer_id_addr);
        }
        return BLE_GAP_REPEAT_PAIRING_RETRY;

    default:
        return 0;
    }
}

// ---------------------------------------------------------------------------
// GATT

int gattAccess(uint16_t, uint16_t, ble_gatt_access_ctxt* ctxt, void* arg) {
    Lock lock;
    const bool isNonce = (arg == &kNonceUuid);
    if (arg == &kNonceNotifyUuid) return BLE_ATT_ERR_READ_NOT_PERMITTED;  // notify only; never read

    if (isNonce && ctxt->op == BLE_GATT_ACCESS_OP_READ_CHR) {
        if (s_mode == Mode::Checking && s_result.nonceMs < 0) {
            s_result.nonceMs = elapsedMs();
        }
        int rc = os_mbuf_append(ctxt->om, s_nonce, kNonceLen);
        return rc == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
    }

    if (!isNonce && ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR) {
        if (s_mode != Mode::Checking) {
            printf("response outside a check, ignored\n");
            return kAttErrKeyBad;
        }
        uint8_t response[kResponseLen];
        uint16_t len = 0;
        if (OS_MBUF_PKTLEN(ctxt->om) != kResponseLen ||
            ble_hs_mbuf_to_flat(ctxt->om, response, sizeof(response), &len) != 0) {
            return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
        }
        if (!verifyResponse(response, len)) {
            printf("check #%" PRIu32 ": KEY BAD t=%" PRId32 " ms\n", s_checkNumber, elapsedMs());
            return kAttErrKeyBad;
        }
        s_result.keyOkMs = elapsedMs();
        finishCheck(true);  // also stops the nonce repeats
        // Disconnect a moment later, after the write response has gone out.
        esp_timer_start_once(s_disconnectTimer, kDisconnectDelayUs);
        return 0;
    }

    return BLE_ATT_ERR_UNLIKELY;
}

// Nonce: read only over an encrypted link (bonded phone). Kept for the v0.5
// app; v0.6 does not read it.
// Nonce notify (v0.6): the same nonce, pushed after encryption.
// Response: write only over an encrypted link.
ble_gatt_chr_def s_chars[4];
ble_gatt_svc_def s_services[2];

void buildGattTable() {
    s_chars[0] = {};
    s_chars[0].uuid = &kNonceUuid.u;
    s_chars[0].access_cb = gattAccess;
    s_chars[0].arg = const_cast<ble_uuid128_t*>(&kNonceUuid);
    s_chars[0].flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_READ_ENC;

    s_chars[1] = {};
    s_chars[1].uuid = &kResponseUuid.u;
    s_chars[1].access_cb = gattAccess;
    s_chars[1].arg = const_cast<ble_uuid128_t*>(&kResponseUuid);
    s_chars[1].flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_WRITE_ENC;

    s_chars[2] = {};
    s_chars[2].uuid = &kNonceNotifyUuid.u;
    s_chars[2].access_cb = gattAccess;
    s_chars[2].arg = const_cast<ble_uuid128_t*>(&kNonceNotifyUuid);
    s_chars[2].flags = BLE_GATT_CHR_F_NOTIFY;
    s_chars[2].val_handle = &s_nonceNotifyHandle;

    s_chars[3] = {};  // terminator

    s_services[0] = {};
    s_services[0].type = BLE_GATT_SVC_TYPE_PRIMARY;
    s_services[0].uuid = &kServiceUuid.u;
    s_services[0].characteristics = s_chars;

    s_services[1] = {};  // terminator
}

// ---------------------------------------------------------------------------
// Host setup

void onSync() {
    int rc = ble_hs_util_ensure_addr(0);
    if (rc != 0) printf("ensure_addr failed, rc=%d\n", rc);
    printf("BLE ready. Bonds on tracker: %d\n", bondCount());
}

void onReset(int reason) {
    printf("BLE host reset, reason=%d\n", reason);
}

void hostTask(void*) {
    nimble_port_run();  // returns only after nimble_port_stop()
    nimble_port_freertos_deinit();
}

} // namespace

// ---------------------------------------------------------------------------
// Public API

bool init() {
    s_lock = xSemaphoreCreateRecursiveMutex();
    s_done = xSemaphoreCreateBinary();

    esp_timer_create_args_t targs{};
    targs.callback = disconnectNow;
    targs.name = "keyDisconnect";
    esp_timer_create(&targs, &s_disconnectTimer);
    targs.callback = checkLimitReached;
    targs.name = "keyCheckLimit";
    esp_timer_create(&targs, &s_limitTimer);
    targs.callback = repeatNonce;
    targs.name = "keyNonceRepeat";
    esp_timer_create(&targs, &s_nonceTimer);

    if (psa_crypto_init() != PSA_SUCCESS) {
        printf("psa_crypto_init failed\n");
        return false;
    }

    if (nimble_port_init() != ESP_OK) {
        printf("nimble_port_init failed\n");
        return false;
    }

    ble_hs_cfg.sync_cb = onSync;
    ble_hs_cfg.reset_cb = onReset;
    ble_hs_cfg.store_status_cb = ble_store_util_status_rr;
    // No store_gen_key_cb on purpose: without it NimBLE generates a random
    // IRK of its own and keeps it in NVS. That same path also allocates the
    // privacy context; a custom IRK callback skips it and advertising with
    // an RPA then fails with BLE_HS_ENOMEM.

    // LE Secure Connections, bonding, "Just Works" (no screen on the tracker).
    // Exchange encryption and identity keys both ways: without our IRK the
    // phone cannot recognize our changing address (HLD 10.1).
    ble_hs_cfg.sm_io_cap = BLE_SM_IO_CAP_NO_IO;
    ble_hs_cfg.sm_bonding = 1;
    ble_hs_cfg.sm_mitm = 0;
    ble_hs_cfg.sm_sc = 1;
    ble_hs_cfg.sm_our_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;
    ble_hs_cfg.sm_their_key_dist = BLE_SM_PAIR_KEY_DIST_ENC | BLE_SM_PAIR_KEY_DIST_ID;

    ble_svc_gap_init();
    ble_svc_gatt_init();
    buildGattTable();
    if (ble_gatts_count_cfg(s_services) != 0 || ble_gatts_add_svcs(s_services) != 0) {
        printf("GATT table registration failed\n");
        return false;
    }

    ble_store_config_init();
    nimble_port_freertos_init(hostTask);
    return true;
}

bool startPairing() {
    Lock lock;
    if (s_mode != Mode::Idle) {
        printf("busy\n");
        return false;
    }
    s_bondsAtPairStart = bondCount();
    s_startUs = esp_timer_get_time();
    if (!advertise(true, kPairWindowMs)) return false;
    s_mode = Mode::Pairing;
    printf("pairing window open for %" PRIu32 " s\n", kPairWindowMs / 1000);
    return true;
}

bool startCheck() {
    Lock lock;
    if (s_mode != Mode::Idle) {
        printf("busy\n");
        return false;
    }
    esp_fill_random(s_nonce, kNonceLen);  // new nonce per check
    s_result = CheckResult{++s_checkNumber, false, -1, -1, -1, -1};
    s_nonceSends = 0;
    xSemaphoreTake(s_done, 0);  // drop a stale signal
    s_startUs = esp_timer_get_time();
    if (!advertise(false, kCheckLimitMs)) return false;
    s_mode = Mode::Checking;
    esp_timer_start_once(s_limitTimer, static_cast<uint64_t>(kCheckLimitMs) * 1000);
    printf("check #%" PRIu32 ": advertising, uptime %" PRId64 " ms\n",
           s_checkNumber, s_startUs / 1000);
    return true;
}

void stop() {
    Lock lock;
    if (s_mode == Mode::Checking) {
        // Aborted by hand: no RESULT line, so the bench table stays clean.
        printf("check #%" PRIu32 ": aborted\n", s_checkNumber);
        esp_timer_stop(s_limitTimer);
        xSemaphoreGive(s_done);
    }
    esp_timer_stop(s_nonceTimer);
    s_mode = Mode::Idle;
    ble_gap_adv_stop();
    if (s_conn != BLE_HS_CONN_HANDLE_NONE) {
        ble_gap_terminate(s_conn, BLE_ERR_REM_USER_CONN_TERM);
    }
}

bool waitResult(CheckResult& out, uint32_t timeoutMs) {
    if (xSemaphoreTake(s_done, pdMS_TO_TICKS(timeoutMs)) != pdTRUE) return false;
    Lock lock;
    out = s_result;
    return true;
}

bool forgetBonds() {
    Lock lock;
    stop();
    return ble_store_clear() == 0;
}

bool synced() {
    return ble_hs_synced() != 0;
}

int bondCount() {
    int count = 0;
    ble_store_util_count(BLE_STORE_OBJ_TYPE_OUR_SEC, &count);
    return count;
}

} // namespace phonekey::KeyCheck
