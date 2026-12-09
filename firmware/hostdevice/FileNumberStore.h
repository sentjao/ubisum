#pragma once
#include "core/numbers/INumberStore.h"
#include <string>

namespace ubisum::hostdevice {

// NVS's number records as a file (FW-55 D9): one line per kind, "kind value".
// Survives a reset and a power off, as NVS does. A save writes a new file and
// renames it over the old one, so a killed process leaves the old or the new.
class FileNumberStore : public INumberStore {
public:
    explicit FileNumberStore(std::string path) : path_(std::move(path)) {}

    LoadOutcome load(NumberKind kind, uint32_t& value) override;
    bool        save(NumberKind kind, uint32_t value) override;

private:
    std::string path_;
};

} // namespace ubisum::hostdevice
