#include "core/loop/StartFactsReader.h"

namespace ubisum {

StartFacts StartFactsReader::read() const
{
    StartFacts f;
    f.wake = chip_.wakeReasons();
    f.imagePendingVerify = chip_.imagePendingVerify();
    f.image = chip_.imageFingerprint();

    const ResetReason chipReason = chip_.resetReason();
    if (chipReason == ResetReason::DeepSleepWake)
    {
        f.forcedSleepMark = forcedSleep_.mark;
        if (f.forcedSleepMark)
        {
            f.kind = StartKind::ColdOrReset;
            f.resetReason = ResetReason::ForcedSleep;
        }
        else
        {
            f.kind = StartKind::DeepSleepWake;
            f.resetReason = ResetReason::DeepSleepWake;
        }
        return f;
    }

    f.kind = StartKind::ColdOrReset;
    f.resetReason = chipReason;
    if (chipReason == ResetReason::Software && f.imagePendingVerify)
    {
        f.resetReason = ResetReason::OtaReboot;
    }
    return f;
}

} // namespace ubisum
