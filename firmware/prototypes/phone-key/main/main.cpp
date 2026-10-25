// Prototype "phone as key", tracker side.
//
// Answers one question (HLD 21.3, P5): does a phone in the background connect
// and pass the HMAC challenge within seconds after the tracker starts
// advertising? Also used for P6 (energy, PPK2) and P8 (stealth, sniffer).
//
// Console commands (USB of the ESP32-S3):
//   secret [hex64]        set the HMAC key; without an argument, generate one
//   info                  print trackerId, secret, number of bonds, autoloop state
//   pair                  60 s pairing window (advertising WITH a name)
//   check                 one check: anonymous advertising for up to 30 s
//   loop <count> [periodS]  bench: <count> checks, one every periodS (default 120)
//   autoloop <count> <periodS>  autonomous bench: results go to flash, the run
//                         survives a reset and needs no computer attached
//   dump                  print the stored results of the autonomous run
//   clear                 erase the stored results
//   stop                  stop the loop / autoloop / the current check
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
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"

#include "KeyCheck.h"
#include "KeyStore.h"
#include "ResultLog.h"

using namespace phonekey;

namespace {

// Bumped by hand on every change, printed at start-up and by "info",
// so the log always shows which firmware is on the board.
constexpr const char* kVersion = "0.6";

// After a reset the autonomous run waits this long before its next check:
// longer than the RPA timeout, so the new window has a new address (P8).
constexpr int kResumeDelayS = 60;
constexpr int kBleReadyWaitS = 30;

uint32_t s_boot = 0;  // boot number of this start-up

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

int32_t fromStoredMs(uint16_t ms) {
    return ms == LogRecord::kNoTime ? -1 : ms;
}

// ---------------------------------------------------------------------------
// Bench: "loop" and "autoloop"

struct LoopParams {
    int count;
    int periodS;
};

volatile bool s_loopRunning = false;
volatile bool s_loopStop = false;

// Sleeps in 1 s steps so that "stop" acts quickly. Returns false if stopped.
bool sleepUnlessStopped(int seconds) {
    for (int s = 0; s < seconds && !s_loopStop; ++s) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
    return !s_loopStop;
}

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

// One check; false if it did not start or did not end.
bool runOneCheck(CheckResult& r) {
    if (!KeyCheck::startCheck()) return false;
    // Margin over the limit: the check ends by itself at 30 s.
    if (KeyCheck::waitResult(r, KeyCheck::kCheckLimitMs + 5'000)) return true;
    printf("check did not end, stopping it\n");
    KeyCheck::stop();
    return false;
}

void loopTask(void* arg) {
    LoopParams params = *static_cast<LoopParams*>(arg);
    delete static_cast<LoopParams*>(arg);

    std::vector<CheckResult> results;
    results.reserve(params.count);

    for (int i = 0; i < params.count && !s_loopStop; ++i) {
        CheckResult r{};
        if (runOneCheck(r) && !s_loopStop) results.push_back(r);  // skip the aborted one
        printf("loop: %d / %d done\n", i + 1, params.count);
        if (i + 1 == params.count) break;
        sleepUnlessStopped(params.periodS);
    }

    printSummary(results);
    s_loopRunning = false;
    vTaskDelete(nullptr);
}

// The autonomous run. Its state is in NVS: after a reset app_main starts this
// task again and the run continues from the next check. Console output is
// only for watching; nothing depends on a computer being attached (with no
// USB host, ESP-IDF drops console output instead of waiting).
void autoTask(void* arg) {
    const bool resumed = arg != nullptr;
    RunState run{};
    ResultLog::loadRun(run);

    for (int s = 0; s < kBleReadyWaitS && !KeyCheck::synced(); ++s) {
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
    if (resumed) {
        printf("autoloop: resumed after reset at check %u / %u; next check in %d s\n",
               run.next + 1, run.count, kResumeDelayS);
        sleepUnlessStopped(kResumeDelayS);
    }

    while (run.next < run.count && !s_loopStop) {
        const uint32_t uptimeS = static_cast<uint32_t>(esp_timer_get_time() / 1'000'000);
        CheckResult r{};
        LogRecord rec{};
        if (runOneCheck(r)) {
            if (s_loopStop) break;  // aborted by hand: not stored, not counted
            rec = ResultLog::fromResult(r, run.next, static_cast<uint8_t>(s_boot), uptimeS);
        } else {
            if (s_loopStop) break;
            CheckResult none{0, false, -1, -1, -1, -1};
            rec = ResultLog::fromResult(none, run.next, static_cast<uint8_t>(s_boot), uptimeS);
            rec.flags |= LogRecord::kNotStarted;
        }
        if (!ResultLog::append(rec)) printf("autoloop: failed to store the result (log full?)\n");
        ++run.next;
        ResultLog::saveRun(run);
        printf("autoloop: %u / %u done\n", run.next, run.count);
        if (run.next < run.count) sleepUnlessStopped(run.periodS);
    }

    run.active = false;
    ResultLog::saveRun(run);
    printf("autoloop: %s at %u / %u. Use 'dump'.\n",
           run.next >= run.count ? "finished" : "stopped", run.next, run.count);
    s_loopRunning = false;
    vTaskDelete(nullptr);
}

void startAutoTask(bool resumed) {
    s_loopStop = false;
    s_loopRunning = true;
    // Any non-null argument means "resumed after a reset".
    xTaskCreate(autoTask, "autoLoop", 4096, resumed ? &s_boot : nullptr, 5, nullptr);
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

    RunState run{};
    if (ResultLog::loadRun(run)) {
        printf("autoloop:  %s, %u / %u checks, every %u s\n",
               run.active ? "ACTIVE" : "not active", run.next, run.count, run.periodS);
    } else {
        printf("autoloop:  never started\n");
    }
    printf("stored:    %u of %u records\n", unsigned(ResultLog::size()), unsigned(ResultLog::capacity()));
    printf("boot:      %" PRIu32 ", uptime %" PRId64 " s\n", s_boot, esp_timer_get_time() / 1'000'000);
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

int cmdAutoloop(int argc, char** argv) {
    if (s_loopRunning) {
        printf("a loop is already running, use 'stop'\n");
        return 1;
    }
    if (argc < 3) {
        printf("usage: autoloop <count> <periodS>\n");
        return 1;
    }
    const int count = atoi(argv[1]);
    const int periodS = atoi(argv[2]);
    if (count <= 0 || static_cast<size_t>(count) > ResultLog::capacity() ||
        periodS < CONFIG_BT_NIMBLE_RPA_TIMEOUT || periodS > 65535) {
        printf("0 < count <= %u, %d <= periodS <= 65535\n",
               unsigned(ResultLog::capacity()), CONFIG_BT_NIMBLE_RPA_TIMEOUT);
        return 1;
    }
    if (ResultLog::size() != 0) {
        printf("%u results are stored: 'dump' them, then 'clear'\n", unsigned(ResultLog::size()));
        return 1;
    }
    RunState run{true, static_cast<uint16_t>(count), static_cast<uint16_t>(periodS), 0};
    if (!ResultLog::saveRun(run)) {
        printf("failed to save the run state\n");
        return 1;
    }
    printf("autoloop: %d checks, every %d s, about %.1f h\n",
           count, periodS, (count - 1) * (periodS + 3) / 3600.0);
    startAutoTask(false);
    return 0;
}

int cmdDump(int, char**) {
    const size_t n = ResultLog::size();
    printf("DUMP,records=%u,boot=%" PRIu32 "\n", unsigned(n), s_boot);
    printf("LOG,index,boot,uptimeS,keyOk,notStarted,connectMs,encryptMs,nonceMs,keyOkMs\n");
    std::vector<CheckResult> results;
    results.reserve(n);
    int notStarted = 0;
    uint8_t lastBoot = 0;
    int resets = 0;
    for (size_t i = 0; i < n; ++i) {
        LogRecord rec{};
        if (!ResultLog::read(i, rec)) {
            printf("read failed at %u\n", unsigned(i));
            break;
        }
        const bool keyOk = rec.flags & LogRecord::kKeyOk;
        const bool skipped = rec.flags & LogRecord::kNotStarted;
        printf("LOG,%u,%u,%" PRIu32 ",%d,%d,%" PRId32 ",%" PRId32 ",%" PRId32 ",%" PRId32 "\n",
               rec.index, rec.boot, rec.uptimeS, keyOk ? 1 : 0, skipped ? 1 : 0,
               fromStoredMs(rec.connectMs), fromStoredMs(rec.encryptMs),
               fromStoredMs(rec.nonceMs), fromStoredMs(rec.keyOkMs));
        if (i > 0 && rec.boot != lastBoot) ++resets;
        lastBoot = rec.boot;
        if (skipped) {
            ++notStarted;
            continue;
        }
        results.push_back(CheckResult{rec.index, keyOk, fromStoredMs(rec.connectMs),
                                      fromStoredMs(rec.encryptMs), fromStoredMs(rec.nonceMs),
                                      fromStoredMs(rec.keyOkMs)});
        // Let the console drain: a long dump is several thousand lines.
        if (i % 50 == 49) vTaskDelay(pdMS_TO_TICKS(20));
    }
    printf("not started: %d, resets during the run: %d\n", notStarted, resets);
    printSummary(results);
    return 0;
}

int cmdClear(int, char**) {
    if (s_loopRunning) {
        printf("a loop is running, use 'stop' first\n");
        return 1;
    }
    if (!ResultLog::clear()) {
        printf("failed\n");
        return 1;
    }
    printf("results erased\n");
    return 0;
}

int cmdStop(int, char**) {
    s_loopStop = true;
    KeyCheck::stop();
    // If the autoloop task is between checks it notices the flag within 1 s
    // and marks the run inactive in NVS itself.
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
    addCommand("info", "Show trackerId, secret, bonds, autoloop state", nullptr, cmdInfo);
    addCommand("pair", "Open a 60 s pairing window", nullptr, cmdPair);
    addCommand("check", "One check: anonymous advertising up to 30 s", nullptr, cmdCheck);
    addCommand("loop", "Bench: <count> checks every [periodS] (default 120)",
               "<count> [periodS]", cmdLoop);
    addCommand("autoloop", "Autonomous bench: results to flash, survives a reset",
               "<count> <periodS>", cmdAutoloop);
    addCommand("dump", "Print the stored autoloop results", nullptr, cmdDump);
    addCommand("clear", "Erase the stored autoloop results", nullptr, cmdClear);
    addCommand("stop", "Stop the loop / autoloop and the current check", nullptr, cmdStop);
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
    s_boot = ResultLog::nextBoot();

    // Give the monitor time to reconnect to the USB port after a reset,
    // otherwise the first lines (BLE start-up) are lost. Same as in the lessons.
    vTaskDelay(pdMS_TO_TICKS(2000));
    printf("phone-key v%s, built %s %s, boot %" PRIu32 "\n", kVersion, __DATE__, __TIME__, s_boot);
    KeyStore::init();
    if (!ResultLog::init()) {
        printf("no 'results' partition: flash the partition table (idf.py flash)\n");
    }
    if (!KeyCheck::init()) {
        printf("BLE init failed\n");
        return;
    }

    RunState run{};
    if (ResultLog::loadRun(run) && run.active && run.next < run.count) {
        startAutoTask(true);
    }

    esp_console_repl_t* repl = nullptr;
    esp_console_repl_config_t replConfig = ESP_CONSOLE_REPL_CONFIG_DEFAULT();
    replConfig.prompt = "key>";
    ESP_ERROR_CHECK(esp_console_new_repl_stdio(&replConfig, &repl));
    esp_console_register_help_command();
    registerCommands();
    ESP_ERROR_CHECK(esp_console_start_repl(repl));
}
