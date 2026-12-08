#pragma once
#include "esp_err.h"
#include "nvs.h"
#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace ubisum::fakes {

// NVS for the host tests of the NVS stores: the records as bytes by key, and
// the error codes the next calls answer with. The NVS functions are plain C
// functions with no object, so there is one fake for the test process; every
// test starts with reset().
class FakeNvs {
public:
    static FakeNvs& instance()
    {
        static FakeNvs nvs;
        return nvs;
    }

    void reset() { *this = FakeNvs{}; }

    // The records as written. The namespace exists after the first write:
    // before it, a read-only open answers "not found", as on a clean chip.
    std::map<std::string, std::vector<uint8_t>> records;
    bool namespaceCreated = false;

    // The next opens and the next reads fail with these codes, in order.
    std::deque<esp_err_t> openErrors;
    std::deque<esp_err_t> readErrors;
    // Every write fails with this code; ESP_OK: writes succeed.
    esp_err_t writeError = ESP_OK;

    // Where the last open went: the partition (empty: the main one) and the namespace.
    std::string openedPartition;
    std::string openedNamespace;

    int opens = 0;
    int closes = 0;
    int reads = 0;

    // A record of the given bytes, as an earlier image might have left it.
    void put(const std::string& key, std::vector<uint8_t> bytes)
    {
        records[key] = std::move(bytes);
        namespaceCreated = true;
    }
};

} // namespace ubisum::fakes
