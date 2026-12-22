/* WASM-4 owns input mapping and presentation. OS events and device audio
 * stay behind the shared host and PCM contracts used by other C99 modules. */
#include <zx.h>
#include "wasm4.h"
#include <string.h>

static zx_value game_name, audio_pump, audio_close, save_close;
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

static void present(zx_value pixels) {
  if (!zxv_truth(request("present", 160, 160, pixels))) {
    zxv_throw(zxv_string("WASM-4 presentation failed"));
  }
}

#include "player.c"

static zx_value timer_error(zx_value state, zx_value error) {
  (void)state;
  zxv_throw(error);
  return zxv_undefined();
}

static zx_value frame(zx_value state, zx_value result) {
  (void)state;
  (void)result;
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
    if (zxv_truth(audio_close)) {
      zxv_call0(audio_close);
    }
    if (zxv_truth(save_close)) {
      zxv_call0(save_close);
    }
    audio_pump = audio_close = save_close = zxv_undefined();
    request("close", 0, 0, zxv_null());
    return zxv_undefined();
  }
  if (zxv_truth(audio_pump)) {
    zxv_call0(audio_pump);
  }
  w4_step((now - previous_frame) / 1000);
  previous_frame = now;
  w4_draw();
  if (zxv_truth(audio_pump)) {
    zxv_call0(audio_pump);
  }
  double delay = 1000.0 / 60 - (zxv_now() - now);
  zxv_awaitable_react(zxv_delay(zxv_number(delay > 1 ? delay : 1)), zxv_callback(frame),
                      zxv_callback(timer_error), zxv_undefined());
  return zxv_undefined();
}

static void w4_play(zx_value id, zx_value update, zx_value start) {
  memset(keys, 0, sizeof keys);
  buttons = mx = my = 0;
  game_name = zxv_concat(zxv_string("wasm4-"), id);
  audio_pump = audio_close = save_close = zxv_undefined();
  if (!zxv_truth(request("open", 640, 640, zxv_string("WASM-4")))) {
    zxv_throw(zxv_string("WASM-4 window could not open"));
  }
  w4_mount(zxv_record("update", update, "key", zxv_callback(key), "mouseX",
                      zxv_callback(mouseX), "mouseY", zxv_callback(mouseY),
                      "mouseButton", zxv_callback(mouseButton), "present",
                      zxv_callback(present)));
  previous_frame = zxv_now();
  running = 1;
  if (zxv_truth(start)) {
    zxv_call0(start);
  }
  frame(zxv_undefined(), zxv_undefined());
}

/* Embedders can end playback through the same cleanup as a window close. */
static void w4_close(void) {
  running = 0;
}

static void zx_module_init(void) {
  zxv_type_source("export declare function w4_play(id: string, update: () => void, "
                  "start: (() => void) | undefined): void;\n"
                  "export declare function w4_close(): void;\n");
  zxv_export("w4_play", zxv_callback(w4_play));
  zxv_export("w4_close", zxv_callback(w4_close));
}
