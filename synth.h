#ifndef W4_SYNTH_H
#define W4_SYNTH_H
#include "wasm4.h"
#include <math.h>

/* Value-free 12 kHz channel state; each sample spans four 48 kHz frames. */
typedef struct {
  unsigned attack, decay, release, length, at, sub, channel, pan, noise;
  double level, peak, begin, end, duty, phase, sample;
} W4Voice;

static double w4_pitch(unsigned value, unsigned flags) {
  return flags & TONE_NOTE_MODE
             ? 440 * pow(2, ((value & 255) + (value >> 8) / 256.0 - 69) / 12)
             : value;
}

static void w4_voice_set(W4Voice *v, unsigned frequency, unsigned duration,
                         unsigned volume, unsigned flags) {
  *v = (W4Voice){0};
  v->attack = (duration >> 24) * 200;
  v->decay = ((duration >> 16) & 255) * 200;
  v->release = ((duration >> 8) & 255) * 200;
  v->length = v->attack + v->decay + v->release + (duration & 255) * 200;
  v->channel = flags & 3;
  v->pan = flags & 48;
  v->noise = 1;
  v->level = fmin((volume & 255) / 100.0, 1);
  v->peak = ((volume >> 8) & 255) / 100.0;
  if (!v->peak || v->peak > 1) {
    v->peak = 1;
  }
  v->begin = w4_pitch(frequency & 65535, flags);
  v->end = frequency >> 16 ? w4_pitch(frequency >> 16, flags) : v->begin;
  const double duty[] = {.125, .25, .5, .75};
  v->duty = duty[(flags >> 2) & 3];
}

static double w4_voice_sample(W4Voice *v) {
  unsigned i = v->at++;
  double amplitude = v->level;
  if (i < v->attack) {
    amplitude = v->peak * i / v->attack;
  } else if (i < v->attack + v->decay) {
    amplitude = v->peak + (v->level - v->peak) * (i - v->attack) / v->decay;
  } else if (i >= v->length - v->release) {
    amplitude *= (double)(v->length - i) / v->release;
  }
  double wave = v->channel == TONE_NOISE      ? (v->noise & 1 ? 1 : -1)
                : v->channel == TONE_TRIANGLE ? 4 * fabs(v->phase - .5) - 1
                : v->phase < v->duty          ? 1
                                              : -1;
  v->phase += (v->begin + (v->end - v->begin) * i / v->length) / 12000;
  if (v->phase >= 1) {
    v->phase -= floor(v->phase);
    v->noise ^= v->noise << 7;
    v->noise ^= v->noise >> 9;
  }
  return .25 * amplitude * wave;
}

static void w4_voices_mix(W4Voice *voices, float *samples, unsigned frames) {
  for (unsigned frame = 0; frame < frames; frame++) {
    for (unsigned channel = 0; channel < 4; channel++) {
      W4Voice *v = voices + channel;
      if (v->at >= v->length && !v->sub) {
        continue;
      }
      if (!v->sub) {
        v->sample = w4_voice_sample(v);
      }
      if (v->pan != TONE_PAN_RIGHT) {
        samples[frame * 2] += v->sample;
      }
      if (v->pan != TONE_PAN_LEFT) {
        samples[frame * 2 + 1] += v->sample;
      }
      v->sub = (v->sub + 1) & 3;
    }
  }
}
#endif
