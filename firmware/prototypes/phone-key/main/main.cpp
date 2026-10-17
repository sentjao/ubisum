// Prototype "phone as key", tracker side.
//
// Answers one question (HLD 21.3, P5): does a phone in the background connect
// and pass the HMAC challenge within seconds after the tracker starts
// advertising? Also used for P6 (energy, PPK2) and P8 (stealth, sniffer).
//
// Console commands (USB of the ESP32-S3):
//   secret [hex64]        set the HMAC key; without an argument, generate one
//   info                  print trackerId, secret, number of bonds
//   pair                  60 s pairing window (advertising WITH a name)
//   check                 one check: anonymous advertising for up to 30 s
//   loop <count> [periodS]  bench: <count> checks, one every periodS (default 120)
//   stop                  stop the loop / the current check
//   forget                delete all bonds on the tracker
//
// Per check the log has one line "RESULT,n,keyOk,connectMs,encryptMs,nonceMs,keyOkMs".

#include <algorithm>
#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "esp_console.h"
#include "esp_random.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"

#include "KeyCheck.h"
#include "KeyStore.h"

using namespace phonekey;

namespace {

// Bumped by hand on every change, printed at start-up and by "info",
// so the log always shows which firmware is on the board.
constexpr const char* kVersion = "0.4";

// ---------------------------------------------------------------------------
// Helpers

void printHex(const uint8_t* data, size_t len) {
    for (size_t i = 0; i < len; ++i) printf("%02x", data[i]);
}

bool parseHex(const char* text, uint8_t* out, size_t len) {
    if (strlen(text) != len * 2) return false;
    for (size_t i = 0; i < len; ++i) {
        char byte[3] = {text[2 * i], text[2 * i + 1], 0};
        char* end = nullptr;
        unsigned long v = strtoul(byte, &end, 16);
        if (end != byte + 2) return false;
        out[i] = static_cast<uint8_t>(v);
    }
    return true;
}

// Percentile by the nearest-rank method; values must be sorted.
int32_t percentile(const std::vector<int32_t>& sorted, int p) {
    if (sorted.empty()) return -1;
    size_t rank = (static_cast<size_t>(p) * sorted.size() + 99) / 100;
    return sorted[std::max<size_t>(rank, 1) - 1];
}

// ---------------------------------------------------------------------------
// Bench: "loop"

struct LoopParams {
    int count;
    int periodS;
};

volatile bool s_loopRunning = false;
volatile bool s_loopStop = false;

void printSummary(const std::vector<CheckResult>& results) {
    std::vector<int32_t> keyOk, connect;
    int within5 = 0, within30 = 0;
    for (const CheckResult& r : results) {
        if (r.connectMs >= 0) connect.push_back(r.connectMs);
        if (!r.keyOk) continue;
        keyOk.push_back(r.keyOkMs);
        if (r.keyOkMs <= 5'000) ++within5;
        if (r.keyOkMs <= 30'000) ++within30;
    }
    std::sort(keyOk.begin(), keyOk.end());
    std::sort(connect.begin(), connect.end());

    const int n = static_cast<int>(results.size());
    printf("\n===== SUMMARY: %d checks =====\n", n);
    if (n == 0) return;
    // P5 counts the time until the key is PROVEN (HMAC ok), which is
    // stricter than "connected". Both are printed.
    printf("key ok within  5 s: %d / %d = %.1f %%\n", within5, n, 100.0 * within5 / n);
    printf("key ok within 30 s: %d / %d = %.1f %%\n", within30, n, 100.0 * within30 / n);
    printf("key ok  ms: median %" PRId32 ", p95 %" PRId32 ", max %" PRId32 "\n",
           percentile(keyOk, 50), percentile(keyOk, 95), keyOk.empty() ? -1 : keyOk.back());
    printf("connect ms: median %" PRId32 ", p95 %" PRId32 ", max %" PRId32 "\n",
           percentile(connect, 50), percentile(connect, 95), connect.empty() ? -1 : connect.back());
    printf("==============================\n\n");
}

void loopTask(void* arg) {
    LoopParams params = *static_cast<LoopParams*>(arg);
    delete static_cast<LoopParams*>(arg);

    std::vector<CheckResult> results;
    results.reserve(params.count);

    for (int i = 0; i < params.count && !s_loopStop; ++i) {
        if (KeyCheck::startCheck()) {
            CheckResult r{};
            // Margin over the limit: the check ends by itself at 30 s.
            if (KeyCheck::waitResult(r, KeyCheck::kCheckLimitMs + 5'000)) {
                if (!s_loopStop) results.push_back(r);  // skip the aborted one
            } else {
                printf("loop: check did not end, stopping it\n");
                KeyCheck::stop();
            }
        }
        printf("loop: %d / %d done\n", i + 1, params.count);
        if (i + 1 == params.count) break;
        // Pause between checks, in 1 s steps so that "stop" acts quickly.
        for (int s = 0; s < params.periodS && !s_loopStop; ++s) {
            vTaskDelay(pdMS_TO_TICKS(1000));
        }
    }

    printSummary(results);
    s_loopRunning = false;
    vTaskDelete(nullptr);
}

// ---------------------------------------------------------------------------
// Commands

int cmdSecret(int argc, char** argv) {
    uint8_t secret[KeyStore::kSecretLen];
    if (argc == 1) {
        esp_fill_random(secret, sizeof(secret));
    } else if (!parseHex(argv[1], secret, sizeof(secret))) {
        printf("expected %u hex characters\n", unsigned(KeyStore::kSecretLen * 2));
        return 1;
    }
    if (!KeyStore::saveSecret(secret)) {
        printf("failed to save\n");
        return 1;
    }
    printf("secret saved: ");
    printHex(secret, sizeof(secret));
    printf("\n");
    return 0;
}

int cmdInfo(int, char**) {
    uint8_t id[KeyStore::kTrackerIdLen];
    KeyStore::trackerId(id);
    printf("trackerId: ");
    printHex(id, sizeof(id));

    uint8_t secret[KeyStore::kSecretLen];
    printf("\nsecret:    ");
    if (KeyStore::loadSecret(secret)) {
        printHex(secret, sizeof(secret));
    } else {
        printf("(not set)");
    }
    printf("\nbonds:     %d\n", KeyCheck::bondCount());
    printf("BLE ready: %s\n", KeyCheck::synced() ? "yes" : "no");
    printf("version:   v%s, built %s %s\n", kVersion, __DATE__, __TIME__);
    return 0;
}

int cmdPair(int, char**) {
    return KeyCheck::startPairing() ? 0 : 1;
}

int cmdCheck(int, char**) {
    if (s_loopRunning) {
        printf("loop is running, use 'stop'\n");
        return 1;
    }
    return KeyCheck::startCheck() ? 0 : 1;
}

int cmdLoop(int argc, char** argv) {
    if (s_loopRunning) {
        printf("loop is already running\n");
        return 1;
    }
    if (argc < 2) {
        printf("usage: loop <count> [periodS]\n");
        return 1;
    }
    auto* params = new LoopParams{atoi(argv[1]), argc > 2 ? atoi(argv[2]) : 120};
    // The period must be longer than the RPA timeout, so that every window
    // advertises from a new address (P8).
    if (params->count <= 0 || params->periodS < CONFIG_BT_NIMBLE_RPA_TIMEOUT) {
        printf("count > 0, periodS >= %d\n", CONFIG_BT_NIMBLE_RPA_TIMEOUT);
        delete params;
        return 1;
    }
    s_loopStop = false;
    s_loopRunning = true;
    // Print before starting the task: the task takes ownership of params
    // and frees them, possibly before this line would run.
    printf("loop: %d checks, every %d s\n", params->count, params->periodS);
    xTaskCreate(loopTask, "keyLoop", 4096, params, 5, nullptr);
    return 0;
}

int cmdStop(int, char**) {
    s_loopStop = true;
    KeyCheck::stop();
    return 0;
}

int cmdForget(int, char**) {
    if (!KeyCheck::forgetBonds()) {
        printf("failed\n");
        return 1;
    }
    printf("bonds deleted. Delete the tracker in the phone's Bluetooth settings too.\n");
    return 0;
}

void addCommand(const char* name, const char* help, const char* hint,
                esp_console_cmd_func_t func) {
    esp_console_cmd_t cmd{};
    cmd.command = name;
    cmd.help = help;
    cmd.hint = hint;
    cmd.func = func;
    ESP_ERROR_CHECK(esp_console_cmd_register(&cmd));
}

void registerCommands() {
    addCommand("secret", "Set the HMAC key (64 hex); no argument = generate", "[hex64]", cmdSecret);
    addCommand("info", "Show trackerId, secret, bonds", nullptr, cmdInfo);
    addCommand("pair", "Open a 60 s pairing window", nullptr, cmdPair);
    addCommand("check", "One check: anonymous advertising up to 30 s", nullptr, cmdCheck);
    addCommand("loop", "Bench: <count> checks every [periodS] (default 120)",
               "<count> [periodS]", cmdLoop);
    addCommand("stop", "Stop the loop and the current check", nullptr, cmdStop);
    addCommand("forget", "Delete all bonds on the tracker", nullptr, cmdForget);
}

} // namespace

extern "C" void app_main(void) {
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    // Give the monitor time to reconnect to the USB port after a reset,
    // otherwise the first lines (BLE start-up) are lost. Same as in the lessons.
    vTaskDelay(pdMS_TO_TICKS(2000));
    printf("phone-key v%s, built %s %s\n", kVersion, __DATE__, __TIME__);
    KeyStore::init();
    if (!KeyCheck::init()) {
        printf("BLE init failed\n");
        return;
    }

    esp_console_repl_t* repl = nullptr;
    esp_console_repl_config_t replConfig = ESP_CONSOLE_REPL_CONFIG_DEFAULT();
    replConfig.prompt = "key>";
    ESP_ERROR_CHECK(esp_console_new_repl_stdio(&replConfig, &repl));
    esp_console_register_help_command();
    registerCommands();
    ESP_ERROR_CHECK(esp_console_start_repl(repl));
}
