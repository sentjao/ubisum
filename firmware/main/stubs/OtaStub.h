// Temporary: removed when the update service lands.
#pragma once
#include "core/ILog.h"
#include "core/IOta.h"

namespace ubisum {

// Never reached: the power stub never allows an update.
class OtaStub : public IOta {
public:
    explicit OtaStub(ILog& log) : log_(log) {}

    uint64_t updateLimitUs(CmdSeq) const override { return 0; }
    void startUpdate(CmdSeq seq) override { log_.warn(kTag, "would start update %u", static_cast<unsigned>(seq)); }
    void abortUpdate() override { log_.warn(kTag, "would abort the update"); }
    void reboot() override { log_.warn(kTag, "would reboot into the new image"); }

private:
    static constexpr const char* kTag = "ota";
    ILog& log_;
};

} // namespace ubisum
