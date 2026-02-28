# mircast-avatar

> Headless Linux AI avatar streamed over Miracast to TV.  
> PS1-style 3D rendering · Local LLM · Neural TTS · No desktop required.

## What is this?

A single C application that:
- Renders a **PS1-style low-poly 3D avatar** directly to the Linux framebuffer (no display manager, no Wayland, no X11)
- Uses a **local LLM** (llama.cpp) to generate conversation
- Speaks via **neural TTS** (Piper) with real-time lip sync
- Streams the result wirelessly to a **smart TV via Miracast** (Wi-Fi Direct)

Designed to run on any headless x86 Linux server or embedded board.

## Stack

| Layer | Technology |
|---|---|
| 3D Rendering | Raylib (DRM/KMS backend) |
| AI Brain | llama.cpp |
| Speech | Piper TTS / eSpeak-NG |
| Lip Sync | PCM amplitude analysis |
| Audio | ALSA libasound |
| Capture + Encode | GStreamer (fbdevsrc, x264enc, avenc_aac) |
| Miracast Protocol | miraclecast + wpa_supplicant |
| Event Loop | GLib / GObject |

## Architecture

See [ARCHITECTURE.md](ARCHITECTURE.md) for the full technical design.

## Hardware Requirements

- Any x86_64 Linux server or Raspberry Pi 4+
- Wi-Fi adapter with **P2P/Wi-Fi Direct support** (Atheros AR9xxx or Intel 7260 recommended)
- Miracast-compatible smart TV
- No GPU required (Mesa software rasterizer via llvmpipe)

Check your Wi-Fi adapter:
```bash
iw list | grep -A 10 "Supported interface modes"
# Look for: P2P-client, P2P-GO
```

## Quick Start

```bash
# Install dependencies
./scripts/setup.sh

# Build
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j4

# Run
LIBGL_ALWAYS_SOFTWARE=1 ./build/mircast-avatar
```

## Status

🚧 **Pre-development** — architecture and scaffolding only.

## License

MIT
