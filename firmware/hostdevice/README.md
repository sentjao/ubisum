# The host device

The tracker's firmware on a PC (FW-55): the core and the protocol assembled as
`main/app_main.cpp` assembles them on the board; only the board's seams are the
PC's. For the backend's end-to-end tests and our runs before the modem. TEST
keys only. Built by the host build (`firmware/host`), target
`ubisum_host_device`.

    ubisum_host_device --server localhost:8443 --root <server's TLS root, DER>
                       [--keys <folder>] [--data <folder>] [--control 8090]
                       [--control-bind 127.0.0.1] [--lives N]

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

## In a container (Linux)

`firmware/Dockerfile` builds the host device with GCC 15 and runs it on Debian;
the build context is the repository's root (the contract's TEST keys):

    docker build -f firmware/Dockerfile -t ubisum-host-device .
    docker run --rm -p 127.0.0.1:8090:8090 -v ubisum-device:/data         -v <folder with the server's root>:/trust:ro ubisum-host-device         --server <host>:<port> --root /trust/<root>.der

The image passes `--keys`, `--data /data` and `--control-bind 0.0.0.0`: inside
the container the control port must listen on every address, and only the port
published to the host's 127.0.0.1 reaches it. Reset and power off restart the
program by `exec` in the same process, so the container lives on (K-131).
The server's certificate must name the host in `--server`.
