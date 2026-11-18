#pragma once
#include "core/ICommandSeqView.h"
#include "core/Types.h"

namespace ubisum::fakes {

class FakeCommandSeqView : public ICommandSeqView {
public:
    CmdSeq last = 0;
    CmdSeq lastCmdSeq() const override { return last; }
};

} // namespace ubisum::fakes
