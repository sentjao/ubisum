#pragma once
#include <cstdint>

namespace phonekey {

// Outcome of one check. Times are milliseconds from the start of advertising;
// -1 means "did not happen".
struct CheckResult {
    uint32_t number;
    bool     keyOk;
    int32_t  connectMs;   // phone connected
    int32_t  encryptMs;   // link encrypted with the bond keys
    int32_t  nonceMs;     // nonce first delivered: notified (v0.6) or read (v0.5 app)
    int32_t  keyOkMs;     // HMAC verified
};

// Tracker side of the "phone as key" check (HLD 10.1, 10.4):
// peripheral + GATT server; the phone is the central and connects by itself.
namespace KeyCheck {

constexpr uint32_t kCheckLimitMs  = 30'000;  // keyCheckLimitS
constexpr uint32_t kPairWindowMs  = 60'000;

bool init();             // NimBLE up; call once after nvs_flash_init()

bool startPairing();     // advertise with a name so the phone can find us
bool startCheck();       // anonymous advertising for up to kCheckLimitMs
void stop();             // stop advertising and drop the connection

// Blocks until the current check ends. Returns false on timeout.
bool waitResult(CheckResult& out, uint32_t timeoutMs);

bool forgetBonds();      // delete all bonds on the tracker side
int  bondCount();
bool synced();         // host and controller in sync (BLE ready)

} // namespace KeyCheck
} // namespace phonekey
