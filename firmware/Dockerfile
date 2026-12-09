# The host device (FW-55, D10): the firmware's own code as a tracker on Linux,
# for the backend's end-to-end runs (its Aspire app host builds and starts it).
# Test keys only; nothing of it reaches the board.
#
# The build context is the repository's root - the contract's TEST keys live in
# contracts/ - and firmware/Dockerfile.dockerignore keeps the rest out:
#
#     docker build -f firmware/Dockerfile -t ubisum-host-device .
#     docker run --rm -p 127.0.0.1:8090:8090 -v ubisum-device:/data \
#         -v <folder with the server's root>:/trust:ro ubisum-host-device \
#         --server <host>:<port> --root /trust/<root>.der
#
# The control port listens on 0.0.0.0 inside the container: only the port
# published to the host's 127.0.0.1 reaches it. Reset and power off restart the
# program by exec, so the container's main process lives on (K-131).

# --- Build: GCC 15, C++26 as ESP-IDF compiles the firmware. ---
FROM gcc:15.3.0 AS build
RUN apt-get update \
 && apt-get install -y --no-install-recommends cmake ninja-build \
 && rm -rf /var/lib/apt/lists/*
WORKDIR /src
COPY firmware/ firmware/
COPY contracts/device/samples/protocol/v1/ contracts/device/samples/protocol/v1/
# The C++ runtime of GCC 15 is linked in: the runtime image's own is older.
RUN cmake -S firmware/host -B /build -G Ninja -DCMAKE_BUILD_TYPE=Debug \
          -DCMAKE_EXE_LINKER_FLAGS="-static-libstdc++ -static-libgcc" \
 && cmake --build /build --target ubisum_host_device

# --- Run: the program, the TEST keys, a data volume. ---
FROM debian:trixie-slim
COPY --from=build /build/hostdevice/ubisum_host_device /opt/ubisum/ubisum_host_device
COPY contracts/device/samples/protocol/v1/keys/ /opt/ubisum/keys/
RUN useradd --uid 10001 --no-create-home ubisum && mkdir /data && chown ubisum /data
USER ubisum
VOLUME /data
EXPOSE 8090
ENTRYPOINT ["/opt/ubisum/ubisum_host_device", "--keys", "/opt/ubisum/keys", "--data", "/data", "--control-bind", "0.0.0.0"]
