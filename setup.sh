#!/bin/bash
set -e

echo "=== MirCast Avatar — Dependency Setup ==="

# System packages
sudo apt update
sudo apt install -y \
  build-essential cmake pkg-config git \
  libglib2.0-dev libdbus-1-dev \
  libgstreamer1.0-dev \
  libgstreamer-plugins-base1.0-dev \
  gstreamer1.0-plugins-good \
  gstreamer1.0-plugins-bad \
  gstreamer1.0-plugins-ugly \
  libasound2-dev \
  libdrm-dev \
  libraylib-dev \
  wpasupplicant \
  miraclecast

# llama.cpp
if [ ! -d "vendor/llama.cpp" ]; then
  echo "Cloning llama.cpp..."
  mkdir -p vendor
  git clone --depth=1 https://github.com/ggerganov/llama.cpp vendor/llama.cpp
  make -C vendor/llama.cpp -j$(nproc) libllama.a
fi

# Piper TTS
if [ ! -d "vendor/piper" ]; then
  echo "Cloning Piper TTS..."
  git clone --depth=1 https://github.com/rhasspy/piper vendor/piper
  cmake -B vendor/piper/build vendor/piper
  cmake --build vendor/piper/build -j$(nproc)
fi

echo ""
echo "=== Setup complete ==="
echo "Download a model: https://huggingface.co/microsoft/Phi-3-mini-4k-instruct-gguf"
echo "Download a Piper voice: https://github.com/rhasspy/piper/blob/master/VOICES.md"
echo "Place models in: assets/models/ and assets/voices/"
