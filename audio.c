#include "../audio/mix-client.h"
#include "synth.h"

static W4Voice voices[4];

static void mix(void *samples, unsigned frames) {
  w4_voices_mix(voices, samples, frames);
}

static void audio_device(const char *request) {
  zxv_call1(zxv_service("audio"), zxv_string(request));
}

static void close_audio(void) {
  int ok = zx_audio_mix_end();
  audio_device("{\"op\":\"deviceClose\"}");
  memset(voices, 0, sizeof voices);
  if (!ok) {
    zxv_throw(zxv_string("WASM-4 audio mix failed"));
  }
}

static void pump_audio(void) {
  if (!zx_audio_mix_pump()) {
    zxv_throw(zxv_string("WASM-4 audio deadline missed"));
  }
}

void tone(uint32_t frequency, uint32_t duration, uint32_t volume, uint32_t flags) {
  w4_voice_set(voices + (flags & 3), frequency, duration, volume, flags);
  if (!voices[flags & 3].length || zxv_truth(audio_pump)) {
    return;
  }
  audio_device("{\"op\":\"deviceOpen\"}");
  if (!zx_audio_mix_begin(mix)) {
    audio_device("{\"op\":\"deviceClose\"}");
    zxv_throw(zxv_string("WASM-4 audio mix could not start"));
  }
  audio_pump = zxv_callback(pump_audio);
  audio_close = zxv_callback(close_audio);
}
