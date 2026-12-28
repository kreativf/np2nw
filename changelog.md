# np2nw changelog

np2nw is a fork of [np2pi](https://github.com/irori/np2pi) (Neko Project II for the Raspberry Pi, SDL 1.2). It is tuned for the **Sharp PC-Z1 NetWalker**: Freescale i.MX515, one ARM Cortex-A8 core at 800 MHz with NEON, a 1024×600 panel, running Gentoo Linux (armv7a hard-float). It runs on the Linux console through SDL's KMS/DRM driver (sdl12-compat on SDL2), without X.

Newest entries first. Speeds are emulated frames per second ("fps") in the built-in benchmark mode. A real PC-98 runs at 56.4 fps, so anything above that has headroom. Speeds are medians of several runs, alternating between the builds being compared.

## Three builds

| Binary | Makefile | CPU core | Notes |
|---|---|---|---|
| `np2-286` | `sdl/makefile.rpi` | i286a: hand-written ARM assembly | Fastest, but no 386 instructions or 386 memory managers |
| `np2-386` | `sdl/makefile.rpi386` (file list in `sdl/sources-386.txt`) | i386c: C | Needed by games that use 32-bit code. Built without PIE and with profile-guided optimisation (PGO) |
| `np2-9821` | `sdl/makefile.rpi386 PC9821=1` | the same | Adds PC-9821 graphics (256 colours) |

The builds share the ARM-assembly drawing and sound code (FM/PSG synthesis, screen drawing, `makegrph`).

---

## 2026-12-28: Hard disk images on the command line, new README

- **`np2-386 game.hdi` works now.** The README promised it, but the file was taken for a floppy. Names ending in `.hdi`, `.thd` or `.nhd` become hard disk 1 and 2. A third one is an error.
- **For this session only,** like a CD: if np2 writes `np2.cfg`, the old `HDD1FILE=` and `HDD2FILE=` are kept, unless the menu changed the hard disk.
- **Capital letters:** `GAME.HDI` was refused, also from `np2.cfg` and the menu, because the ending was compared exactly.
- **README:** rewritten. It covers `np2-9821`, cross-building the 286 version, the settings most games need, and what was added since the first release.
- **Profiles:** `np2.c` and `sxsihdd.c` changed. When building with older PGO profiles, delete `np2.gcda` and `sxsihdd.gcda` first, or train again. Neither file matters for speed.
- **Tests (x86):** Touhou 5, Rance 4.1, EVO, Brandish 2 and two floppy games give the same pictures, CS:IP and disk images as before, and the same again when the hard disk comes from the command line. For ARM, only `np2.o` and `sxsihdd.o` change. Not run on the NetWalker yet.

## 2026-12-27: 386: wait loops are skipped

Many games finish a picture early and then wait in a tiny loop for the next vertical sync, for example `mov ax,[count] / cmp ax,[target] / jb` or `in al,60h / test al,20h / jz`. The BIOS does the same. In Touhou 5's demo such loops were half of all instructions.

- **How it works:** if a short backward jump arrives with the same registers and flags as one round before, and the loop only contains harmless instructions, the clocks of all whole rounds but the last are dropped at once (`ctrl_trans.c`). The last round runs normally, so registers, clock and the next event stay exactly the same.
- **Harmless:** register operations, reads of plain RAM, ports 60h/A0h when only the vsync bit is tested, and the delay port 5Fh. Loops that wait for the horizontal sync depend on the exact clock and run normally.
- **Ordinary loops** are left alone until the next event after four failed tries. Without this, some games were up to a third slower.
- **Only the 386 and 9821 builds.** `-DIA32_NO_WAITSKIP` builds without it.

| Eee PC 901, no drawing | before | now |
|---|---|---|
| Touhou 5, 39 MHz | 86 fps | 208 fps |
| Touhou 3, 49 MHz | 100 fps | 123 fps |
| Rance 4.1 | 368 fps | 477 fps |
| EVO | 783 fps | 1943 fps |
| Farland Story 7 | 234 fps | 244 fps |
| Brandish 2 | 264 fps | 247 fps |

| Eee PC 901, screen and sound, frames 1800-4300 | before | now |
|---|---|---|
| Touhou 3, 49 MHz: pictures drawn | 66 % | 97 % |
| Touhou 5, 39 MHz: pictures drawn | 60 % | 77 % |

**Correctness:** 163 games on the 386 build (3000 frames each) and 35 on the 9821 build: the same pictures, disk images and CS:IP every 100 frames as before. HarlemBlade and ViperCTR only match with the sound off: they depend on the sound thread's real time, and the old build differs from itself there, too. The x86 profile was recorded again from the 163 games.

**On the NetWalker** (both profiles trained again; nothing shown on the screen, every frame drawn, dummy sound, 3000 frames from power-on with a few scripted keys, `clk_mult=4`, mean of two runs):

| NetWalker | Build | before | now |
|---|---|---|---|
| Macross: Love Stories | 386 | 136 fps | 278 fps |
| Flix Mix | 9821 | 133 fps | 261 fps |
| Ishin no Arashi | 386 | 199 fps | 288 fps |
| Touhou 2 | 386 | 175 fps | 242 fps |
| Gundam 0083 | 386 | 145 fps | 194 fps |
| Schwarzschild 3 | 386 | 224 fps | 296 fps |
| Peret em Heru | 9821 | 180 fps | 234 fps |
| Touhou 5 | 386 | 132 fps | 167 fps |
| Brandish VT | 9821 | 88 fps | 97 fps |
| Tenshouki | 386 | 188 fps | 198 fps |
| Lodoss War 2 | 386 | 216 fps | 218 fps |

"Before" is the build of 2026-12-05, so the new profile is part of the difference. All 11 games gave the same pictures (every 300 frames), CS:IP (every 100 frames) and disk images in both runs. With `-DIA32_NO_WAITSKIP`, all ARM object files are identical to before.

## 2026-12-24: Mouse in the menu (x86 build)

With the direct X11 display, clicks in np2's own menu could miss. In-game mouse movement was not affected, and neither are ARM builds.

- **Wrong place:** SDL converts mouse positions for its own scaling of the whole surface. `np2-9821` shows 400 of its 480 lines at 1.5×, SDL assumed 480 lines at 1.25×. At 1024×600 a click could be 80 lines or 64 columns off, and one on the left of the menu bar closed the menu. The positions now come from the X server and are converted with the picture's real size and place (`x11disp_mouse`).
- **Jumping pointer:** each redraw of the menu hid and showed the pointer, and SDL moved it to the middle of the screen and back. While the picture behind the menu was changing, movements were lost. The direct X11 display does not need the hiding, so it is skipped there.
- **Tests:** `tests/x11scale.c` checks the conversion for every emulated pixel at 15 window sizes. On the Eee PC, seven pointer positions and clicks each arrived at the right pixel in `np2-9821` (400 and 480 lines) and `np2-386`.

## 2026-12-23: Direct X11 display (x86 build)

On the Eee PC, `SDL_Flip` took about 30 ms per picture: sdl12-compat and SDL2 convert, scale and copy the whole frame. A PC-98 frame lasts 17.7 ms, so frames were skipped however fast the emulation was.

- **`sdl/x11disp.c`** implements the `kmsdisp.h` interface for X11. It scales only the changed lines, straight from the RGB565 surface into shared memory, and puts them into a child window of SDL's. SDL keeps the window and all input.
- **Scaling:** 1.5× has its own SSE2 code. Other window sizes use bilinear scaling in plain C.
- **Settings:** `NP2_X11=0` goes back to `SDL_Flip`, and `NP2_KMS_SCALE=smooth|sharp|none` works as with KMS. If X11 can't do it (no MIT-SHM, not 24-bit colour), it goes back to `SDL_Flip` by itself.
- **ARM builds are unaffected:** the changes in `scrnmng.c` are inside `#if defined(NP2_X11DISP)`, and all compared ARM object files are identical to before.
- **Needs a window manager** for full screen. Without one, the window stays at 640×400 or 640×480, as it does with SDL alone.

| Eee PC 901, 1024×600 | `SDL_Flip` | Direct X11 |
|---|---|---|
| Time per picture | about 30 ms | 2–4 ms |
| Touhou 4, frames drawn of 3000 | 2696 | 2998 |
| Touhou 5, frames drawn of 3000 | 2635 | 3000 |

**Tests**
- `tests/x11scale.c`: 15 window sizes with 400 and 480 lines. Redrawing only the changed lines gives the same picture as redrawing everything, and the scaling stays within 4/255 of a floating point version.
- On the Eee PC's screen, the picture matched the emulator's own surface at 1024×600 (400 lines, and 480 lines in 256 colours) and 800×600 (480 lines).

## 2026-12-23: 32-bit x86 build

`sdl/build-x86.sh` builds all three variants for 32-bit x86. Tested on an ASUS Eee PC 901 (Intel Atom N270 at 1.6 GHz, GMA 950, 1024×600) running Gentoo Linux with X11.

- **Source files:** the lists in `sources-386.txt` and `sources-pc9821.txt`, with the C versions of the ARM assembly (`parts`, `opngeng`, `psggeng`, `sdraw`, `makegrph`) and the C 286 core.
- **Correctness:** 138 games were started and driven by scripted keys for about 1.5 minutes each. The build with PGO and `-flto` drew the same pictures as an unoptimised one in all of them.
- **286 or 386:** equally fast on average, because both cores are C here.

Emulation speed on the Atom (fps, nothing shown on the screen). PGO was trained on the 138 games:

| Game | Without PGO | PGO and `-flto` |
|---|---|---|
| Rance 4.1 | 108 | 133 |
| Touhou 5 | 213 | 242 |
| Touhou 4 | 254 | 316 |
| Brandish 2 | 342 | 389 |
| Grand Prix Circus | 356 | 396 |
| Farland Story 7 | 503 | 600 |
| EVO | 714 | 908 |

**Settings some games need** (`np2.cfg`)

| Game | Needs |
|---|---|
| Rance 4.1 and 4.2, Vanishing Point, Lightning Warrior Raidy | The 386 build: they load a 386 memory manager and hang or run out of memory on the 286 |
| Variable Geo | The 386 build and `DIPswtch=3e f3 7b` (graphics clock at 2.5 MHz) |
| Dragon Slayer: The Legend of Heroes | `DIPswtch=3e f3 7b`; otherwise it stops with "GDC is in 5 MHz mode" |
| Touhou 4 and 5 | `clk_mult=12` (about 30 MHz). At 10 MHz they only update about half of the frames |

## 2026-12-05: 386: profile trained on more games, protected-mode memory fast path

Tenshouki (Nobunaga no Yabou, Japanese original) runs DOS under EMM386, so the 386 core is in virtual-8086 mode with paging on. Its game phases already ran at full speed, with only 5-10 % to spare.

- **PGO training:** the profile came from Progenitor alone, which runs in real mode, so the compiler treated the protected-mode and vm86 code as cold. Training now covers:
  - Progenitor;
  - Farland Story 1, Dinosaur, Lord Monarch, First Queen IV (HDI), Sotsugyou (HDI);
  - EVE and Mahjong Sangokushi (boot only);
  - the Tenshouki benchmark (22000 frames).

  A profile from Progenitor and Tenshouki only made Tenshouki even faster (+26 %), but cost the ordinary games 2-4 %. The 9821 build keeps its own training (Progenitor and Psychic Detective's dialogue), rebuilt for the new code.
- **Memory fast path for protected and vm86 mode** (`cpu_memfast.h`, used by the out-of-line `cpu_vmemoryread*`/`write*`): if the segment was checked before, is expand-up and the access is inside its limit, the access goes straight to the page shortcut (paging) or to RAM (no paging). Everything else takes the old path, with its checks and exceptions. Inline in every instruction it was 9 % slower (code size), so it is out of line; `-DIA32_VMEM_PM_INLINE` builds it inline. `tests/vmem.sh` compares random segment accesses (limits, vm86, paging, CPL, INVLPG) with the fast path out of line, inline and off: the same results and faults.

**Speed, 386 build** (fps, medians of 3 rounds, alternating; Farland Story 2 and Elm Knight were not in the training)

| Game | before (8a96fee) | Progenitor + Tenshouki profile | this version |
|---|---|---|---|
| Tenshouki, panel, sound | 67.4 | 85.1 | 82.6 |
| Tenshouki, no sound or real-time limit | 81 | – | 104 |
| Farland Story 1 | 215 | 222 | 230 |
| Dinosaur | 213 | 208 | 220 |
| Lord Monarch | 256 | 245 | 254 |
| Farland Story 2 (HDI) | 82 | 101 | 106 |
| Elm Knight (HDI) | 94 | 111 | 106 |

All rows except the two Tenshouki ones are CPU only, without drawing.

**9821 build:** Psychic Detective's dialogue x4 without sound 81-85 → 83-86 fps; with sound on the panel both builds run at full speed (56.4 fps; 67 % CPU, was 68 %). Farland Story 1 211 → 213-230, Dinosaur 188-199 → 204, Farland Story 2 88 → 85-88.

**Pictures:** the same as the version before in all ordinary games, in Tenshouki up to the battle, and in Psychic Detective. The last three Tenshouki battle pictures differ, but the old build also differs from itself there between runs.

## 2026-12-04: Fixes from a code review

- **86 PCM:** writes to the FIFO (A46Ch) and the buffer reset (A468h) now take the sound lock. The sound thread moves the same counters, so an update could be lost (clicks, stale samples). All builds.
- **86 PCM (PC9821 build):** when the buffer is already below the threshold, the interrupt is no longer moved one sample later on every `sound_sync()`; an earlier pending interrupt stays. Frequent syncs could otherwise keep pushing it back.
- **Sound:** our 22050/11025 Hz → 44100 Hz converter is not used when the device buffer would not fit SDL's 16-bit sample count (a latency above about 1.5 s typed into `np2.cfg`).
- **386, INVLPG:** drops only the data shortcut of that TLB slot and the code shortcut if it is the same page, not all 65. Windows 3.1/95 use INVLPG often; DOS games rarely. `tests/paging.sh` (random page tables with INVLPG, every shortcut use checked) passes.
- **Build:** `PC9821=1` keeps its defines when `COPT=` is given on the make command line; before, that produced a plain 386 build named `np2-9821`.

Checked on the NetWalker: Psychic Detective's dialogue scene at x4 with sound gives the same pictures and speed as before (56.4 fps); all three builds start and play sound.

## 2026-12-03: 386: shortcuts for paged memory (experiment, not released)

Games that use a 32-bit DOS extender, and games under VEM486, run with paging on. There the 386 core looked up every address one by one: in Psychic Detective's dialogue, memory access took about 60 % of the time. Two shortcuts now remember where a page is in host memory:
- one for the current code page (07ef273),
- one for each entry of the data TLB (e7ec858).

**Rules:** plain RAM only, never VRAM, ROM or EMS. A shortcut is dropped when its TLB entry is replaced or flushed, on CR0 and CR3 writes, INVLPG, A20 changes and a new memory size; the privilege level is part of the key. `-DIA32_NO_PAGING_SHORTCUT` builds without them.

**Checked on the PC:** registers, flags, clock and CR2 at every instruction, and all memory every 100 frames, are the same with and without the shortcuts in Psychic Detective, EVE, YU-NO and Taikou Risshiden II (the last three under VEM486) and Farland Story 1. `tests/paging.sh` does the same with random page tables, faults and mode changes.

**Psychic Detective, dialogue scene with sound on the panel** (medians of 3 runs, full speed is 56.4 fps; the pictures of every run were checked):

| Clock | before (d445180) | review fixes | with the shortcuts |
|---|---|---|---|
| x4 | 44.2 fps, 30 % of frames drawn, 95 % CPU | 47.7 fps, 35 %, 92 % | 56.4 fps, 94 %, 74 % |
| x3 | 54.1 fps, 48 %, 90 % | 56.3 fps, 78 %, 84 % | 56.4 fps, 97 %, 63 % |
| x2 | 56.3 fps, 88 %, 72 % | – | 56.4 fps, 99 %, 53 % |

Without sound at x4: 52.2 fps before, 56.4 fps with the shortcuts.

**Ordinary games** (no drawing, medians of 3 to 6 clean runs, fps; all screenshots the same in all builds)

| Game, build | before | review fixes | with the shortcuts |
|---|---|---|---|
| Farland Story 1, 386 | 217 | 234 | 236 |
| Dinosaur, 386 | 212 | 229 | 230 |
| Lord Monarch, 386 | 243 | 257 | 258 |
| Farland Story 1, 9821 | 200 | 229 | 231 |
| Dinosaur, 9821 | 200 | 220 | 215 |
| Lord Monarch, 9821 | 234 | 256 | 259 |
| Farland Story 1 / Dinosaur / Lord Monarch, 286 | 402 / 345 / 383 | 432 / 371 / 414 | – |

The gain of the review fixes in ordinary games is the sound conversion. The one loss, Dinosaur in the 9821 build (-2.6 % against the review build, +7 % against before), is not explained; paging is off there.

---

## 2026-12-03: Review: bugs fixed, sound conversion (not released)

A review of all changes since the direct KMS display, and of older parts that touch memory. Every fix has a test in `tests/` (built for the PC with sanitizers: `tests/hosttest.py`, `-t` for the thread sanitizer).

**Serious**
- **Sound thread and emulation shared data without a lock.** This could damage the event list, lose interrupts, read past the FM envelope table, or use freed memory when a CD was ejected (or a state saved) while it played music. Now locked; the sound thread no longer touches events or interrupts.
- **386: a program could reach outside the emulated memory** with a 32-bit access to the last 3 bytes of the 4 GB address space, or with a block access that wraps around. Without extended memory, running code above 1 MB could crash the emulator.
- **86 PCM (PC9821 build): music could stop for good.** The emulated buffer only emptied when the mixer had work. Psychic Detective's ending hung. Now it empties in emulated time on every access, and an interrupt for a late refill comes after one sample period. Found by the translations work. A second fault of the same kind: while the emulation is slower than real time, an interrupt could get lost for good and the game hung at its start (seen at 14 to 22 frames per second with sound on).

**Medium**
- Damaged save states could write past the event list and the IDE buffers.
- A failed sound device was taken for a working one with a 1-sample buffer.
- Write-protected CD images, fonts and floppies could not be opened.

**Small**
- `np2.cfg`: a file name with quotes wrote up to 500 bytes of unrelated text after it.
- IDE reset now stops CD music.
- Sound: overlapping copy when the latency is set very low.
- Block writes to the text screen are drawn.
- PC9821 build: the 86 PCM buffer no longer empties while stopped; a palette number above 15 in 16-colour mode no longer overwrites the 256-colour palette.

**Sound conversion.** sdl12-compat opens the sound device at 44.1 kHz at least, and converts our 22.05 kHz with SDL2's floating-point filter. We now convert with whole numbers (linear). `NP2_SND_NATIVE=1` gives the old way. CD music keeps its pitch.

---

## 2026-12-03: PC-9821 256-colour build (first released as tag `nw-9821-1`)

`make -f makefile.rpi386 PC9821=1` builds `np2-9821`. Without the option, all object files of the 286 and 386 builds are byte-identical to before.

- **Enabled:** NP2's own `SUPPORT_PC9821` and `SUPPORT_CRT31KHZ` code (256 colours of 16.7 million, 640x400 with two pages, 640x480).
- **Display:** 640x480 is shown 1:1, centred; 640x400 at 1.5x as before.
- **Fixed for this build:** 86 PCM interrupts that arrived late or were lost, the 86 PCM interrupt flag that could stay set, screenshots in 256 colours, INT 18h AH=31h.
- **Not there:** plane mode (the BIOS flags say so), PC-9821 sound (WSS), INT 1Fh/PCI details. Save states from other builds don't load.
- **Tested:** an own boot floppy (palette, banked and flat access, page flip, 640x400 and 640x480, pixel by pixel), and Psychic Detective Series Vol. 1: opening, pictures, music, sound effects, menus, saving and loading (no voiced scene was reached). It needs the 86 board (`SNDboard=4`) and at least 3 MB (`ExMemory=3` or more). Without a hard disk (`HDD1FILE` empty) it boots from its floppy.
- **Speed:** ordinary games +0.4 to +0.8 % against the installed build (3 games, 6 pairs each, fair profile). The game's opening: 76 fps without drawing; on the panel 55 fps, 70 % of frames drawn, 80 % CPU.

**Credits:** Neko Project II (Yui) for the PC-9821 code. The idea for the 86 PCM change comes from NP2kai `sound/pcm86c.c` and `cbus/pcm86io.c` (AZO234, np21/w by SimK; BSD 3-clause by its LICENSES file); no NP2kai code was copied.

---

## 2026-12-02: CD images, CD audio, small fixes

**Data CDs (both builds).** Our own CD drive code was present but never built. It is now linked, completed and can be used:
- **Insert a disc:** `--cd FILE`, a `.iso` or `.cue` name on the command line, `CDROMIMG=` in `np2.cfg`, or menu → CD-ROM → Open/Eject. If no CD was set at start, a disc opened in the menu works after a reset.
- **Formats:** `.iso`, raw 2352-byte `.bin` files (`--cd`), and `.cue`. The CUE reader is new: several FILE lines, WAVE files (44.1 kHz, 16 bit, stereo), PREGAP/POSTGAP, INDEX 00/01, MODE1/2048, MODE1/2352, MODE2 and audio tracks.
- **Commands:** READ(12), READ CD, SEEK, PLAY AUDIO, STOP and others were added. An unknown command now returns an error; before, it ended the emulator.
- **No CD, no change:** without a CD image the IDE ports, the sound callback and the BIOS flags are not set up. The stand-in IDE BIOS is never copied into memory, so nothing can clash at D0000h.
- **DOS** needs `NECCDD.SYS` and `MSCDEX.EXE`, which are not part of np2nw.

**CD audio** plays at the right speed at 11025, 22050 and 44100 Hz. It costs nothing while no CD is set. Audio does not run when sound is off (`SampleHz=0`).

**Tested on the NetWalker, both builds:** reading DOS files with `NECCD.SYS` and `NECCDD.SYS`, changing discs, and the CD version of Brandish 3 up to walking in the first level. Playing CD audio costs about 1 % of the CPU.

**Speed without a CD** (3 games per build, 3 clean rounds each, profile retrained for both): between -0.5 % and +0.5 % against the version before.

**Other fixes**
- Floppy port 94h/CCh also reports the drive priority (DIP switch 1-4), as in NP2 0.86.
- 386 build: DAS, AAA and AAS now match a real x86 CPU for all 1024 inputs (24, 24 and 12 results were wrong).
- GDC: a draw command without a figure draws a single dot.

**Looked at and left out**
- NP2 0.86's change to floppy SENSE: nothing shows that it is a fix.
- NP2 0.86's noise start value (PSG): it belongs to a noise generator we do not use.
- NP2kai's `.ccd`/`.mds`/`.nrg` readers: their author and licence are not clear.
- NP2kai's EGC changes, and SHLD/SHRD with counts above 15: no game shows a fault, or the real CPU leaves it undefined.

**Credits:** NP2 0.86 (Yui, via xnp2 by NONAKA Kimihiro) for the floppy port; NP2kai (AZO234, commit 5939e0c) and np21/w (SimK) for the CD BIOS flags, the DAS/AAA/AAS bugs and the single dot; all BSD 3-clause.

---

## 2026-12-02: Benchmark: more games

Measurement only; no emulator changes. Eight more English-patched games, measured with the installed builds (`np2-286` tag `nw-286-1`, `np2-386-opt` tag `nw-386-opt-3`, both with direct KMS display) in the same way as the multi-game benchmark below.

Modes:
- **cpu:** no drawing, as fast as possible. Speeds are emulated fps from the end of boot to the end of the segment.
- **rt:** real time on the panel (direct KMS, dummy audio). CPU load is the share of one core over the whole run; "drawn" is the share of frames that were drawn.

Medians of 3 runs, alternating between the builds; runs with ≥ 2 % CPU used by other processes were discarded and repeated. "HIMEM copy" is the hard disk image with VEM486 replaced by HIMEM.SYS (`np2 --himem-copy`).

**Inventory**

| Game | Boots from | VEM486 in CONFIG.SYS | 286 | 386 |
|---|---|---|---|---|
| Dinosaur | Program floppy (+ Scenario 1) | – | runs | runs |
| Nostalgia 1907 | System floppy (+ Disk 1) | – | **text box stays empty** | runs |
| Lord Monarch | game floppy (+ user disk) | – | runs | runs |
| First Queen IV | Opening floppy (intro); hard disk image (game) | HDI: yes | runs | runs |
| Sotsugyou ~Graduation~ | hard disk image (floppy set also boots on 286) | yes | runs | runs |
| Farland Story 1 | hard disk image (floppy set also boots) | no (HIMEM.SYS) | runs | runs |
| Farland Story 2 (Arc Ou no Ensei) | hard disk image | yes | runs | runs |
| Farland Story 3 (Tenshi no Namida), 4 (Hakugin no Tsubasa) | hard disk image | yes | low-memory warning; HIMEM copy runs | runs |
| Farland Story 5 (Daichi no Kizuna), 6 (Kamigami no Isan) | hard disk image | yes | runs | runs |
| Elm Knight | FD-version hard disk image, key disk in drive 2 | yes | runs | runs |

- **Nostalgia 1907 needs the 386 build.** On `np2-286` the game reaches its first scene, but no text is ever printed. On the 386 core the same moment is the first point where the game runs 386-only instructions (two-byte 0F opcodes, about 250 in the segment). The 386 core with the 286 build's settings shows the text, so the settings are not the cause.
- **Farland Story 3 and 4 on the 286 build:** VEM486 can't load on a 286, so DOS has no upper memory, and the games warn that main memory is low. The HIMEM-only copy fixes this (HIMEM.SYS works on a 286 and loads DOS high).
- **First Queen IV:** choosing "No MIDI" (FM sound) did not hang on either build; the game plays its first scene.
- **No game uses EMS** (no INT 67h calls) and none enters protected mode itself. With VEM486 loaded, 73–99.7 % of the instructions run in virtual-8086 mode and the rest in VEM486's 32-bit monitor; with the HIMEM copy, 100 % run in real mode, with no 386-only instructions. Only Nostalgia 1907 uses 386 instructions in its own code.

**Speeds**

| Segment | 286 cpu | 386 cpu | 386 cpu, HIMEM copy | rt CPU load 286 / 386 / HIMEM copy | rt frames drawn 286 / 386 / HIMEM copy |
|---|---|---|---|---|---|
| Dinosaur: boot, logo, opening | 353 | 212 | – | 41 % / 48 % | 97 % / 96 % |
| Nostalgia 1907: boot, intro, first scene | (576, no text) | 225 | – | (35 %) / 45 % | (98 %) / 97 % |
| Lord Monarch: title, game screen | 380 | 241 | – | 68 % / 72 % | 93 % / 91 % |
| First Queen IV: opening floppy | 385 | 188 | – | 39 % / 48 % | 97 % / 96 % |
| First Queen IV: hard disk, New game, first scene | 353 | 62 | 198 | 53 % / 88 % / 61 % | 97 % / 39 % / 94 % |
| Sotsugyou: logos, menu, New game | 296 | 50 | 131 | 39 % / 88 % / 58 % | 98 % / 40 % / 95 % |
| Farland Story 1: opening | 401 | 215 | – | 49 % / 57 % | 96 % / 93 % |
| Farland Story 2: opening | 446 | 54 | 218 | 44 % / 88 % / 54 % | 97 % / 33 % / 95 % |
| Farland Story 3: title, opening | 400 ¹ | 57 | 195 | 48 % ¹ / 88 % / 58 % | 96 % ¹ / 36 % / 93 % |
| Farland Story 4: title, opening | 330 ¹ | 52 | 174 | 50 % ¹ / 91 % / 60 % | 95 % ¹ / 32 % / 90 % |
| Farland Story 5: title menu | 351 ¹ | 58 | 220 | 38 % ¹ / 89 % / 44 % | 98 % ¹ / 51 % / 97 % |
| Farland Story 6: title menu | 350 ¹ | 58 | 220 | 38 % ¹ / 89 % / 44 % | 97 % ¹ / 50 % / 97 % |
| Elm Knight: menu, New Game, intro | 326 | 57 | 189 | 45 % / 91 % / 54 % | 97 % / 32 % / 95 % |

¹ HIMEM copy on the 286 build.

- **The games that load VEM486 run 3–4× slower on the 386 build than their HIMEM copies**, as Yu-no and EVE did. In real time the 386 build then uses about 90 % CPU, draws only a third to a half of the frames, and most of them don't reach full speed (44–55 instead of 56 emulated fps).
- With a HIMEM copy, all of them have enough headroom on the 386 build too (131–220 fps, 44–61 % CPU in real time).
- On games both cores run, the 386 core is 1.6–2.1× slower (Sotsugyou 2.3×), in line with the earlier games.
- Lord Monarch uses the most CPU in real time of all games so far (68–72 % on both cores, 91–93 % of frames drawn). Most of it is drawing: its title and game screens change every frame.

**Recommendations**

| Game | Core | Notes |
|---|---|---|
| Dinosaur, Lord Monarch, Farland Story 1, First Queen IV opening floppy | 286 | The 386 build also runs them at full speed |
| Nostalgia 1907 | **386** | The 286 build shows no text |
| Farland Story 2, 5, 6, Sotsugyou, First Queen IV hard disk, Elm Knight | 286 | On the 386 build, use a HIMEM copy |
| Farland Story 3, 4 | 286 with a HIMEM copy | The image as shipped warns about low memory on the 286 build and is slow on the 386 build |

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
