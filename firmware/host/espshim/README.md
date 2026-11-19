# ESP-IDF definitions for the host build

The platform (`components/platform`) includes a few ESP-IDF headers for the
types, codes and functions it uses. On the host these files stand in for them:
copies of exactly those definitions from ESP-IDF 6.1, nothing else.

The mappers need only the types and codes. The NVS stores also call the NVS
functions (`nvs_open`, `nvs_get_blob`, ...) and `esp_err_to_name`; they are only
declared here, and the store tests link the fake NVS in `host/fakes/platform`
that defines them.

The firmware build uses the real headers. A value ESP-IDF adds to an enum the
mappers switch over fails the firmware build (`-Werror=switch-enum`); the
codes are compared by name, so a copy only has to have the names the mappers
use.
