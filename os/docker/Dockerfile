# Build environment for the flipper Linux image (Buildroot).
FROM debian:bookworm
RUN apt-get update && apt-get install -y --no-install-recommends \
        build-essential bc bison flex file wget curl ca-certificates cpio unzip rsync git \
        python3 python3-setuptools perl libncurses-dev libssl-dev which xz-utils zstd \
        mtools dosfstools e2fsprogs squashfs-tools openssl locales \
    && rm -rf /var/lib/apt/lists/* \
    && sed -i 's/# en_US.UTF-8/en_US.UTF-8/' /etc/locale.gen && locale-gen
ENV LANG=en_US.UTF-8
RUN useradd -m -u 1000 builder && mkdir -p /br /out /dl && chown builder /br /out /dl
USER builder
WORKDIR /home/builder
