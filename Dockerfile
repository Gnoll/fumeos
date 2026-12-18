FROM debian:trixie-slim
RUN apt-get update && apt-get install -y --no-install-recommends \
      nasm make python3 binutils-aarch64-linux-gnu qemu-system-arm qemu-efi-aarch64 mtools dosfstools openssl ovmf qemu-system-x86 qemu-user ipxe-qemu novnc websockify python3-cryptography \
    && rm -rf /var/lib/apt/lists/*
WORKDIR /w
