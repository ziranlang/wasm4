#include "wasm4.h"
#include "../bytes/ziran_bytes.h"
#include <ziran_value.h>
#include <string.h>
#include <math.h>

static zx_value host, pixels;
static double elapsed;
static int first_frame;
#define SERVICE(name) zxv_get(host, zxv_string(name))

void w4_mount(zx_value services) {
  host = services;
  pixels = zxv_array();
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

void w4_draw(void) {
  zx_value colors[4];
  for (int i = 0; i < 4; ++i) {
    colors[i] = zxv_number((PALETTE[i] << 8) | 255);
  }
  /* Keep the mixer supplied while expanding the packed framebuffer. */
  for (int i = 0; i < 6400; ++i) {
    if ((i & 1023) == 0 && zxv_truth(audio_pump)) {
      zxv_call0(audio_pump);
    }
    unsigned packed = FRAMEBUFFER[i];
    for (int pixel = 0; pixel < 4; ++pixel) {
      zxv_set(pixels, zxv_number(4 * i + pixel), colors[packed & 3]);
      packed >>= 2;
    }
  }
  zxv_call1(SERVICE("present"), pixels);
}

#include "storage.c"
#include "audio.c"
