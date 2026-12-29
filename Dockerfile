
# Bare Build Environment (CI / Base)
FROM ubuntu:26.04 AS build

# Compiler versions for the whole project. Keep each in sync with its profile in conan/profiles/
# (compiler.version and tools.build:compiler_executables).
ARG GCC_VERSION=15
ARG CLANG_VERSION=21
ARG USER_UID=1000
ARG USER_GID=1000
RUN userdel -r ubuntu 2>/dev/null || true \
    && groupadd -o --gid $USER_GID developer \
    && useradd -m -s /bin/bash --uid $USER_UID --gid $USER_GID developer
ENV HOME=/home/developer

# Install only essential tools required to compile the project
RUN apt-get update && apt-get install -y \
    build-essential \
    cmake \
    gcc-${GCC_VERSION} \
    g++-${GCC_VERSION} \
    clang-${CLANG_VERSION} \
    libclang-rt-${CLANG_VERSION}-dev \
    libc++-${CLANG_VERSION}-dev \
    libc++abi-${CLANG_VERSION}-dev \
    lld-${CLANG_VERSION} \
    ninja-build \
    python3 \
    python3-pip \
    && rm -rf /var/lib/apt/lists/*

RUN update-alternatives --install /usr/bin/gcc gcc /usr/bin/gcc-${GCC_VERSION} 100 \
    && update-alternatives --install /usr/bin/g++ g++ /usr/bin/g++-${GCC_VERSION} 100

RUN pip3 install --break-system-packages "conan>=2.0"

WORKDIR /workspace

# Heavy Development Environment (Local Dev Only)
FROM build AS dev

# Install everything you need for comfortable coding and debugging
RUN apt-get update && apt-get install -y \
    sudo \
    curl \
    wget \
    git \
    gdb \
    strace \
    valgrind \
    && rm -rf /var/lib/apt/lists/*

CMD ["sleep", "infinity"]
