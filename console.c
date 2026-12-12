/* Portable ZX implementation of the WASM-4 cartridge drawing interface.
 * Line and midpoint ellipse conventions follow WASM-4 2.7.1 (see LICENSE). */
#include "wasm4.h"
#include "font.h"
#include <stdlib.h>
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
  if (x >= end) {
    return;
  }
  /* Four pixels share a byte. Only the two boundary bytes can need a
   * read-modify-write, including the case where they are the same byte. */
  int first = 40 * y + (x >> 2), last = 40 * y + ((end - 1) >> 2);
  int fill = color * 85;
  int left = 255 << ((x & 3) * 2);
  int right = 255 >> (((-end) & 3) * 2);
  if (first == last) {
    int mask = left & right;
    FRAMEBUFFER[first] = (FRAMEBUFFER[first] & ~mask) | (fill & mask);
    return;
  }
  FRAMEBUFFER[first] = (FRAMEBUFFER[first] & ~left) | (fill & left);
  for (int i = first + 1; i < last; i++) {
    FRAMEBUFFER[i] = fill;
  }
  FRAMEBUFFER[last] = (FRAMEBUFFER[last] & ~right) | (fill & right);
}

void hline(int x, int y, unsigned len) {
  span(x, x + (int)len, y, ink(0));
}

void vline(int x, int y, unsigned len) {
  int color = ink(0), end = y + (int)len;
  if (color < 0 || (unsigned)x >= 160 || y >= 160 || end <= 0) {
    return;
  }
  int shift = (x & 3) * 2, mask = ~(3 << shift), bits = color << shift;
  int offset = 40 * (y < 0 ? 0 : y) + (x >> 2);
  int limit = 40 * (end > 160 ? 160 : end);
  for (; offset < limit; offset += 40) {
    FRAMEBUFFER[offset] = (FRAMEBUFFER[offset] & mask) | bits;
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

/* Both endpoints are visible, so every intermediate pixel is visible too.
 * Step a single pixel index along the longer axis. The strict comparison
 * preserves the original choice of pixel when the error is exactly zero. */
static void inside_line(int pixel, int major, int minor, int advance, int cross,
                        int color) {
  int error = major;
  int rise = 2 * minor, run = 2 * major;
  for (int left = major; left >= 0; left--) {
    int offset = pixel >> 2, shift = (pixel & 3) * 2;
    FRAMEBUFFER[offset] = (FRAMEBUFFER[offset] & ~(3 << shift)) | (color << shift);
    pixel += advance;
    error -= rise;
    if (error < 0) {
      pixel += cross;
      error += run;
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
  if ((unsigned)x < 160 && (unsigned)end_x < 160 && y >= 0 && end_y < 160) {
    int pixel = 160 * y + x;
    if (dx > dy) {
      inside_line(pixel, dx, dy, step, 160, color);
    } else {
      inside_line(pixel, dy, dx, 160, step, color);
    }
    return;
  }
  int error = dx > dy ? dx : -dy;
  int twice_x = 2 * dx, twice_y = 2 * dy;
  for (;;) {
    point(x, y, color);
    if (x == end_x && y == end_y) {
      break;
    }
    int previous = error;
    if (previous > -twice_x) {
      error -= twice_y;
      x += step;
    }
    if (previous < twice_y) {
      error += twice_x;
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
  if (x >= 160 || y >= 160 || cols <= 0 || rows <= 0 || x <= -cols || y <= -rows) {
    return;
  }
  int left = x < 0 ? -x : 0, top = y < 0 ? -y : 0;
  if (cols - 160 > -x) {
    cols = 160 - x;
  }
  if (rows - 160 > -y) {
    rows = 160 - y;
  }
  /* Rotation exchanges the source axes. Walk the clipped region using
   * signed steps in the unsigned bit address space, including both flips. */
  unsigned sx = rotate ? width - 1 - top : left;
  unsigned sy = rotate ? left : top;
  unsigned dx = 1, dy = stride;
  if (flags & BLIT_FLIP_X) {
    sx = width - 1 - sx;
    dx = -dx;
  }
  if (flags & BLIT_FLIP_Y) {
    sy = height - 1 - sy;
    dy = -dy;
  }
  unsigned row = ((src_y + sy) * stride + src_x + sx) * bits;
  unsigned across = (rotate ? dy : dx) * bits;
  unsigned down = (rotate ? -dx : dy) * bits;
  int colors = w4_colors, mask = (1 << bits) - 1;
  for (int v = top; v < rows; v++) {
    unsigned bit = row;
    for (int u = left; u < cols; u++) {
      int slot = (sprite[bit >> 3] >> (8 - bits - (bit & 7))) & mask;
      int entry = (colors >> (slot * 4)) & 15;
      if (entry) {
        point(x + u, y + v, (entry - 1) & 3);
      }
      bit += across;
    }
    row += down;
  }
}

void blit(const uint8_t *sprite, int x, int y, unsigned width, unsigned height,
          unsigned flags) {
  blitSub(sprite, x, y, width, height, 0, 0, width, flags);
}

void text(const char *str, int x, int y) {
  int left = x, paper = ink(0), pen = ink(1);
  while (*str) {
    unsigned ch = (uint8_t)*str++;
    if (ch == 10) {
      y += 8;
      x = left;
    } else {
      if (ch >= 32) {
        /* The font stores one complete row per byte, high bit first. */
        int start = (ch - 32) * FONT_SIZE;
        for (int row = 0; row < FONT_SIZE; row++) {
          int bits = w4_font[start + row];
          for (int col = 0; col < FONT_SIZE; col++) {
            point(x + col, y + row, (bits & (128 >> col)) ? pen : paper);
          }
        }
      }
      x += 8;
    }
  }
}

void trace(const char *str) {
  zxv_print(zxv_string(str));
}
