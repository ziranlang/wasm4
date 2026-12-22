#include <zx.h>

static zx_value open_library(zx_value name) {
  return zxv_call2(zxv_native("files.workspace"), name, zxv_boolean(1));
}

static zx_value open_save(zx_value files, zx_value unused) {
  (void)unused;
  return zxv_method2(files, "open", zxv_string("save"), zxv_number(2048));
}

static zx_value read_save(zx_value reader, zx_value unused) {
  (void)unused;
  zx_value bytes = zxv_method2(reader, "read", zxv_number(0), zxv_number(2048));
  unsigned count = (unsigned)zxv_length(bytes);
  char text[2048];
  for (unsigned i = 0; i < count; i++) {
    text[i] = (char)zxv_as_number(zxv_get(bytes, zxv_number(i)));
  }
  return zxv_string_from_utf8(text, count);
}

static zx_value load(zx_value files, zx_value unused) {
  (void)unused;
  zx_value opened = zxv_protect(zxv_bind(open_save, files));
  if (!zxv_truth(zx_get(opened, 0))) {
    return zxv_undefined();
  }
  zx_value reader = zx_get(opened, 1);
  zx_value result = zxv_protect(zxv_bind(read_save, reader));
  zxv_method0(reader, "close");
  if (!zxv_truth(zx_get(result, 0))) {
    zxv_throw(zx_get(result, 1));
  }
  return zx_get(result, 1);
}

static zx_value create_save(zx_value files, zx_value unused) {
  (void)unused;
  return zxv_method2(files, "create", zxv_string("save"), zxv_number(2048));
}

static zx_value write_save(zx_value context, zx_value unused) {
  (void)unused;
  zx_value writer = zx_get(context, 0), text = zx_get(context, 1);
  zx_value bytes = zxv_array();
  unsigned count = (unsigned)zxv_length(text);
  for (unsigned i = 0; i < count; i++) {
    zxv_set(bytes, zxv_number(i), zxv_number(zxv_char_code(text, i)));
  }
  zxv_method1(writer, "write", bytes);
  zxv_method0(writer, "finish");
  return zxv_boolean(1);
}

static zx_value save(zx_value files, zx_value args) {
  zx_value opened = zxv_protect(zxv_bind(create_save, files));
  if (!zxv_truth(zx_get(opened, 0))) {
    return zxv_boolean(0);
  }
  zx_value writer = zx_get(opened, 1);
  zx_value result = zxv_protect(zxv_bind(write_save, zx_list(writer, zx_get(args, 0))));
  if (!zxv_truth(zx_get(result, 0))) {
    zxv_method0(writer, "abort");
    return zxv_boolean(0);
  }
  return zxv_boolean(1);
}

static zx_value files;

static void close_files(void) {
  zxv_method0(files, "close");
  files = zxv_undefined();
}

static zx_value w4_storage(void) {
  if (!zxv_truth(files)) {
    files = zxv_call2(zxv_import("../files/workspace-client.c", "zx_files_workspace"),
                      zxv_callback(open_library), game_name);
    save_close = zxv_callback(close_files);
  }
  return files;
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
  zx_value result = save(w4_storage(), zx_list(zxv_string(hex)));
  return zxv_equal(result, zxv_boolean(1)) ? size : 0;
}

unsigned diskr(void *dest, unsigned size) {
  zx_value data = load(w4_storage(), zxv_undefined());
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
