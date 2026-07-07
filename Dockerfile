FROM ghcr.io/userver-framework/ubuntu-22.04-userver-base:latest AS builder

WORKDIR /app
COPY . .

ARG BUILD_CORES=4

RUN rm -rf build && mkdir build && cd build && \
    cmake .. -DCMAKE_BUILD_TYPE=Release && \
    make -j${BUILD_CORES}

FROM ubuntu:22.04

RUN apt-get update && apt-get install -y --no-install-recommends \
    libstdc++6 \
    libssl3 \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /app

COPY --from=builder /app/build/geo_matcher /app/geo_matcher
COPY --from=builder /app/build/static_config.yaml /app/static_config.yaml

CMD ["/app/taxi_dispatch", "--config", "/app/static_config.yaml"]
