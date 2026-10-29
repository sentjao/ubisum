# ESP-IDF definitions for the host build

The platform's mappers (`components/platform`) include a few ESP-IDF headers
for the types and codes they translate. On the host these files stand in for
them: copies of exactly those definitions from ESP-IDF 6.1, nothing else.

The firmware build uses the real headers. A value ESP-IDF adds to an enum the
mappers switch over fails the firmware build (`-Werror=switch-enum`); the
codes are compared by name, so a copy only has to have the names the mappers
use.
