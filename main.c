#include <stdio.h>
#include <stdlib.h>
#include <signal.h>
#include <glib.h>

#include "renderer/renderer.h"
#include "ai/llm.h"
#include "ai/tts.h"
#include "audio/alsa_out.h"
#include "audio/lipsync.h"
#include "stream/gst_pipeline.h"
#include "stream/miracast.h"
#include "utils/config.h"
#include "utils/log.h"

static GMainLoop *main_loop = NULL;

static void on_sigint(int sig) {
    (void)sig;
    log_info("Shutting down...");
    if (main_loop) g_main_loop_quit(main_loop);
}

int main(int argc, char *argv[]) {
    signal(SIGINT, on_sigint);
    signal(SIGTERM, on_sigint);

    // Load config
    Config cfg = {0};
    config_load("/etc/mircast-avatar/avatar.conf", &cfg);

    // Init GLib main loop (drives GStreamer, D-Bus, timers)
    main_loop = g_main_loop_new(NULL, FALSE);

    // Init subsystems
    log_info("Initializing renderer...");
    renderer_init(cfg.resolution_w, cfg.resolution_h, cfg.fps);

    log_info("Initializing ALSA audio...");
    alsa_init(cfg.sample_rate);

    log_info("Initializing GStreamer pipeline...");
    gst_pipeline_init(&argc, &argv, &cfg);

    log_info("Connecting to miraclecast...");
    miracast_init(main_loop, cfg.device_name);

    log_info("Loading TTS engine...");
    tts_init(&cfg);

    log_info("Loading LLM model (background)...");
    llm_init_async(&cfg);

    log_info("Starting main loop...");
    g_main_loop_run(main_loop);

    // Cleanup
    llm_shutdown();
    tts_shutdown();
    gst_pipeline_shutdown();
    miracast_shutdown();
    alsa_shutdown();
    renderer_shutdown();
    g_main_loop_unref(main_loop);

    log_info("Goodbye.");
    return 0;
}
