#ifndef ZIRAN_WASM4_H
#define ZIRAN_WASM4_H

#include <stdint.h>

#define SCREEN_SIZE 160
#define FONT_SIZE 8
#define BUTTON_1 1
#define BUTTON_2 2
#define BUTTON_LEFT 16
#define BUTTON_RIGHT 32
#define BUTTON_UP 64
#define BUTTON_DOWN 128
#define MOUSE_LEFT 1
#define MOUSE_RIGHT 2
#define MOUSE_MIDDLE 4
#define SYSTEM_PRESERVE_FRAMEBUFFER 1
#define SYSTEM_HIDE_GAMEPAD_OVERLAY 2
#define BLIT_1BPP 0
#define BLIT_2BPP 1
#define BLIT_FLIP_X 2
#define BLIT_FLIP_Y 4
#define BLIT_ROTATE 8
#define TONE_PULSE1 0
#define TONE_PULSE2 1
#define TONE_TRIANGLE 2
#define TONE_NOISE 3
#define TONE_MODE1 0
#define TONE_MODE2 4
#define TONE_MODE3 8
#define TONE_MODE4 12
#define TONE_PAN_LEFT 16
#define TONE_PAN_RIGHT 32
#define TONE_NOTE_MODE 64

/* ZX pointers refer to typed objects instead of fixed WebAssembly addresses.
 * Both views share the same storage. Each little-endian word holds 16 pixels. */
typedef union {
  uint8_t bytes[6400];
  uint32_t words[1600];
} W4Framebuffer;

extern W4Framebuffer w4_screen;
extern uint8_t w4_pads[4], w4_mouse_buttons, w4_flags, w4_netplay;
extern int16_t w4_mouse_x, w4_mouse_y;
extern uint32_t w4_palette[4];
extern uint16_t w4_colors;
#define w4_framebuffer (w4_screen.bytes)
#define FRAMEBUFFER w4_framebuffer
#define PALETTE w4_palette
#define DRAW_COLORS (&w4_colors)
#define GAMEPAD1 (&w4_pads[0])
#define GAMEPAD2 (&w4_pads[1])
#define GAMEPAD3 (&w4_pads[2])
#define GAMEPAD4 (&w4_pads[3])
#define MOUSE_X (&w4_mouse_x)
#define MOUSE_Y (&w4_mouse_y)
#define MOUSE_BUTTONS (&w4_mouse_buttons)
#define SYSTEM_FLAGS (&w4_flags)
#define NETPLAY (&w4_netplay)

void hline(int x, int y, unsigned len);
void vline(int x, int y, unsigned len);
void line(int x, int y, int end_x, int end_y);
void rect(int x, int y, unsigned width, unsigned height);
void oval(int x, int y, unsigned width, unsigned height);
void blitSub(const uint8_t *sprite, int x, int y, unsigned width, unsigned height,
             unsigned src_x, unsigned src_y, unsigned stride, unsigned flags);
void blit(const uint8_t *sprite, int x, int y, unsigned width, unsigned height,
          unsigned flags);
void text(const char *str, int x, int y);
void tone(uint32_t frequency, uint32_t duration, uint32_t volume, uint32_t flags);
void trace(const char *str);
unsigned diskw(const void *src, unsigned size);
unsigned diskr(void *dest, unsigned size);
#endif
