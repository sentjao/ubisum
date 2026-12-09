# The host device

The tracker's firmware on a PC (FW-55): the core and the protocol assembled as
`main/app_main.cpp` assembles them on the board; only the board's seams are the
PC's. For the backend's end-to-end tests and our runs before the modem. TEST
keys only. Built by the host build (`firmware/host`), target
`ubisum_host_device`.

    ubisum_host_device --server localhost:8443 --root <server's TLS root, DER>
                       [--keys <folder>] [--data <folder>] [--control 8090] [--lives N]

- `--data`: NVS (`nvs/`, a file per record) and the RTC_NOINIT memory
  (`rtc.bin`). A process start is a chip reset; without `rtc.bin`, a power on.
- Deep sleep is a wait in the process, until the plan's timer or an armed wake
  source.
- `contracts/device/tools/test_server.py --tls <folder>` stands in for the
  Gateway and writes the root for `--root`.

## The control port

HTTP on 127.0.0.1 (`--control`). The commands change what the sensors measure;
the sensors put their events into the loop's ports as the board's drivers do.

    curl -X POST "http://127.0.0.1:8090/motion?moving=1"          # or 0
    curl -X POST "http://127.0.0.1:8090/key?present=1&kind=token&id=7"   # kind token|phone; present=0
    curl -X POST "http://127.0.0.1:8090/key?search=broken"        # or ok: the key service cannot search
    curl -X POST "http://127.0.0.1:8090/loop?antenna=a&cut=1"     # a|b, cut 1|0
    curl -X POST "http://127.0.0.1:8090/battery?level=reserve"    # reserve|recovered
    curl -X POST "http://127.0.0.1:8090/external-power?on=1"      # or 0
    curl -X POST "http://127.0.0.1:8090/reset?reason=panic"       # software|panic|watchdog|brownout
    curl -X POST "http://127.0.0.1:8090/power-off"
    curl http://127.0.0.1:8090/state

A key search with no key in range goes on until the machine's own limit
(30 s) ends the check: the reason is NO_KEY. While the search is broken it
answers "unverifiable" at once: the reason is UNVERIFIABLE (K-130).
