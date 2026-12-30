# WASM-4 cartridges for ZX

Write the game in C using the [WASM-4 API](https://wasm4.org/docs/reference/functions/).
Ziran compiles the cartridge source and the drawing code into one `.zx` image.
The C99 player links audio only when a cartridge calls `tone` and storage only when it calls `diskr` or `diskw`. It uses the shared mixer directly, so the cartridge needs no JSON codec. The ZX image contains the drawing and input code, with no embedded WebAssembly cartridge, Lua or LÖVE.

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

A C99 entry can use the same exported player directly, with no TypeScript wrapper:

```c
#include <zx.h>
void start(void);
void update(void);

void main(void) {
  zxv_load("./cart.c");
  zxv_call(zxv_import("../../modules/wasm4", "play"),
           zx_list("my-game", zxv_callback(update), zxv_callback(start)));
}
```

Omit `start` from both lines when the game only exports `update`. Give each game a stable filename-safe ID for saves. Use the same build command with your own entry and output paths.

## Cartridge interface

- The 160 × 160 screen has four palette entries and a packed 6,400-byte framebuffer. `DRAW_COLORS`, `PALETTE`, `FRAMEBUFFER` and the preserve flag support direct access. The player clears before `update` unless the game sets `SYSTEM_PRESERVE_FRAMEBUFFER` and schedules up to 60 updates per second.
- Draw with `line`, `hline`, `vline`, `rect`, `oval`, `text`, `blit` and `blitSub`. Sprites support one or two bits per pixel, transparency, flips and quarter turns. Text uses the WASM-4 2.7.1 system font. See [LICENSE](LICENSE) for the original artwork and drawing conventions.
- Player one uses arrows and X/Z. Player two uses WASD and Left Shift/Tab. The mouse reports cartridge coordinates and three buttons.
- `tone` synthesizes two pulse channels, triangle and noise at 12 kHz. It supports note mode, pitch slides, envelopes and stereo pan. A bounded C99 mixer generates samples as the device requests them, holding each 12 kHz sample for four 48 kHz frames. Notes on the same channel replace its state. Waveforms differ from the original player.
- `diskw` replaces up to 1,024 bytes in the game save directory. `diskr` returns the number of bytes read. `trace` writes to the console.

This is a C source target. It cannot load an existing `.wasm` binary. Register macros address ZX objects, so use the header instead of fixed memory addresses. Netplay, controllers three and four, the touch overlay and variadic `tracef` are unsupported.

## Existing Linux saves

The former LÖVE player stored `wasm4-ID.sav` in its LÖVE save directory. That directory is normally `$XDG_DATA_HOME/love/IDENTITY` (or `$HOME/.local/share/love/IDENTITY`); `IDENTITY` defaults to the source directory's final component unless configured by the app. The new player uses `$XDG_DATA_HOME/ziran/libraries/wasm4-ID/save` (or `$HOME/.local/share/ziran/libraries/wasm4-ID/save`). The game ID must stay the same. It is part of the files namespace, which permits lowercase letters, digits and hyphens, at most 64 characters including `wasm4-`.

Close both players before migrating. Back up the old file, then copy it unchanged to the new location. The file is already hex-encoded: do not decode it or convert its text encoding. This example refuses an existing destination; if a new game has already created one, back up that file and move it aside first. Set `old` to the actual old save path and `id` to the ID passed to `play`:

```sh
old="$HOME/.local/share/love/IDENTITY/wasm4-my-game.sav"
id=my-game
data="${XDG_DATA_HOME:-$HOME/.local/share}"
python3 - "$old" "$data/ziran/libraries/wasm4-$id/save" <<'PY'
import os
from pathlib import Path
import sys

source, target = map(Path, sys.argv[1:])
with source.open('rb') as reader:
    saved = reader.read(2049)
if len(saved) > 2048 or len(saved) % 2 or any(
    byte not in b'0123456789abcdefABCDEF' for byte in saved
):
    raise SystemExit('Not a WASM-4 hex save of at most 1,024 bytes')
os.umask(0o077)
target.parent.mkdir(parents=True, exist_ok=True)
with target.open('xb') as writer:
    writer.write(saved)
print('Copied', len(saved) // 2, 'save bytes; original retained:', source)
PY
```

This is an explicit offline copy. The player only accesses its files workspace and does not search old LÖVE directories. Native Linux and Chromium tests cover a full-size save containing every byte value. In Chromium the test replaces the workspace save in IndexedDB while the cartridge is closed, then verifies that the cartridge reads it and that the replacement persists after closing.

## Drawing and direct access

`FRAMEBUFFER` is a 6,400-byte array. The low two bits of each byte hold its leftmost pixel. Drawing uses the same storage as 1,600 aligned, little-endian ZX words. A word holds 16 pixels and a row spans ten words. Cartridge writes are visible to the next drawing call. A sprite can read from the screen itself, so `blitSub` preserves the order of pixel reads and writes even when they overlap.

The shared C cartridge implementation follows the [native](https://github.com/aduros/wasm4/blob/v2.7.1/runtimes/native/src/framebuffer.c) and [web](https://github.com/aduros/wasm4/blob/v2.7.1/runtimes/web/src/framebuffer.ts) drawing conventions of WASM-4 2.7.1. Clipping, palette masks and the system font belong here because they depend on the cartridge format. They run in the same ZX image on every host.
