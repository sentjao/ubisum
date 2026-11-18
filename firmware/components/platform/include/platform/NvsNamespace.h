#pragma once

namespace ubisum {

// The records of the core in NVS, one key each, in one namespace. NVS is
// opened once by app_main and never erased; each store gets the result. When
// it was not ESP_OK the store is unavailable -- not empty: every read fails
// with that code and nothing is written.
inline constexpr const char* kNvsNamespace = "ubisum";

} // namespace ubisum
