FROM ubuntu:24.04

ENV DEBIAN_FRONTEND=noninteractive
ENV LC_ALL=C.UTF-8
ENV LANG=C.UTF-8

# Standard Buildroot, Linux kernel, and U-Boot (Allwinner H700) build dependencies
RUN apt-get update && apt-get install -y --no-install-recommends \
    bash \
    bc \
    binutils \
    bison \
    build-essential \
    bzip2 \
    ca-certificates \
    cpio \
    curl \
    device-tree-compiler \
    dosfstools \
    e2fsprogs \
    file \
    findutils \
    flex \
    gawk \
    git \
    gzip \
    libncurses-dev \
    libssl-dev \
    locales \
    mtools \
    patch \
    perl \
    python3 \
    python3-dev \
    python3-pyelftools \
    python3-setuptools \
    rsync \
    sed \
    swig \
    tar \
    u-boot-tools \
    unzip \
    wget \
    xz-utils \
    && rm -rf /var/lib/apt/lists/*

WORKDIR /work
