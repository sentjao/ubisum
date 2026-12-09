#pragma once
// The host device's settings where the board's build reads sdkconfig.h
// (main/Kconfig.projbuild): the debug build's short HEARTBEAT, 5 minutes -
// the host device's timing profile (FW-55 Q4, still to agree with the backend).
#define CONFIG_UBISUM_SHORT_HEARTBEAT 1
#define CONFIG_UBISUM_HEARTBEAT_MIN   5
