#include <zx.h>

static void play(zx_value id, zx_value update, zx_value start) {
  zxv_call(zxv_import("./provider.c", "w4_play"), zx_list(id, update, start));
}

static void zx_module_init(void) {
  zxv_load("./console.c");
  zxv_type_source("export declare function play(id: string, update: () => void, "
                  "start?: () => void): void;\n");
  zxv_export("play", zxv_callback(play));
}
