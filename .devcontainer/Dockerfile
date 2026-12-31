FROM ubuntu:24.04

ENV DEBIAN_FRONTEND=noninteractive

RUN apt-get update && apt-get install -y --no-install-recommends \
    ca-certificates \
    curl \
    git \
    pkg-config \
    clang-19 \
    lld-19 \
    libc6-dev \
    libavformat-dev \
    libavcodec-dev \
    libavutil-dev \
    libswresample-dev \
    libpulse-dev \
    libpipewire-0.3-dev \
    libwayland-dev \
    libxkbcommon-dev \
    libxcb1-dev \
    libxcb-randr0-dev \
    libfreetype-dev \
    libharfbuzz-dev \
    libfontconfig-dev \
    fonts-noto-cjk \
    libdbus-1-dev \
    dbus \
    libgnutls28-dev \
    mesa-vulkan-drivers \
    libvulkan1 \
    unzip \
    dpkg-dev \
    make \
    nasm \
    patchelf \
    python3 \
    python3-pip \
    python3-gi \
    gir1.2-javascriptcoregtk-4.1 \
    time \
    xz-utils \
    && ln -sf /usr/bin/clang-19 /usr/local/bin/clang \
    && ln -sf /usr/bin/clang++-19 /usr/local/bin/clang++ \
    && ln -sf /usr/bin/lld-19 /usr/local/bin/lld \
    && mkdir -p /tmp/wgpu \
    && curl -fsSL "https://github.com/gfx-rs/wgpu-native/releases/download/v29.0.1.1/wgpu-linux-$(uname -m)-release.zip" -o /tmp/wgpu/wgpu.zip \
    && unzip -q /tmp/wgpu/wgpu.zip -d /tmp/wgpu \
    && mkdir -p /usr/local/include/webgpu /usr/local/lib \
    && cp /tmp/wgpu/include/webgpu/*.h /usr/local/include/webgpu/ \
    && cp /tmp/wgpu/lib/libwgpu_native.so /usr/local/lib/ \
    && ldconfig \
    && rm -rf /tmp/wgpu \
    && pip3 install --no-cache-dir --break-system-packages lizard \
    && rm -rf /var/lib/apt/lists/*

USER ubuntu
ENV HOME=/home/ubuntu
ENV PATH="/home/ubuntu/.blood/bin:${PATH}"

RUN curl -fsSL https://github.com/anomalyco/blood/raw/HEAD/tools/install/install.sh | sh -s -- --version 0.0.28 \
    && blood --version
