# Changelog

## [Unreleased]

- Run cartridges through shared window, input, audio PCM and persistent file providers without Lua or LÖVE image bodies.

- Draw into aligned 16-pixel words and mask whole font rows while preserving direct byte access, clipping, transparency and overlapping sprite reads.

- Declare BSD-3-Clause for the Ziran implementation and retain the upstream ISC notice.

- Draw lines with visible endpoints directly into the packed framebuffer without repeating clipping checks for each pixel.

- Fill clipped spans by byte, step through transformed sprites without recalculating each coordinate, and read each font row once.

- Build WASM-4 style C cartridges for ZX with a four-color framebuffer, sprite and text drawing, two keyboard players, mouse input, four sound channels and 1 KiB saves.
