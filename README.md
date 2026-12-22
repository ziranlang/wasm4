# WASM-4 cartridges for ZX

Write the game in C using the [WASM-4 API](https://wasm4.org/docs/reference/functions/).
Ziran compiles the cartridge source and the drawing code into one `.zx` image.
The C99 player uses the shared host window/input and audio PCM provider contracts. Cartridge images include neither Lua nor LÖVE module bodies. Saves use the persistent files workspace API.

From the [Ziran checkout](https://git.waozi.xyz/ziran/ziran) with submodules initialized and the shared host/audio dependencies installed, try [Star Drift](https://git.waozi.xyz/ziran/ziran/src/branch/master/examples/wasm4).

```sh
./ziran build examples/wasm4/main.ts --target zx -o build/star-drift.zx
./ziran run build/star-drift.zx
```

## Bring your own C game

In a directory under `examples/`, place your game in `cart.c`. Use `#include "wasm4.h"` and make the local `wasm4.h` include `../../modules/wasm4/wasm4.h`. Define `void update(void)` and optionally `void start(void)`. Connect those callbacks in `main.ts`.

```ts
import { play } from "../../modules/wasm4";
import { start, update } from "./cart.c";

export function main() {
  play("my-game", update, start);
}
```

Omit `start` from both lines when the game only exports `update`. Give each game a stable filename-safe ID for saves. Use the same build command with your own entry and output paths.

## Cartridge interface

- The 160 × 160 screen has four palette entries and a packed 6,400-byte framebuffer. `DRAW_COLORS`, `PALETTE`, `FRAMEBUFFER` and the preserve flag support direct access. The player clears before `update` unless the game sets `SYSTEM_PRESERVE_FRAMEBUFFER` and schedules up to 60 updates per second.
- Draw with `line`, `hline`, `vline`, `rect`, `oval`, `text`, `blit` and `blitSub`. Sprites support one or two bits per pixel, transparency, flips and quarter turns. Text uses the WASM-4 2.7.1 system font. See [LICENSE](LICENSE) for the original artwork and drawing conventions.
- Player one uses arrows and X/Z. Player two uses WASD and Left Shift/Tab. The mouse reports cartridge coordinates and three buttons.
- `tone` synthesizes two pulse channels, triangle and noise at 12 kHz. It supports note mode, pitch slides, envelopes and stereo pan. Samples are generated when the game plays a tone. Long notes can delay the next frame and the waveforms differ from the original player.
- `diskw` replaces up to 1,024 bytes in the game save directory. `diskr` returns the number of bytes read. `trace` writes to the console.

This is a C source target. It cannot load an existing `.wasm` binary. Register macros address ZX objects, so use the header instead of fixed memory addresses. Netplay, controllers three and four, the touch overlay and variadic `tracef` are unsupported.

## Drawing and direct access

`FRAMEBUFFER` is a 6,400-byte array. The low two bits of each byte hold its leftmost pixel. Drawing uses the same storage as 1,600 aligned, little-endian ZX words. A word holds 16 pixels and a row spans ten words. Cartridge writes are visible to the next drawing call. A sprite can read from the screen itself, so `blitSub` preserves the order of pixel reads and writes even when they overlap.

The shared C cartridge implementation follows the [native](https://github.com/aduros/wasm4/blob/v2.7.1/runtimes/native/src/framebuffer.c) and [web](https://github.com/aduros/wasm4/blob/v2.7.1/runtimes/web/src/framebuffer.ts) drawing conventions of WASM-4 2.7.1. Clipping, palette masks and the system font belong here because they depend on the cartridge format. They run in the same ZX image on every host.
