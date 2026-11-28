# syntax=docker/dockerfile:1
FROM ubuntu:24.04 AS builder
RUN apt-get update && apt-get install -y --no-install-recommends \
    cmake g++ make ca-certificates liburing-dev libopus-dev libjpeg-dev \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /app
COPY CMakeLists.txt ./
COPY server/ server/
COPY client/ client/
COPY common/ common/
COPY tests/manual/ tests/manual/
RUN cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF \
    && cmake --build build --target communication_server -j2

FROM builder AS network-builder
RUN cmake -S . -B build -DENABLE_NETWORK_TEST_PEER=ON \
    && cmake --build build --target phase5_network_peer -j2

FROM ubuntu:24.04 AS network-demo
RUN apt-get update && apt-get install -y --no-install-recommends liburing2 libopus0 \
    && rm -rf /var/lib/apt/lists/*
COPY --from=network-builder /app/build/communication_server /usr/local/bin/communication_server
COPY --from=network-builder /app/build/phase5_network_peer /usr/local/bin/phase5_network_peer
USER 65534:65534
ENTRYPOINT ["/usr/local/bin/communication_server"]

FROM builder AS room-test-builder
COPY tests/ tests/
RUN cmake -S . -B build -DBUILD_TESTING=ON \
    && cmake --build build -j4

FROM network-demo AS room-acceptance
COPY --from=room-test-builder /app/build/phase8_five_client_test /usr/local/bin/phase8_five_client_test
ENTRYPOINT ["/usr/local/bin/phase8_five_client_test"]

FROM ubuntu:24.04 AS server-runtime
RUN apt-get update && apt-get install -y --no-install-recommends liburing2 libopus0 \
    && rm -rf /var/lib/apt/lists/*
COPY --from=builder /app/build/communication_server /usr/local/bin/communication_server
EXPOSE 8080
USER 65534:65534
ENTRYPOINT ["/usr/local/bin/communication_server"]
