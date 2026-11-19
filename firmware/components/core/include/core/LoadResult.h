#pragma once
#include "core/LoadOutcome.h"
#include <cstdint>
#include <optional>

namespace ubisum {

// What reading one stored record gave: the record when one was found, the
// platform's error code (an esp_err_t on the board) when the store cannot be
// read. Built only by its factories, so the value comes exactly with Found and
// the code only with Failed.
template <typename T>
class LoadResult {
public:
    static LoadResult found(const T& value)
    {
        return LoadResult(LoadOutcome::Found, value, 0);
    }

    static LoadResult absent()
    {
        return LoadResult(LoadOutcome::Absent, std::nullopt, 0);
    }

    static LoadResult failed(int32_t code)
    {
        return LoadResult(LoadOutcome::Failed, std::nullopt, code);
    }

    LoadOutcome outcome() const { return outcome_; }

    // Set exactly when Found.
    const std::optional<T>& value() const { return value_; }

    // The platform's error code when Failed; 0 otherwise.
    int32_t errorCode() const { return errorCode_; }

private:
    LoadResult(LoadOutcome outcome, const std::optional<T>& value, int32_t errorCode)
        : outcome_(outcome), value_(value), errorCode_(errorCode)
    {
    }

    LoadOutcome      outcome_;
    std::optional<T> value_;
    int32_t          errorCode_;
};

} // namespace ubisum
