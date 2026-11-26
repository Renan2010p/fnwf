# Porting FNWF Classic

The game is a freestanding C99 core plus a thin platform layer. To port it:

1. Compile `engine/*.c`, `game/*.c` and `game/states/*.c` with your toolchain
   (`-std=c99 -ffreestanding -fno-strict-aliasing`). If the target has no libc,
   provide `memcpy`, `memset`, `memmove` and `memcmp` (compilers may emit calls
   to them); `make check-freestanding` lists anything else the core needs (nothing).
2. Write `platform/<name>/main.c` that:
   - fills a `vg_host` (storage read/write, log, quit; video options optional),
   - allocates `vg_app_memory_hint(w, h)` bytes and calls `vg_app_init()`,
   - each frame translates native input into `vg_event`s (`vg_app_event`),
     calls `vg_app_frame(dt)` and shows the returned surface,
   - pulls stereo int16 audio with `vg_app_audio()`.
3. Pick a canvas size that fits the hardware. The game draws in a virtual
   1280×720 space and scales to any canvas (400×240 works). Lower canvas
   and *Quality: Low* for weaker CPUs.

Notes:
- Pixels are `0xAARRGGBB` in a native `uint32_t` (SDL `ARGB8888`). Convert in
  the platform layer if the display wants another format.
- Saves are little-endian with a CRC32, so they work on big-endian consoles.
- Only `float` is used in hot paths (good for single-precision FPUs).
- The game never uses threads; audio is pushed from the main loop.

`platform/sdl2/main_sdl2.c` is the reference implementation and already covers
every console with an SDL2 port (Switch, Vita, Wii U, PS4/PS5 homebrew, ...).
`platform/headless/main_headless.c` is the smallest possible host.
