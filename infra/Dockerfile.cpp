FROM debian:bookworm-slim

RUN apt-get update && apt-get install -y \
        g++-12 \
        gcc-12 \
        liburing-dev \
        libpq-dev \
        libpqxx-dev \
        libssl-dev \
        libcurl4-openssl-dev \
        libjwt-dev \
        ninja-build \
        cmake \
        git \
        ca-certificates \
        pkg-config \
    && update-alternatives --install /usr/bin/gcc gcc /usr/bin/gcc-12 50 \
    && update-alternatives --install /usr/bin/g++ g++ /usr/bin/g++-12 50 \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /work

ENTRYPOINT ["cmake"]
CMD ["--help"]