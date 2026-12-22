/* WASM-4 owns input mapping and presentation. OS events and device audio
 * stay behind the shared host and PCM contracts used by other C99 modules. */
#include <zx.h>
#include "wasm4.h"
#include "../audio/pcm-client.h"
#include <string.h>

static double sounds[4];
static unsigned char keys[512];
static int running, mx, my, buttons;
static double previous_frame;

static zx_value request(const char *op, int x, int y, zx_value data) {
  return zxv_call1(zxv_value_service("host"), zx_list(zxv_string(op), x, y, data));
}

static double key(zx_value name) {
  const char *names[] = {"x",      "z",   "left", "right", "up", "down",
                         "lshift", "tab", "a",    "d",     "w",  "s"};
  const int codes[] = {27, 29, 80, 79, 82, 81, 225, 43, 4, 7, 26, 22};
  for (int i = 0; i < 12; i++) {
    if (zxv_equal(name, zxv_string(names[i]))) {
      return keys[codes[i]];
    }
  }
  return 0;
}

static double mouseX(void) {
  return mx;
}

static double mouseY(void) {
  return my;
}

static double mouseButton(double button) {
  return buttons & (1 << ((int)button - 1));
}

static zx_value samples(double length, double rate) {
  (void)rate;
  return zxv_record("length", zxv_number(length), "left", zxv_array(), "right",
                    zxv_array());
}

static void left(zx_value data, double index, double value) {
  zx_set(zx_get(data, "left"), index, value);
}

static void right(zx_value data, double index, double value) {
  zx_set(zx_get(data, "right"), index, value);
}

/* Preserve the existing 12 kHz cartridge synthesizer while uploading the
 * shared audio service's 48 kHz interleaved stereo format in bounded chunks. */
static double source(zx_value data, zx_value kind) {
  (void)kind;
  int length = zxv_as_number(zx_get(data, "length")) * 4;
  double id = zx_audio_pcm_begin(length);
  if (!id) {
    zxv_throw(zxv_string("WASM-4 audio allocation failed"));
  }
  float block[2048];
  zx_value l = zx_get(data, "left"), r = zx_get(data, "right");
  for (int at = 0; at < length;) {
    int n = length - at;
    if (n > 1024) {
      n = 1024;
    }
    for (int i = 0; i < n; i++) {
      zx_value a = zx_get(l, (at + i) / 4), b = zx_get(r, (at + i) / 4);
      block[2 * i] = zxv_is_number(a) ? zxv_as_number(a) : 0;
      block[2 * i + 1] = zxv_is_number(b) ? zxv_as_number(b) : 0;
    }
    if (!zx_audio_pcm_write(id, at, block, n)) {
      zxv_throw(zxv_string("WASM-4 audio upload failed"));
    }
    at += n;
  }
  return id;
}

static void play(double sound) {
  for (int i = 0; i < 4; i++) {
    if (!sounds[i]) {
      sounds[i] = sound;
      break;
    }
  }
  zx_value req = zx_audio_command("play");
  zx_set(req, "sound", sound);
  zx_set(req, "volume", 1);
  zx_set(req, "loop", zxv_boolean(0));
  zx_value id = zx_get(zx_audio_request(req), "id");
  if (!zxv_is_number(id) || !zxv_as_number(id)) {
    zxv_throw(zxv_string("WASM-4 audio playback failed"));
  }
}

static void stop(double sound) {
  for (int i = 0; i < 4; i++) {
    if (sounds[i] == sound) {
      sounds[i] = 0;
    }
  }
  zx_value req = zx_audio_command("unload");
  zx_set(req, "id", sound);
  zx_audio_request(req);
}

static void present(zx_value pixels) {
  if (!zxv_truth(request("present", 160, 160, pixels))) {
    zxv_throw(zxv_string("WASM-4 presentation failed"));
  }
}

#include "player.c"

static zx_value frame(void) {
  double now = zxv_now();
  while (1) {
    zx_value event = request("event", 0, 0, zxv_null());
    if (!zxv_is_array(event)) {
      break;
    }
    int type = zxv_as_number(zx_get(event, 0)), x = zxv_as_number(zx_get(event, 1)),
        y = zxv_as_number(zx_get(event, 2));
    if (type == 1) {
      running = 0;
    } else if (type == 4 && !x) {
      memset(keys, 0, sizeof keys);
      buttons = 0;
    } else if (type == 7 && x >= 0 && x < 512) {
      keys[x] = y != 0;
    } else if (type == 5) {
      mx = x;
      my = y;
    } else if (type == 6 && x >= 0 && x < 3) {
      /* The host orders middle before right; WASM-4 uses right before middle. */
      int bit = x == 1 ? 2 : x == 2 ? 1 : 0;
      buttons = (buttons & ~(1 << bit)) | ((y != 0) << bit);
    }
  }
  if (!running) {
    for (int i = 0; i < 4; i++) {
      if (sounds[i]) {
        stop(sounds[i]);
      }
    }
    request("close", 0, 0, zxv_null());
    return zxv_undefined();
  }
  w4_step((now - previous_frame) / 1000);
  previous_frame = now;
  w4_draw();
  double delay = 1000.0 / 60 - (zxv_now() - now);
  zxv_method1(zxv_delay(zxv_number(delay > 1 ? delay : 1)), "then",
              zxv_callback(frame));
  return zxv_undefined();
}

static void w4_play(zx_value update, zx_value start, zx_value load, zx_value save) {
  memset(keys, 0, sizeof keys);
  buttons = mx = my = 0;
  if (!zxv_truth(request("open", 640, 640, zxv_string("WASM-4")))) {
    zxv_throw(zxv_string("WASM-4 window could not open"));
  }
  w4_mount(zxv_record("update", update, "load", load, "save", save, "key",
                      zxv_callback(key), "mouseX", zxv_callback(mouseX), "mouseY",
                      zxv_callback(mouseY), "mouseButton", zxv_callback(mouseButton),
                      "samples", zxv_callback(samples), "left", zxv_callback(left),
                      "right", zxv_callback(right), "present", zxv_callback(present),
                      "source", zxv_callback(source), "play", zxv_callback(play),
                      "stop", zxv_callback(stop)));
  previous_frame = zxv_now();
  running = 1;
  if (zxv_truth(start)) {
    zxv_call0(start);
  }
  frame();
}

static void zx_module_init(void) {
  zxv_type_source("export declare function w4_play(update: () => void, start: (() => "
                  "void) | undefined, load: () => string | undefined, save: (data: "
                  "string) => boolean): void;\n");
  zxv_export("w4_play", zxv_callback(w4_play));
}
