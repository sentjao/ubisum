// Temporary: removed when the key search service lands.
#pragma once
#include "core/ILog.h"
#include "core/IMovementAuthorization.h"

namespace ubisum {

// Never answers. No movement is reported yet, so no search is ever ordered.
class KeySearchStub : public IMovementAuthorization {
public:
    explicit KeySearchStub(ILog& log) : log_(log) {}

    void requestCheck(AuthOp op) override { log_.info(kTag, "would search for a key, op %u", static_cast<unsigned>(op)); }
    void cancel(AuthOp op) override { log_.info(kTag, "would stop the key search, op %u", static_cast<unsigned>(op)); }

private:
    static constexpr const char* kTag = "key";
    ILog& log_;
};

} // namespace ubisum
