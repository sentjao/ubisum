#pragma once
#include <string>

namespace ubisum::hostdevice {

// Where the host device's NVS lives (FW-55 D9): every record a file,
// <folder>/<partition>/<namespace>/<key>. Set once before the first store opens.
void setNvsFolder(const std::string& folder);

} // namespace ubisum::hostdevice
