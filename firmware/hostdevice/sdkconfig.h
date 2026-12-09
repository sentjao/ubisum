#pragma once
// The host device's settings where the board's build reads sdkconfig.h
// (main/Kconfig.projbuild): the debug build's short HEARTBEAT, 30 seconds -
// the host device's timing profile, so that the end-to-end tests run fast.
#define CONFIG_UBISUM_SHORT_HEARTBEAT 1
#define CONFIG_UBISUM_HEARTBEAT_S     30
