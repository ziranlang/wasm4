/* Portable ZX implementation of the WASM-4 cartridge drawing interface.
 * Line and midpoint ellipse conventions follow WASM-4 2.7.1 (see LICENSE). */
#include "wasm4.h"
#include "font.h"
#include <stdlib.h>
#include <ziran_value.h>

W4Framebuffer w4_screen;
uint8_t w4_pads[4], w4_mouse_buttons, w4_flags, w4_netplay;
int16_t w4_mouse_x = 32767, w4_mouse_y = 32767;
uint32_t w4_palette[4] = {0xe0f8cf, 0x86c06c, 0x306850, 0x071821};
uint16_t w4_colors = 0x1203;

static int ink(int slot) {
  int entry = (w4_colors >> (slot * 4)) & 15;
  return entry ? (entry - 1) & 3 : -1;
}

/* Sixteen pixels fit in one aligned ZX slot. Callers clip before writing. */
static void put_pixel(int pixel, int color) {
  int offset = pixel >> 4, shift = (pixel & 15) * 2;
  w4_screen.words[offset] =
      (w4_screen.words[offset] & ~(3u << shift)) | ((uint32_t)color << shift);
}

static void point(int x, int y, int color) {
  if (color < 0 || (unsigned)x >= 160 || (unsigned)y >= 160) {
    return;
  }
  put_pixel(160 * y + x, color);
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
  /* Only the two boundary words can contain pixels outside the span. */
  int first = 10 * y + (x >> 4), last = 10 * y + ((end - 1) >> 4);
  uint32_t fill = color * 0x55555555u;
  uint32_t left = 0xffffffffu << ((x & 15) * 2);
  uint32_t right = 0xffffffffu >> (((-end) & 15) * 2);
  if (first == last) {
    uint32_t mask = left & right;
    w4_screen.words[first] = (w4_screen.words[first] & ~mask) | (fill & mask);
    return;
  }
  w4_screen.words[first] = (w4_screen.words[first] & ~left) | (fill & left);
  for (int i = first + 1; i < last; i++) {
    w4_screen.words[i] = fill;
  }
  w4_screen.words[last] = (w4_screen.words[last] & ~right) | (fill & right);
}

void hline(int x, int y, unsigned len) {
  span(x, x + (int)len, y, ink(0));
}

void vline(int x, int y, unsigned len) {
  int color = ink(0), end = y + (int)len;
  if (color < 0 || (unsigned)x >= 160 || y >= 160 || end <= 0) {
    return;
  }
  int shift = (x & 15) * 2;
  uint32_t mask = ~(3u << shift), bits = (uint32_t)color << shift;
  int offset = 10 * (y < 0 ? 0 : y) + (x >> 4);
  int limit = 10 * (end > 160 ? 160 : end);
  /* The same column mask applies to every complete group of four rows. */
  for (; offset + 30 < limit; offset += 40) {
    w4_screen.words[offset] = (w4_screen.words[offset] & mask) | bits;
    w4_screen.words[offset + 10] = (w4_screen.words[offset + 10] & mask) | bits;
    w4_screen.words[offset + 20] = (w4_screen.words[offset + 20] & mask) | bits;
    w4_screen.words[offset + 30] = (w4_screen.words[offset + 30] & mask) | bits;
  }
  for (; offset < limit; offset += 10) {
    w4_screen.words[offset] = (w4_screen.words[offset] & mask) | bits;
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
  uint32_t fill = color * 0x55555555u;
  int error = major;
  int rise = 2 * minor, run = 2 * major;
  for (int left = major; left >= 0; left--) {
    int offset = pixel >> 4;
    uint32_t mask = 3u << ((pixel & 15) * 2);
    w4_screen.words[offset] = (w4_screen.words[offset] & ~mask) | (fill & mask);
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
    int start = (y + v) * 160 + x;
    for (int u = left; u < cols; u++) {
      int slot = (sprite[bit >> 3] >> (8 - bits - (bit & 7))) & mask;
      int entry = (colors >> (slot * 4)) & 15;
      if (entry) {
        /* Keep each write visible if the sprite itself points into FRAMEBUFFER. */
        put_pixel(start + u, (entry - 1) & 3);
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

/* Expand four high-bit-first font pixels to low-pair-first coverage masks. */
static const uint32_t coverage[16] = {0x00, 0xc0, 0x30, 0xf0, 0x0c, 0xcc, 0x3c, 0xfc,
                                      0x03, 0xc3, 0x33, 0xf3, 0x0f, 0xcf, 0x3f, 0xff};

void text(const char *str, int x, int y) {
  int left = x, paper = ink(0), pen = ink(1);
  uint32_t paper_mask = paper < 0 ? 0 : 0xffffu, pen_mask = pen < 0 ? 0 : 0xffffu;
  uint32_t paper_bits = paper < 0 ? 0 : paper * 0x5555u;
  uint32_t pen_bits = pen < 0 ? 0 : pen * 0x5555u;
  while (*str) {
    unsigned ch = (uint8_t)*str++;
    if (ch == 10) {
      y += 8;
      x = left;
    } else {
      if (ch >= 32 && x > -8 && x < 160 && y > -8 && y < 160) {
        int start = (ch - 32) * FONT_SIZE;
        int word = x < 0 ? -1 : x >> 4, shift = (x & 15) * 2;
        for (int row = y < 0 ? -y : 0; row < FONT_SIZE && y + row < 160; row++) {
          int bits = w4_font[start + row];
          uint32_t drawn = coverage[bits >> 4] | (coverage[bits & 15] << 8);
          uint32_t mask = (pen_mask & drawn) | (paper_mask & ~drawn);
          uint32_t fill = (pen_bits & drawn) | (paper_bits & ~drawn);
          int i = (y + row) * 10 + word;
          if (word >= 0) {
            w4_screen.words[i] =
                (w4_screen.words[i] & ~(mask << shift)) | (fill << shift);
          }
          /* A clipped left edge lives entirely in the second word. */
          if (shift > 16 && word < 9) {
            int tail = 32 - shift;
            w4_screen.words[i + 1] =
                (w4_screen.words[i + 1] & ~(mask >> tail)) | (fill >> tail);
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
