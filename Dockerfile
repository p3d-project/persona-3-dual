# Persona 3 Dual - Multi-Platform Developer & CI Environment
#
# Based on the official BlocksDS image (Nintendo DS)
# Adds cross-compilation toolchains for Linux, Windows (MinGW-w64), and Web (Emscripten).

# ==========================================
# Base stage - used by GitHub Actions CI and inherited by devcontainer
# ==========================================
FROM skylyrac/blocksds:dev-v1.23.0 AS base

LABEL maintainer="The P3D Project"
LABEL description="Multi-platform build environment for Persona 3 Dual (NDS, PC, Web)"

ENV DEBIAN_FRONTEND=noninteractive

# Core tools, Linux/Windows PC cross-compilers, OpenGL/X11/Wayland/Audio headers for SDL3
RUN apt-get update && apt-get install -y --no-install-recommends \
    build-essential \
    ca-certificates \
    xz-utils \
    unzip \
    cmake \
    ninja-build \
    pkg-config \
    libgl-dev \
    libx11-dev \
    libxext-dev \
    libxrandr-dev \
    libxcursor-dev \
    libxi-dev \
    libxfixes-dev \
    libxss-dev \
    libwayland-dev \
    libxkbcommon-dev \
    libasound2-dev \
    libpulse-dev \
    libdbus-1-dev \
    libudev-dev \
    g++-mingw-w64-x86-64 \
    ffmpeg \
    mtools \
    libblas3 \
    liblapack3 \
    python3 \
    python3-pip \
    python3-venv \
    zip \
    gzip \
    git-lfs \
    ccache \
    && ARCH="$(dpkg --print-architecture)" \
    && if [ "$ARCH" = "amd64" ]; then apt-get install -y --no-install-recommends g++-aarch64-linux-gnu; \
       elif [ "$ARCH" = "arm64" ]; then apt-get install -y --no-install-recommends g++-x86-64-linux-gnu; fi \
    && git lfs install --system \
    && rm -rf /var/lib/apt/lists/*

# ---- Web (Emscripten SDK) ----
ENV EMSDK=/opt/emsdk
RUN git clone --depth 1 https://github.com/emscripten-core/emsdk.git "${EMSDK}" \
    && "${EMSDK}/emsdk" install latest \
    && "${EMSDK}/emsdk" activate latest \
    && rm -rf "${EMSDK}/.git"
ENV EM_CONFIG=${EMSDK}/.emscripten
ENV PATH="${EMSDK}:${EMSDK}/upstream/emscripten:${PATH}"

# Python virtual environment for CI (GitHub Actions runs as root)
COPY tools/requirements.txt /tmp/requirements.txt
RUN python3 -m venv /root/.venv \
    && /root/.venv/bin/pip install --no-cache-dir --upgrade pip \
    && /root/.venv/bin/pip install --no-cache-dir -r /tmp/requirements.txt \
    && rm -f /tmp/requirements.txt

# ==========================================
# Dev Container stage - only for developers
# ==========================================
FROM base AS devcontainer

RUN apt-get update && apt-get install -y --no-install-recommends \
    sudo \
    gdb-multiarch \
    && rm -rf /var/lib/apt/lists/*

RUN userdel -r ubuntu \
    && useradd -m aigis \
    && chown -R aigis:aigis /opt/wonderful /opt/emsdk

RUN echo "aigis ALL=(ALL) NOPASSWD:ALL" > /etc/sudoers.d/aigis \
    && chmod 0440 /etc/sudoers.d/aigis \
    && visudo -c -f /etc/sudoers.d/aigis

USER aigis

COPY tools/requirements.txt /tmp/requirements.txt
RUN python3 -m venv "$HOME/.venv" \
    && "$HOME/.venv/bin/pip" install --no-cache-dir --upgrade pip \
    && "$HOME/.venv/bin/pip" install --no-cache-dir -r /tmp/requirements.txt \
    && sudo rm -f /tmp/requirements.txt

CMD ["/bin/bash"]
