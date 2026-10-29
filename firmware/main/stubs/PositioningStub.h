// Temporary: removed when the GNSS service lands.
#pragma once
#include "core/ILog.h"
#include "core/IPositioning.h"

namespace ubisum {

class PositioningStub : public IPositioning {
public:
    explicit PositioningStub(ILog& log) : log_(log) {}

    void captureParkingPoint() override { log_.info(kTag, "would capture the parking point"); }
    void requestTrackPoint() override { log_.info(kTag, "would take a track point"); }
    void cancel() override {}

private:
    static constexpr const char* kTag = "position";
    ILog& log_;
};

} // namespace ubisum
