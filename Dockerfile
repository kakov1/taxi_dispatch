FROM ghcr.io/userver-framework/ubuntu-22.04-userver-base:latest

WORKDIR /app

COPY . .

RUN rm -rf build && mkdir build && cd build && \
    cmake .. -DCMAKE_BUILD_TYPE=Release && \
    make -j$(nproc)

CMD ["./build/taxi_dispatch", "--config", "./build/static_config.yaml"]