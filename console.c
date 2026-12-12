/* Portable ZX implementation of the WASM-4 cartridge drawing interface.
 * Line and midpoint ellipse conventions follow WASM-4 2.7.1 (see LICENSE). */
#include "wasm4.h"
#include "font.h"
#include <stdlib.h>
#include <string.h>
#include <ziran_value.h>

uint8_t w4_framebuffer[6400], w4_pads[4], w4_mouse_buttons, w4_flags, w4_netplay;
int16_t w4_mouse_x = 32767, w4_mouse_y = 32767;
uint32_t w4_palette[4] = {0xe0f8cf, 0x86c06c, 0x306850, 0x071821};
uint16_t w4_colors = 0x1203;

static int ink(int slot) {
  int entry = (w4_colors >> (slot * 4)) & 15;
  return entry ? (entry - 1) & 3 : -1;
}

static void point(int x, int y, int color) {
  if (color < 0 || (unsigned)x >= 160 || (unsigned)y >= 160) {
    return;
  }
  int offset = 40 * y + (x >> 2);
  int shift = (x & 3) * 2;
  FRAMEBUFFER[offset] = (FRAMEBUFFER[offset] & ~(3 << shift)) | (color << shift);
}

static void span(int x, int end, int y, int color) {
  if (color < 0 || (unsigned)y >= 160) {
    return;
  }
  if (x < 0) {
    x = 0;
  }
  if (end > 160) {
    end = 160;
  }
  while (x < end && (x & 3)) {
    point(x++, y, color);
  }
  int bytes = (end - x) / 4;
  if (bytes > 0) {
    memset(&FRAMEBUFFER[y * 40 + x / 4], color * 85, bytes);
    x += 4 * bytes;
  }
  while (x < end) {
    point(x++, y, color);
  }
}

void hline(int x, int y, unsigned len) {
  span(x, x + (int)len, y, ink(0));
}

void vline(int x, int y, unsigned len) {
  int color = ink(0), end = y + (int)len;
  for (int i = y < 0 ? 0 : y; i < end && i < 160; i++) {
    point(x, i, color);
  }
}

void rect(int x, int y, unsigned width, unsigned height) {
  if (!width || !height) {
    return;
  }
  int right = x + (int)width, bottom = y + (int)height;
  int fill = ink(0), edge = ink(1);
  for (int row = y < 0 ? 0 : y; row < bottom && row < 160; row++) {
    if (edge >= 0 && (row == y || row == bottom - 1)) {
      span(x, right, row, edge);
    } else {
      span(x, right, row, fill);
      point(x, row, edge);
      point(right - 1, row, edge);
    }
  }
}

void line(int x, int y, int end_x, int end_y) {
  int color = ink(0);
  if (color < 0) {
    return;
  }
  if (y > end_y) {
    int tx = x, ty = y;
    x = end_x;
    y = end_y;
    end_x = tx;
    end_y = ty;
  }
  int dx = abs(end_x - x), dy = end_y - y, step = x < end_x ? 1 : -1;
  int error = dx > dy ? dx : -dy;
  for (;;) {
    point(x, y, color);
    if (x == end_x && y == end_y) {
      break;
    }
    int previous = error;
    if (previous > -2 * dx) {
      error -= 2 * dy;
      x += step;
    }
    if (previous < 2 * dy) {
      error += 2 * dx;
      y++;
    }
  }
}

static void arc(int left, int right, int y, int edge, int fill) {
  point(left, y, edge);
  point(right, y, edge);
  span(left + 1, right, y, fill);
}

void oval(int x, int y, unsigned width, unsigned height) {
  if (!width || !height || ((w4_colors >> 4) & 15) == 15) {
    return;
  }
  int fill = ink(0), edge = ((w4_colors >> 4) - 1) & 3;
  int a = width - 1, b = height - 1;
  int left = x, right = x + a, bottom = y + height / 2, top = bottom - (b & 1);
  double aa = (double)a * a, bb = (double)b * b;
  double dx = 4 * (1 - a) * bb, dy = 4 * ((b & 1) + 1) * aa;
  double error = dx + dy + (b & 1) * aa;
  while (left <= right) {
    arc(left, right, top, edge, fill);
    if (bottom != top) {
      arc(left, right, bottom, edge, fill);
    }
    double previous = 2 * error;
    if (previous <= dy) {
      top--;
      bottom++;
      dy += 8 * aa;
      error += dy;
    }
    if (previous >= dx || previous > dy) {
      left++;
      right--;
      dx += 8 * bb;
      error += dx;
    }
  }
  while (bottom - top < (int)height) {
    arc(left - 1, right + 1, top--, edge, -1);
    arc(left - 1, right + 1, bottom++, edge, -1);
  }
}

void blitSub(const uint8_t *sprite, int x, int y, unsigned width, unsigned height,
             unsigned src_x, unsigned src_y, unsigned stride, unsigned flags) {
  int rotate = flags & BLIT_ROTATE, bits = flags & BLIT_2BPP ? 2 : 1;
  int cols = rotate ? height : width, rows = rotate ? width : height;
  for (int v = y < 0 ? -y : 0; v < rows && v + y < 160; v++) {
    for (int u = x < 0 ? -x : 0; u < cols && u + x < 160; u++) {
      unsigned sx = rotate ? width - 1 - v : u;
      unsigned sy = rotate ? u : v;
      if (flags & BLIT_FLIP_X) {
        sx = width - 1 - sx;
      }
      if (flags & BLIT_FLIP_Y) {
        sy = height - 1 - sy;
      }
      unsigned bit = ((src_y + sy) * stride + src_x + sx) * bits;
      int slot = (sprite[bit / 8] >> (8 - bits - (bit & 7))) & ((1 << bits) - 1);
      point(x + u, y + v, ink(slot));
    }
  }
}

void blit(const uint8_t *sprite, int x, int y, unsigned width, unsigned height,
          unsigned flags) {
  blitSub(sprite, x, y, width, height, 0, 0, width, flags);
}

void text(const char *str, int x, int y) {
  int left = x;
  while (*str) {
    unsigned ch = (uint8_t)*str++;
    if (ch == 10) {
      y += 8;
      x = left;
    } else {
      if (ch >= 32) {
        blit(&w4_font[(ch - 32) * 8], x, y, 8, 8, BLIT_1BPP);
      }
      x += 8;
    }
  }
}

void trace(const char *str) {
  zxv_print(zxv_string(str));
}
