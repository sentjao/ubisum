#pragma once

namespace ubisum {

// Marks a branch the exhaustive switches can never reach. Used after a switch
// over an enumeration with no default: the compiler verifies every value has a
// case (-Wswitch-enum -Werror), and this tells it the fall-through is dead.
// Kept as our own helper rather than std::unreachable so the core stays on the
// C++20 baseline the host build promises (host/CMakeLists.txt).
[[noreturn]] inline void unreachable() {
#if defined(__GNUC__) || defined(__clang__)
    __builtin_unreachable();
#elif defined(_MSC_VER)
    __assume(false);
#endif
}

} // namespace ubisum
