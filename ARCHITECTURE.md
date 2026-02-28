# MirCast Avatar — Technical Architecture

> Headless Linux AI Avatar streamed over Miracast to TV  
> All-C stack · No desktop environment · Local AI inference · Real-time audio

---

## Table of Contents

1. [Project Overview](#1-project-overview)
2. [System Architecture](#2-system-architecture)
3. [Component Specifications](#3-component-specifications)
4. [Hardware Requirements](#4-hardware-requirements)
5. [Boot & Initialization Sequence](#5-boot--initialization-sequence)
6. [Repository Structure](#6-repository-structure)
7. [Build & Dependencies](#7-build--dependencies)
8. [Configuration](#8-configuration)
9. [Performance Targets](#9-performance-targets)
10. [Future Considerations](#10-future-considerations)

---

## 1. Project Overview

MirCast Avatar is a headless Linux application that renders a real-time 3D AI avatar
(PS1-style low-poly aesthetic) with neural speech synthesis and streams the output
wirelessly to a TV via the **Miracast (Wi-Fi Display / WFD)** protocol.

No desktop environment. No display manager. The application runs as a systemd service
and owns the entire display pipeline from framebuffer to TV screen.

### Design Goals

- **Zero desktop dependency** — pure framebuffer rendering via DRM/KMS or `/dev/fb0`
- **All-C/C++ stack** — minimal overhead, deterministic real-time performance
- **Local AI inference** — no cloud dependency for TTS or LLM
- **Single binary deployment** — suitable for embedded or headless server hardware
- **Miracast output** — streams to any compatible smart TV over Wi-Fi Direct

---

## 2. System Architecture

### 2.1 Layer Overview

```
┌─────────────────────────────────────────────────────────────┐
│                     Application Layer                        │
│                                                             │
│   User Input ──► llama.cpp (LLM) ──► Piper TTS             │
│                                           │                 │
│                                       PCM audio             │
│                                       │        │            │
│                                ALSA sink    Lip sync        │
│                                                  │          │
│   Raylib (DRM/KMS) ◄──── mouth shapes ───────────┘         │
│         │                                                   │
│    /dev/fb0 (framebuffer)                                   │
│         │                                                   │
├─────────┼───────────────────────────────────────────────────┤
│         │            Capture & Encode Layer                 │
│   GStreamer                                                 │
│    ├── kmssrc / fbdevsrc ──► x264enc ──► H.264              │
│    └── alsasrc ──────────► avenc_aac ──► AAC                │
│                                  │                          │
│                             mpegtsmux ──► rtpmp2tpay        │
├──────────────────────────────────┼──────────────────────────┤
│                                  │     Transport Layer      │
│                           miraclecast                       │
│                                  │ WFD / RTP / UDP          │
│                        wpa_supplicant (Wi-Fi Direct P2P)    │
└──────────────────────────────────┼──────────────────────────┘
                                   │ 802.11 Wi-Fi Direct
                               Smart TV
```

### 2.2 Component Map

| Layer | Component | Technology | Role |
|---|---|---|---|
| Application | Avatar Renderer | Raylib (DRM backend) | 3D rendering, PS1 style |
| Application | AI Brain | llama.cpp | Local LLM, conversation |
| Application | TTS Engine | Piper TTS | Neural speech, PCM output |
| Application | Lip Sync | Amplitude / rhubarb | PCM → mouth shapes |
| Audio | PCM Output | ALSA libasound | Direct audio device access |
| Capture | Video Capture | GStreamer fbdevsrc/kmssrc | Framebuffer → encode pipeline |
| Encode | Video Encode | GStreamer x264enc | H.264 baseline, zerolatency |
| Encode | Audio Encode | GStreamer avenc_aac | AAC-LC 128kbps |
| Mux | Container | GStreamer mpegtsmux | MPEG-TS (required by WFD) |
| Transport | Miracast/WFD | miraclecast | WFD negotiation + RTP stream |
| Transport | Wi-Fi Direct | wpa_supplicant | P2P connection management |
| Glue | Event Loop | GLib / GObject | D-Bus, signals, timers |

---

## 3. Component Specifications

### 3.1 3D Avatar Renderer

**Library:** [Raylib](https://www.raylib.com/) with `PLATFORM_DRM` backend

Raylib's DRM backend renders directly to `/dev/dri/card0` via KMS without any
compositor, Wayland session, or X server.

**PS1 Aesthetic Techniques:**
- Low-poly models (< 500 triangles for avatar head)
- Affine texture mapping (no perspective correction) — the classic PS1 "wobbly" look
- Integer vertex snapping to simulate PS1 fixed-point geometry
- Dithered shading, limited color palette
- Vertex wobble: small per-frame random offset on model vertices

**Rendering targets:**
- Resolution: `1280x720` @ 30fps
- Output: writes directly to framebuffer via DRM page flip
- Software fallback: `LIBGL_ALWAYS_SOFTWARE=1` via Mesa llvmpipe (no GPU needed)

**Avatar skeleton (minimal):**
- Head mesh with blend shapes: neutral / mouth-open / mouth-half / eyes-closed
- Driven each frame by lip sync state and emotion flag from LLM output

**Init:**
```c
// Raylib DRM init — no desktop required
SetConfigFlags(FLAG_FULLSCREEN_MODE);
InitWindow(1280, 720, "mircast-avatar");
// Raylib detects DISPLAY absence and uses DRM backend automatically
```

---

### 3.2 LLM — AI Brain

**Library:** [llama.cpp](https://github.com/ggerganov/llama.cpp)

Runs quantized GGUF models entirely on CPU. Inference runs in a dedicated thread,
pushing text tokens to the TTS queue as they are generated (streaming inference).

**Recommended models:**

| Model | Size (Q4_K_M) | RAM | Speed (i5 CPU) |
|---|---|---|---|
| Llama 3.2 3B | ~2 GB | 3 GB | ~15 tok/s |
| Phi-3 Mini 3.8B | ~2.3 GB | 3.5 GB | ~12 tok/s |
| Mistral 7B | ~4.1 GB | 6 GB | ~6 tok/s |

**Integration:**
- System prompt defines avatar personality, response format, and emotion tags
- Emotion tags in output (e.g. `[happy]`, `[thinking]`) map to avatar animation states
- Context window: 2048 tokens sufficient for single-session conversation
- Text streamed token-by-token to TTS for minimum perceived latency

---

### 3.3 Text-to-Speech

**Primary:** [Piper TTS](https://github.com/rhasspy/piper) — neural, natural-sounding, CPU-only  
**Fallback:** [eSpeak-NG](https://github.com/espeak-ng/espeak-ng) — robotic, near-zero latency, pure C

**Piper specs:**
- ONNX Runtime backend, runs on CPU
- Output: 16-bit PCM, 22050 Hz mono
- Latency: ~100–200ms for short sentences
- Voice models: ~50MB ONNX files, many voices available

**eSpeak-NG fallback:**
- Pure C library, < 1ms latency
- Robotic voice actually fits PS1 retro aesthetic well
- Direct PCM output, no external model files needed

**PCM routing:**
```
Piper/eSpeak PCM output
    ├──► ALSA snd_pcm_writei()   (real-time audio to speaker)
    └──► Lip sync analyzer       (amplitude/phoneme extraction)
```

---

### 3.4 Lip Sync

**Approach A — Amplitude (simple, sufficient for PS1 fidelity):**
- Analyze RMS energy of 20ms PCM windows
- Map to 3 mouth states: `CLOSED` / `HALF` / `OPEN`
- ~3 lines of math, zero latency

```c
float rms = 0;
for (int i = 0; i < frame_samples; i++)
    rms += pcm[i] * pcm[i];
rms = sqrtf(rms / frame_samples);
MouthState state = rms < 0.1 ? CLOSED : rms < 0.4 ? HALF : OPEN;
```

**Approach B — rhubarb-lip-sync (accurate, more complex):**
- [rhubarb-lip-sync](https://github.com/DanielSWolf/rhubarb-lip-sync) analyzes PCM
- Outputs phoneme mouth cues: A B C D E F G H X
- Map each cue to a distinct mouth blend shape on the avatar
- Run in a background thread ahead of playback for zero-latency cue delivery

---

### 3.5 Audio Pipeline

**Library:** ALSA `libasound`

Direct PCM device access — no PulseAudio, PipeWire, or audio server required.

```c
snd_pcm_t *handle;
snd_pcm_open(&handle, "default", SND_PCM_STREAM_PLAYBACK, 0);
snd_pcm_set_params(handle, SND_PCM_FORMAT_S16_LE,
    SND_PCM_ACCESS_RW_INTERLEAVED, 1, 22050, 1, 50000); // 50ms latency
snd_pcm_writei(handle, pcm_buffer, frame_count);
```

GStreamer captures the same ALSA device output via `alsasrc` for Miracast encoding.

---

### 3.6 GStreamer Pipeline

**Version:** GStreamer 1.20+

Full pipeline (framebuffer capture → H.264+AAC → MPEG-TS → RTP):

```bash
gst-launch-1.0 \
  fbdevsrc ! video/x-raw,framerate=30/1 \
    ! x264enc tune=zerolatency bitrate=3000 speed-preset=ultrafast \
    ! queue ! mux. \
  alsasrc ! audioconvert \
    ! avenc_aac bitrate=128000 \
    ! queue ! mux. \
  mpegtsmux name=mux \
    ! rtpmp2tpay \
    ! udpsink host=<miraclecast_sink> port=<wfd_port>
```

**In-process C API (preferred over subprocess):**
```c
GstElement *pipeline = gst_parse_launch(pipeline_str, NULL);
gst_element_set_state(pipeline, GST_STATE_PLAYING);
// pipeline runs in background, GLib main loop drives it
```

**Stream parameters:**

| Parameter | Value | Notes |
|---|---|---|
| Video codec | H.264 Baseline | Required by WFD spec |
| Video bitrate | 3000 kbps | Good quality at 720p30 |
| Audio codec | AAC-LC | Required by WFD spec |
| Audio bitrate | 128 kbps | Stereo |
| Container | MPEG-TS | Required by WFD spec |
| Transport | RTP/UDP | Delivered by miraclecast |
| Total bitrate | ~3.5 Mbps | Well within 802.11n range |

---

### 3.7 Miracast / WFD Protocol

**Libraries:** [miraclecast](https://github.com/albfan/miraclecast) + `wpa_supplicant`

miraclecast runs as a system daemon and exposes a D-Bus interface. Your application
controls it via GLib D-Bus calls.

**WFD session flow:**
```
1. wpa_supplicant scans for P2P peers (TVs advertising WFD)
2. miraclecast handles WFD capability exchange (resolution, codec, audio)
3. TV connects via Wi-Fi Direct
4. miraclecast signals D-Bus: session ready, sink address available
5. GStreamer pipeline starts, points udpsink at sink address/port
6. TV receives and displays stream
```

**D-Bus control from your app:**
```c
GDBusConnection *conn = g_bus_get_sync(G_BUS_TYPE_SYSTEM, NULL, NULL);
// Call miraclecast D-Bus methods to start/stop sessions
g_dbus_connection_call_sync(conn, "org.freedesktop.miracle.wfd", ...);
```

**Wi-Fi adapter requirement:**  
Must support simultaneous `P2P-GO` and `P2P-client` modes.

```bash
# Verify your adapter
iw list | grep -A 10 "Supported interface modes"
# Look for: P2P-client and P2P-GO
```

**Recommended chipsets:** Atheros AR9xxx (ath9k driver), Intel 7260/8260

---

## 4. Hardware Requirements

| Component | Minimum | Recommended |
|---|---|---|
| CPU | Any x86_64 with SSE4 | Intel Core i3 4th gen+ |
| RAM | 512 MB (eSpeak) | 4 GB (Piper + LLM) |
| Wi-Fi Adapter | Atheros AR9xxx (P2P support) | Intel 7260 PCIe |
| GPU | Not required | Any (offloads encode) |
| Storage | 4 GB | 16 GB SSD |
| TV | Any Miracast/WFD compatible | HDMI 2.0 with WFD |

### Framebuffer Setup

```bash
# /etc/default/grub
GRUB_GFXMODE=1280x720x32
GRUB_GFXPAYLOAD_LINUX=keep
# Then: sudo update-grub && reboot

# Headless: enable virtual KMS display (kernel 5.14+)
modprobe vkms

# Verify framebuffer
cat /sys/class/graphics/fb0/virtual_size
# Expected: 1280,720
```

---

## 5. Boot & Initialization Sequence

```
systemd boots (no display manager, no DE)
    │
    ├── wpa_supplicant.service  (Wi-Fi Direct P2P scanning)
    ├── miracled.service        (Miracast WFD daemon)
    └── mircast-avatar.service  (your application)
            │
            ├── 1. DRM/KMS init via Raylib (claim /dev/dri/card0)
            ├── 2. ALSA PCM device open
            ├── 3. GLib main loop start
            ├── 4. llama.cpp model load (background thread)
            ├── 5. Piper TTS model load (background thread)
            ├── 6. GStreamer pipeline build + PLAYING state
            ├── 7. D-Bus connect to miraclecast, await TV connection
            ├── 8. Avatar render loop start (30fps)
            └── 9. On TV connected: begin streaming
```

### systemd Service Unit

```ini
# /etc/systemd/system/mircast-avatar.service
[Unit]
Description=MirCast Avatar
After=network.target wpa_supplicant.service miracled.service

[Service]
ExecStart=/usr/local/bin/mircast-avatar
Restart=always
User=mircast
Group=video
Environment=LIBGL_ALWAYS_SOFTWARE=1

[Install]
WantedBy=multi-user.target
```

---

## 6. Repository Structure

```
mircast-avatar/
├── CMakeLists.txt
├── README.md
├── ARCHITECTURE.md            ← this document
├── src/
│   ├── main.c                 ← entry point, GLib main loop
│   ├── renderer/
│   │   ├── renderer.c         ← Raylib DRM init, render loop
│   │   ├── avatar.c           ← PS1 mesh, blend shapes, animation
│   │   └── ps1_fx.c           ← affine texture, vertex wobble, dither
│   ├── ai/
│   │   ├── llm.c              ← llama.cpp wrapper, inference thread
│   │   └── tts.c              ← Piper/eSpeak wrapper, PCM queue
│   ├── audio/
│   │   ├── alsa_out.c         ← ALSA PCM playback
│   │   └── lipsync.c          ← PCM amplitude → mouth state
│   ├── stream/
│   │   ├── gst_pipeline.c     ← GStreamer pipeline setup
│   │   └── miracast.c         ← miraclecast D-Bus control
│   └── utils/
│       ├── config.c           ← config file parser
│       └── log.c              ← logging
├── assets/
│   ├── models/                ← .obj or .gltf avatar meshes
│   ├── textures/              ← PS1-style low-res textures
│   └── voices/                ← Piper .onnx voice models
├── config/
│   └── avatar.conf            ← runtime configuration
└── scripts/
    ├── setup.sh               ← dependency installation
    └── flash.sh               ← deploy to headless server
```

---

## 7. Build & Dependencies

### System Dependencies

```bash
# Debian/Ubuntu
sudo apt install \
  libraylib-dev \
  libgstreamer1.0-dev \
  libgstreamer-plugins-base1.0-dev \
  gstreamer1.0-plugins-good \
  gstreamer1.0-plugins-bad \
  libglib2.0-dev \
  libdbus-1-dev \
  libasound2-dev \
  libdrm-dev \
  miraclecast \
  wpasupplicant
```

### Source Dependencies (build from source)

```bash
# llama.cpp
git clone https://github.com/ggerganov/llama.cpp
cd llama.cpp && make -j4 LLAMA_OPENBLAS=1

# Piper TTS
git clone https://github.com/rhasspy/piper
cd piper && cmake -B build && cmake --build build
```

### Build

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j4
sudo cmake --install build
```

---

## 8. Configuration

```ini
# /etc/mircast-avatar/avatar.conf

[llm]
model_path = /usr/share/mircast/models/phi-3-mini-q4.gguf
context_size = 2048
system_prompt = You are a helpful retro AI assistant. Respond concisely.

[tts]
engine = piper                          # piper | espeak
piper_model = /usr/share/mircast/voices/en_US-lessac-medium.onnx
sample_rate = 22050

[renderer]
resolution_w = 1280
resolution_h = 720
fps = 30
ps1_wobble = true
ps1_affine = true

[stream]
video_bitrate_kbps = 3000
audio_bitrate_kbps = 128
gst_pipeline_debug = false

[miracast]
device_name = MirCast-Avatar
preferred_tv =                          # leave blank to connect to first discovered TV
```

---

## 9. Performance Targets

| Metric | Target | Notes |
|---|---|---|
| Render FPS | 30fps | Sufficient for smooth avatar |
| H.264 encode latency | < 50ms | zerolatency preset |
| TTS latency (Piper) | < 200ms | First word audible |
| LLM first token | < 500ms | Phi-3 Mini on i3 |
| Total A/V latency to TV | < 500ms | WFD spec maximum |
| CPU usage (total) | < 80% | Leaves headroom for stability |
| RAM usage | < 2 GB | With 3B model loaded |

### CPU Budget (estimated, Intel Core i3)

```
llama.cpp inference thread    ~30%
Piper TTS                     ~15%
GStreamer x264enc              ~20%
Raylib renderer (software)    ~10%
ALSA + lip sync                ~2%
GStreamer audio pipeline        ~3%
─────────────────────────────────
Total                         ~80%
```

---

## 10. Future Considerations

- **Hardware H.264 encode** — use `vaapih264enc` or `nvh264enc` if GPU is added, freeing ~20% CPU
- **Wake word detection** — add `pocketsphinx` or `whisper.cpp` for voice-activated input
- **STT input** — `whisper.cpp` (C++ library) for full voice conversation loop
- **Multiple TV support** — miraclecast supports multiple simultaneous WFD sinks
- **HDMI fallback** — if Miracast unavailable, DRM output goes directly to physical HDMI
- **USB gadget mode** — on supported hardware (RPi CM4), stream over USB-C as a display adapter
- **Emotion from LLM** — parse structured emotion tags from LLM output to drive avatar animations beyond lip sync

---

## References

- [Wi-Fi Display (WFD) Specification — Wi-Fi Alliance](https://www.wi-fi.org)
- [miraclecast](https://github.com/albfan/miraclecast)
- [Raylib DRM/KMS platform](https://github.com/raysan5/raylib/blob/master/src/platforms/rcore_drm.c)
- [llama.cpp](https://github.com/ggerganov/llama.cpp)
- [Piper TTS](https://github.com/rhasspy/piper)
- [GStreamer documentation](https://gstreamer.freedesktop.org/documentation/)
- [rhubarb-lip-sync](https://github.com/DanielSWolf/rhubarb-lip-sync)
