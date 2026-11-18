#pragma once

namespace ubisum::fakes {

// Thrown by a test hook (e.g. FakeBreadcrumb::onBegin) to cut the power at
// that moment; run() catches it and the life is over: the test boots the next
// one on the same World after World::loseRtc().
struct PowerCut {};

} // namespace ubisum::fakes
