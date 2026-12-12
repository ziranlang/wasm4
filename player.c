#include "wasm4.h"
#include "../bytes/ziran_bytes.h"
#include <ziran_value.h>
#include <string.h>
#include <math.h>

static zx_value host, voices[4];
static double elapsed;
static int first_frame;
#define SERVICE(name) zxv_get(host, zxv_string(name))

void w4_mount(zx_value services) {
  host = services;
  for (int i = 0; i < 4; ++i) {
    voices[i] = zxv_undefined();
  }
  first_frame = 1;
  elapsed = 0;
}

static int down(const char *name) {
  return zxv_truth(zxv_call1(SERVICE("key"), zxv_string(name)));
}

static uint8_t pad(const char *one, const char *two, const char *left,
                   const char *right, const char *up, const char *down_key) {
  return down(one) | (down(two) << 1) | (down(left) << 4) | (down(right) << 5) |
         (down(up) << 6) | (down(down_key) << 7);
}

void w4_step(double dt) {
  elapsed += dt;
  if (!first_frame && elapsed < 1.0 / 60) {
    return;
  }
  first_frame = 0;
  elapsed = fmod(elapsed, 1.0 / 60);
  *GAMEPAD1 = pad("x", "z", "left", "right", "up", "down");
  *GAMEPAD2 = pad("lshift", "tab", "a", "d", "w", "s");
  *MOUSE_X = (int)floor(zxv_as_number(zxv_call0(SERVICE("mouseX"))) / 4);
  *MOUSE_Y = (int)floor(zxv_as_number(zxv_call0(SERVICE("mouseY"))) / 4);
  *MOUSE_BUTTONS = 0;
  for (int i = 0; i < 3; ++i) {
    if (zxv_truth(zxv_call1(SERVICE("mouseButton"), zxv_number(i + 1)))) {
      *MOUSE_BUTTONS |= 1 << i;
    }
  }
  if (!(*SYSTEM_FLAGS & SYSTEM_PRESERVE_FRAMEBUFFER)) {
    memset(FRAMEBUFFER, 0, sizeof w4_framebuffer);
  }
  zxv_call0(SERVICE("update"));
}

static void set_color(int index) {
  unsigned rgb = PALETTE[index];
  zxv_call3(SERVICE("color"), zxv_number(((rgb >> 16) & 255) / 255.0),
            zxv_number(((rgb >> 8) & 255) / 255.0), zxv_number((rgb & 255) / 255.0));
}

void w4_draw(void) {
  set_color(0);
  zxv_call0(SERVICE("background"));
  int current = 0;
  for (int y = 0; y < 160; ++y) {
    int start = 0, color = 0;
    for (int x = 0; x <= 160;) {
      int packed = x < 160 ? FRAMEBUFFER[40 * y + x / 4] : 0;
      int index = (packed >> ((x & 3) * 2)) & 3;
      if (index != color) {
        if (color != 0) {
          if (current != color) {
            set_color(color);
          }
          current = color;
          zxv_call3(SERVICE("span"), zxv_number(start), zxv_number(y),
                    zxv_number(x - start));
        }
        start = x;
        color = index;
      }
      x += (x % 4 == 0 && packed == index * 85) ? 4 : 1;
    }
  }
}

unsigned diskw(const void *src, unsigned size) {
  const uint8_t *bytes = src;
  if (size > 1024) {
    size = 1024;
  }
  /* The game filesystem transports strings as UTF-8. Keep arbitrary bytes lossless. */
  char hex[2049];
  zx_hex_encode(bytes, hex, size);
  hex[2 * size] = 0;
  zx_value result = zxv_call1(SERVICE("save"), zxv_string(hex));
  return zxv_equal(result, zxv_boolean(1)) ? size : 0;
}

unsigned diskr(void *dest, unsigned size) {
  zx_value data = zxv_call0(SERVICE("load"));
  if (!zxv_is_string(data) || zxv_length(data) > 2048 || (int)zxv_length(data) % 2) {
    return 0;
  }
  unsigned available = (unsigned)zxv_length(data) / 2;
  if (size > available) {
    size = available;
  }
  uint16_t hex[2048];
  for (unsigned i = 0; i < 2 * size; i++) {
    hex[i] = zxv_char_code(data, i);
  }
  return zx_hex_decode(hex, dest, size) ? size : 0;
}

static double pitch(unsigned value, unsigned flags) {
  if (flags & TONE_NOTE_MODE) {
    double note = (value & 255) + (value >> 8) / 256.0;
    return 440 * pow(2, (note - 69) / 12);
  }
  return value;
}

/* Render each channel independently. A new note cuts the previous one short. */
void tone(uint32_t frequency, uint32_t duration, uint32_t volume, uint32_t flags) {
  const int rate = 12000, per_frame = rate / 60;
  int attack = (duration >> 24) * per_frame;
  int decay = ((duration >> 16) & 255) * per_frame;
  int sustain = (duration & 255) * per_frame;
  int release = ((duration >> 8) & 255) * per_frame;
  int length = attack + decay + sustain + release;
  int channel = flags & 3, pan = flags & 48;
  if (zxv_truth(voices[channel])) {
    zxv_call1(SERVICE("stop"), voices[channel]);
    voices[channel] = zxv_undefined();
  }
  if (!length) {
    return;
  }
  double level = (volume & 255) / 100.0;
  double peak = ((volume >> 8) & 255) / 100.0;
  if (level > 1) {
    level = 1;
  }
  if (peak == 0 || peak > 1) {
    peak = 1;
  }
  double begin = pitch(frequency & 65535, flags);
  double end = (frequency >> 16) ? pitch(frequency >> 16, flags) : begin;
  const double duty[] = {0.125, 0.25, 0.5, 0.75};
  zx_value samples =
      zxv_call2(SERVICE("samples"), zxv_number(length), zxv_number(rate));
  double phase = 0;
  unsigned noise = 1;
  for (int i = 0; i < length; ++i) {
    double amplitude = level;
    if (i < attack) {
      amplitude = peak * i / attack;
    } else if (i < attack + decay) {
      amplitude = peak + (level - peak) * (i - attack) / decay;
    } else if (i >= length - release) {
      amplitude *= (double)(length - i) / release;
    }
    double wave;
    if (channel == TONE_NOISE) {
      wave = (noise & 1) ? 1 : -1;
    } else if (channel == TONE_TRIANGLE) {
      wave = 4 * fabs(phase - 0.5) - 1;
    } else {
      wave = phase < duty[(flags >> 2) & 3] ? 1 : -1;
    }
    phase += (begin + (end - begin) * i / length) / rate;
    if (phase >= 1) {
      phase -= floor(phase);
      noise ^= noise << 7;
      noise ^= noise >> 9;
    }
    zx_value value = zxv_number(0.25 * amplitude * wave);
    if (pan != TONE_PAN_RIGHT) {
      zxv_call3(SERVICE("left"), samples, zxv_number(i), value);
    }
    if (pan != TONE_PAN_LEFT) {
      zxv_call3(SERVICE("right"), samples, zxv_number(i), value);
    }
  }
  voices[channel] = zxv_call2(SERVICE("source"), samples, zxv_string("static"));
  zxv_call1(SERVICE("play"), voices[channel]);
}
