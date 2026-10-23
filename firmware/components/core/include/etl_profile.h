#pragma once
// The Embedded Template Library's project profile (ETL looks for a header of
// this name on the include path). ETL is our third-party library of containers
// without the heap: intrusive lists, circular buffers, fixed vectors (event loop
// spec 6.2, section "Third-party libraries").
//
// The compiler and the language level are detected by ETL itself.
//
// Checks: ETL turns its run-time checks (pushing a linked node twice, pushing
// into a full vector, ...) into assert() only in a debug build, and silently
// returns otherwise. Our policy keeps assert() on in the released firmware
// (spec 12.7, decision I9): a broken internal invariant is a reboot with a
// breadcrumb, not silence. ETL_DEBUG makes ETL take the assert() path in every
// build; ETL_CHECK_PUSH_POP adds the push/pop checks of the containers.
#define ETL_DEBUG
#define ETL_CHECK_PUSH_POP

// ETL's assert() path is still the standard assert(): NDEBUG would remove it
// together with ours, so a build with NDEBUG does not compile (P9, spec 12.7).
#if defined(NDEBUG)
#error "Ubisum needs assert() in every build (spec 12.7): do not define NDEBUG"
#endif
