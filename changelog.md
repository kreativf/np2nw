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
