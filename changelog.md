# np2nw changelog

np2nw is a fork of [np2pi](https://github.com/irori/np2pi) (Neko Project II for the Raspberry Pi, SDL 1.2). It is tuned for the **Sharp PC-Z1 NetWalker**: Freescale i.MX515, one ARM Cortex-A8 core at 800 MHz with NEON, a 1024×600 panel, running Gentoo Linux (armv7a hard-float). It runs on the Linux console through SDL's KMS/DRM driver (sdl12-compat on SDL2), without X.

Newest entries first. Speeds are emulated frames per second ("fps") in the built-in benchmark mode. A real PC-98 runs at 56.4 fps, so anything above that has headroom. Speeds are medians of several runs, alternating between the builds being compared.

## Two builds

| Binary | Makefile | CPU core | Notes |
|---|---|---|---|
| `np2-286` | `sdl/makefile.rpi` | i286a: hand-written ARM assembly | Fastest, but no 386 instructions or 386 memory managers |
| `np2-386` | `sdl/makefile.rpi386` (file list in `sdl/sources-386.txt`) | i386c: C | Needed by games that use 32-bit code. Built without PIE and with profile-guided optimisation (PGO) |

The two builds share the ARM-assembly drawing and sound code (FM/PSG synthesis, screen drawing, `makegrph`).

---

## 2026-12-02: Direct KMS display (tags `nw-386-opt-3`, `nw-286-1`)

Both builds now draw to the panel themselves instead of going through `SDL_Flip`. This affects the display only; emulation is unchanged.

**Where the 17 ms went** (profile of `SDL_Flip` on the panel, Alshark opening)
- sdl12-compat keeps the 640×400 RGB565 screen in an SDL2 streaming texture in ARGB8888 format. Every flip, SDL2's table-lookup blitter converts the whole surface (about 8 ms), and glibc `memcpy` copies it into GPU memory (about 8 ms).
- The GPU (Adreno 200 via Mesa freedreno, on its own `/dev/dri/card1`) then scales the frame to 960×600. Its own CPU cost is small (about 0.5 ms), but each flip also waits about 12 ms for the GPU and vsync.
- So it was mostly CPU work, not waiting: about 18.5 ms of CPU per presented frame, plus kernel work for the GPU.
- The panel framebuffer is RGB565, 1024×600. The panel refreshes at **51.2 Hz**, not 60 Hz, so it can't show every frame of the PC-98's 56.4 Hz anyway.

**New: `sdl/kmsdisp.c`**
- On the console (no X or Wayland, `SDL_VIDEODRIVER` unset or `kmsdrm`), np2 opens `/dev/dri/card0`, creates three RGB565 dumb buffers and takes over the CRTC with them.
- A NEON scaler writes the 640×400 screen straight into the write-combined buffers at 960×600, centred. That is the same size and aspect as before, at about 3.5 ms for a full frame (the limit is memory bandwidth).
- **Only changed lines are redrawn.** `scrndraw` now reports the lines it redrew, and each buffer remembers which lines changed since it was last drawn. If nothing changed, nothing is presented.
- **Page flips never block the emulator.** A small thread handles flip completion. A frame that arrives while a flip is still pending is drawn into the third buffer and flipped next.
- **Input stays with SDL.** SDL now runs its `evdev` video driver: keyboard and mouse work as before, and SDL doesn't touch the display. SDL's mouse speed hints keep the old pointer speed (one panel pixel of movement is 1/1.5 emulated pixel).
- The NP2 menu and the software pointer work as before; checked on the panel with injected key and mouse events, the pointer moves at the same speed.
- The console framebuffer comes back on exit, including after a crash (the kernel restores it).
- **Options:**
  - `NP2_KMS=0`: the old SDL path.
  - `NP2_KMS_SCALE`:
    - `smooth` (default): a, (a+b)/2, b, close to the old linear GPU filtering;
    - `sharp`: nearest neighbour;
    - `none`: 1:1, centred.
- The benchmark prints `NP2_BENCH kms: N page flips`.

**Results on the panel** (bench v4: `ab4.sh` modes `rtk` and `drawk` present on the panel; medians of 3 alternating runs; dummy audio; other-process CPU < 2 %)

| Segment | CPU per presented frame | rt CPU load | rt frames drawn |
|---|---|---|---|
| Alshark opening, 286 | 18.5 → 4.6 ms | 46.6 → 41.9 % | 91.4 → 97.3 % |
| Taikou Risshiden opening, 286 | 18.5 → 4.5 ms | 47.3 → 42.5 % | 90.6 → 96.9 % |
| Progenitor boot → intro → menu, 386 | 18.3 → 2.5 ms | 56.1 → 50.2 % | 89.4 → 95.9 % |
| Taikou Risshiden II opening, 386 | 18.7 → 2.5 ms | 52.5 → 48.4 % | 90.8 → 96.2 % |

- In rt mode the emulated speed was already about 55.9 fps (it is paced by the audio). The gain shows as fewer skipped frames and less CPU.
- **Rt frames drawn are now within about 1 point of the NOFLIP runs**, so presentation no longer limits animated scenes.
- **Draw mode with every frame shown on the panel:**
  - Alshark, 286: 155 → 238 fps.
  - Progenitor, 386: 101 → 154 fps.
- **Emulation is unchanged:** the same CS:IP at every checkpoint and identical screenshots, old binary vs new.
- **Headless benchmarks** (dummy video driver) use the old code path:
  - 286: unchanged.
  - 386: −0.5 % in draw mode. `scrnmng.c` and `scrndraw.c` lost their PGO profile; the CPU core objects are unchanged.

**Building**
- Both makefiles now link `-ldrm -lpthread` and compile `kmsdisp.c` with `-mfpu=neon` (libdrm headers from `$(SYSROOT)/usr/include/libdrm`).
- **286:**
  ```sh
  make -f makefile.rpi CC="armv7a-unknown-linux-gnueabihf-gcc --sysroot=$SYSROOT -marm -march=armv7-a -mfpu=vfpv3-d16 -mfloat-abi=hard" AS=armv7a-unknown-linux-gnueabihf-as SDL_CONFIG=./sdl-config-cross SYSROOT=$SYSROOT
  ```
- **386:** the PGO build from the kept profile, with the `.gcda` files of `scrnmng.c` and `scrndraw.c` deleted.

## 2026-12-02: Multi-game benchmark, 286 vs 386 core

Measurement only; no emulator changes except one benchmark output line (`NP2_BENCH_REALTIME` now also reports how many frames were drawn).

**Speeds**

Modes:
- **cpu:** no drawing.
- **draw:** every frame drawn but not shown.
- **rt:** real-time pacing with automatic frame skip.

| Segment | 286 cpu | 386 cpu | 286 draw | 386 draw | rt CPU load 286 / 386 | rt frames drawn 286 / 386 |
|---|---|---|---|---|---|---|
| Yu-no (English) opening, disk as shipped | 521 | 59 | 412 | 58 | 36 % / 87 % | 97 % / 51 % |
| Yu-no, copy with HIMEM.SYS only | – | 285 | – | 250 | – / 43 % | – / 97 % |
| EVE burst error (English) first scene, as shipped | 374 | 56 | 353 | 56 | 37 % / 90 % | 97 % / 44 % |
| EVE, copy with HIMEM.SYS only | – | 214 | – | 207 | – / 44 % | – / 96 % |
| Alshark (English) opening | 382 | 232 | 282 | 190 | 39 % / 46 % | 98 % / 96 % |
| Taikou Risshiden (English) opening | 399 | 227 | 270 | 178 | 40 % / 47 % | 97 % / 96 % |
| Progenitor boot → intro → menu | – | 195 | – | 171 | – / 49 % | – / 95 % |
| Progenitor ship scene | – | 174 | – | 161 | – / 54 % | – / 95 % |
| Taikou Risshiden II (English) opening and title | – | 178 | – | 164 | – / 47 % | – / 96 % |

- Progenitor and Taikou Risshiden II run only on the 386 build. The other games run on both.
- On games both cores can run, the C 386 core is **1.65–1.85× slower** than the 286 assembly core.

**Why Yu-no and EVE are slow on the 386 build**
- Both games' CONFIG.SYS loads `VEM486.EXE /U`, a 386 memory manager. On the 386 core the whole game then runs in virtual-8086 mode with paging on, so the core's real-mode fast paths don't apply.
- In Yu-no, about 166 interrupts per frame (keyboard and mouse polling) are also routed through VEM486's 32-bit monitor.
- Profile of EVE: about 59 % of the time is spent in the paged memory and segment path (`paging()` alone 26 %).
- The 286 core can't run VEM486, so there the games boot plain DOS.
- Neither game uses EMS, and neither runs a single 386 instruction in its own code.
- **Workaround:** run them on `np2-286`, or on the 386 build with a disk image whose CONFIG.SYS loads HIMEM.SYS instead of VEM486.

**How often games run 386-only code**

Measured with an instruction-counting build (local branch `exp/icount`, not in this repository). It counts 66h/67h/64h/65h prefixes and 386-only 0F opcodes in the game's own code.

| Game | 386-only instructions |
|---|---|
| Yu-no, EVE, Alshark, Taikou Risshiden | none |
| Taikou Risshiden II | 0.11 % |
| Progenitor | 1.7–2.4 %, in almost every frame |

- No game enters protected mode itself; only VEM486 does.
- A hybrid core (286 assembly until the first 386 instruction) would only help Taikou Risshiden II, which already has plenty of headroom, so it isn't planned.

**Real-time findings**
- **Presenting a frame costs about 17 ms of CPU** on the panel (SDL kmsdrm via sdl12-compat, 640×400 scaled to 1024×600). That is a whole frame's time budget, so scenes that change every frame can't reach full speed on either core.
- **Sound at 22050 Hz costs about 10 % CPU**, and audio-paced timing skips about 3 % of frames. With `SampleHz=0`: exactly 56.42 fps and no skips. These figures are from the dummy audio driver and still need checking on real ALSA.

**Next targets, ranked**
1. Faster frame presentation (direct KMS blit, dirty rectangles, or an SDL2 renderer).
2. A faster virtual-8086/paging memory path in i386c (a per-page host-pointer cache): estimated 1.5–2× for games running under VEM486 or EMM386.
3. Sound mixing cost.
4. Protected-mode interrupt/IRET path: 5–10 %, VEM486 only.

## 2026-12-02: 386 build: ARM assembly reuse and small core fast paths (tag `nw-386-opt-2`)

| Commit | Change | Effect (PGO builds unless noted) |
|---|---|---|
| 9f66d95 | `sdl/arm/makegrph.s` from the 286 build is now also used by the 386 build (`--defsym NP2_IA32=1` makes it read i386c's `mem[]`) | Drawing cost 1.5–1.7 % → ~0 % of samples |
| 68f8f93 | 16-bit sign/zero/parity flags come from the 256-byte `szpcflag` table plus a compare, the way i286a does it, instead of the 64 KB `szpflag_w` table (twice the Cortex-A8 L1 cache). Identical for all 65536 values | +1.7 % without PGO, +0.5 % with PGO |
| c59b032 | BIOS/ITF ROM reads (0xE8000–0xFFFFF) go straight to memory in `memp_read8/16` | +2.4 % boot/intro |
| 0b04c87 | `-mtune=cortex-a8` | +1.5 % ship scene |
| 5e6a8e2 | Benchmark: `NP2_BENCH_NOFLIP=1` draws frames without presenting them | Measurement only |

- **Total vs `nw-386-opt-1`:** Progenitor ship scene 169.5 → 172.6 fps (+1.8 %); boot → intro → menu 177.8 → 183.8 fps (+3 %).
- **Correctness:** checked against the previous build. 58 screenshots, the saved hard-disk image and CS:IP at every checkpoint were identical.

**Profile** (Progenitor ship scene, CPU only)
- The decode/dispatch loop (`exec_allstep`) takes about 30 %. Its one shared indirect jump is mostly mispredicted by the Cortex-A8.
- `MOV_GwEw` takes about 7 %, and the address-calculation functions (`ea_*`) about 9 % together.

**Tried and rejected** (local experiment branches, not pushed)

| Branch / experiment | Idea | Result |
|---|---|---|
| `exp/ea16-direct` | One shared 16-bit address-calculation function | −3 %: the per-call-site jumps predict better |
| `exp/tail-chain` | Tail-threaded dispatch: each handler jumps straight to the next one (`musttail`) | −21 %: correct, but the handlers grow more than the loop saves |
| (no branch) | ROM check inlined into the instruction-fetch fast path | −4 % |

**Why the 286 core can't be reused piece by piece:** i286a keeps the x86 state in ARM registers at fixed offsets from one base register, so its routines only work inside that core.

## 2026-12-01: NetWalker baseline (tag `nw-386-opt-1`, a22e354)

**386 build optimisation:** 77 → 188 fps headless.
- New `sdl/makefile.rpi386` and `sdl/raspberrypi386/compiler.h` for the i386c core (`CPUCORE_IA32`).
- Built without PIE (`-fno-pie -no-pie`): +48 %. With PIE, every access to the emulator's global state goes through the GOT.
- Real-mode memory and instruction-fetch fast paths in i386c (`cpu_mem.h`, `cpu.c`, `ia32.mcr`).
- Inlined decoder loop; `sigsetjmp` without saving the signal mask.
- Profile-guided optimisation, trained on the NetWalker.

**Frontend (`sdl/`)**
- **Floppy images on the command line:** `np2 [FLOPPY1 [FLOPPY2 ...]]` loads up to four drives after reset.
- **Software mouse pointer** while the NP2 menu is open. The i.MX5 KMS display has no cursor plane, so SDL shows no pointer.
- **Menu shortcuts:** F11 or the middle mouse button opens the menu; Ctrl+F11 quits.
- **Benchmark mode,** controlled by `NP2_BENCH_*` environment variables. Normal runs are unaffected. It runs a fixed number of frames as fast as possible or in real time, with:
  - scripted key presses (including `{esc}`, `{ret}`, numpad and F-key names);
  - scripted mouse input;
  - disk swaps;
  - state-save loading;
  - screenshots;
  - CS:IP checkpoints;
  - a built-in sampling profiler.

## Building

Cross build for armv7a hard-float, with `SYSROOT` pointing at the target root filesystem:

```sh
cd sdl
make -f makefile.rpi386 SYSROOT=/path/to/target/rootfs               # plain build
make -f makefile.rpi386 SYSROOT=... OBJ=../obj/pgo PGO=gen           # instrumented build
#   run it on the device with GCOV_PREFIX=<dir>, copy the .gcda files into ../obj/pgo
make -f makefile.rpi386 SYSROOT=... OBJ=../obj/pgo PGO=use           # optimised build
```

**PGO pitfalls**
- **The profile is tied to the object directory path.** GCC derives the profile IDs of static functions from it, so a renamed `OBJ` directory silently loses part of the profile.
- **After editing a source file, retrain the profile,** or at least delete that file's `.gcda` and `.o`. GCC treats a coverage mismatch as an error.
- **Without PGO, any edit in the core shifts code layout** and changes speed by 1–3 %. Compare optimisations with PGO builds.
