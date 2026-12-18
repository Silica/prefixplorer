FROM mcr.microsoft.com/devcontainers/cpp:ubuntu26.04

RUN apt-get update && export DEBIAN_FRONTEND=noninteractive \
    && apt-get -y install --no-install-recommends \
        clangd \
        libsdl3-dev \
        libsdl3-ttf-dev \
    && apt-get autoremove -y \
    && apt-get clean -y \
    && rm -rf /var/lib/apt/lists/*
