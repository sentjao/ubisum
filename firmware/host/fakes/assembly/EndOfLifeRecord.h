#pragma once
#include "assembly/World.h"
#include "core/loop/Breadcrumb.h"
#include "core/loop/FaultRecordData.h"

namespace ubisum::fakes {

// The fault record and the breadcrumb of the World, as they stood when a life
// ended. Restored after every member of the life is gone: the sources leaving
// the registry report that they were destroyed after the loop started, which
// on the board never happens (they are static). That report is an artefact of
// the rig and must not reach the next life.
class EndOfLifeRecord {
public:
    explicit EndOfLifeRecord(World& w) : w_(w) {}
    void capture() {
        record_ = w_.faultRecord;
        crumb_ = w_.faultCrumb;
        captured_ = true;
    }
    ~EndOfLifeRecord() {
        if (!captured_)
            return;
        w_.faultRecord = record_;
        w_.faultCrumb = crumb_;
    }

private:
    World&          w_;
    FaultRecordData record_;
    Breadcrumb      crumb_;
    bool            captured_ = false;
};

} // namespace ubisum::fakes
