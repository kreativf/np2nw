# np2nw: Neko Project II for small old computers

np2nw is a PC-9801 / PC-98 emulator. It's made for the **Sharp PC-Z1 NetWalker**, a 2009 pocket computer (Freescale i.MX515, one ARM Cortex-A8 at 800 MHz, 512 MB of RAM, 1024×600), and it also runs on 32-bit x86 netbooks such as the **ASUS Eee PC 901** (Intel Atom N270).

It's a fork of [np2pi](https://github.com/irori/np2pi) by irori, which ported Neko Project II (NP2) by Yui to the Raspberry Pi with SDL 1.2.

What this fork adds:
- **A fast 386 core.** The first version was already about 2.4× as fast as np2pi's on the NetWalker, thanks to building without PIE, real-mode fast paths, profile-guided optimisation and the ARM-assembly drawing code. Shortcuts for protected mode and paging came later.
- **Skipped wait loops.** Many games wait for the next picture in a tiny loop. The 386 and PC-9821 builds jump over the waiting, which makes some games twice as fast, with the same pictures.
- **Direct display.** The picture goes straight to the screen, without SDL's slow scaling: through KMS on the NetWalker's console (no X needed) and through X11 on x86.
- **CD images,** with CD audio.
- **PC-9821 graphics** (256 colours), as a build of its own.
- **Hard disk, CD and floppy images on the command line.**
- **A mouse pointer in the NP2 menu,** drawn in software, because the NetWalker's display has no hardware cursor.
- **A benchmark mode** for reproducible speed and correctness tests.

[changelog.md](changelog.md) has the full history, the measurements, and which games need which build.

## Three builds

| Binary | Emulates | Use it for |
|---|---|---|
| `np2-286` | PC-9801 with a 286 | Games that run on a 286. On ARM the core is hand-written assembly and by far the fastest, so try it first |
| `np2-386` | PC-9801 with a 386 | Games that need a 386: 32-bit code, protected mode or a 386 memory manager |
| `np2-9821` | The same, plus PC-9821 graphics (256 colours, 640×480) | PC-9821 games. Slightly slower than `np2-386`; no PC-9821 sound (WSS) and no plane mode |

- **On x86,** the 286 and 386 builds are about equally fast, because both cores are written in C there.
- **386 memory managers:** games whose CONFIG.SYS loads VEM486 or EMM386 run much slower on the 386 build. If the game doesn't really need it, use the 286 build or load HIMEM.SYS instead. See the changelog for details.
- **Save states** of one build don't load in another.

## Running

```sh
np2-386 [HDD1 [HDD2]] [CD] [FLOPPY1 [FLOPPY2 ...]]
```

For example `np2-386 game.hdi` or `np2-286 disk1.d88 disk2.d88`.

| Image | On the command line | Otherwise |
|---|---|---|
| Hard disk (up to 2) | `.hdi`, `.thd`, `.nhd` | `HDD1FILE=`, `HDD2FILE=` in `np2.cfg`, or the menu |
| CD | `.iso`, `.cue`, or `--cd FILE` for others such as `.bin` | `CDROMIMG=` in `np2.cfg`, or the menu |
| Floppy (up to 4) | any other name: `.d88`, `.fdi`, `.hdm`, `.xdf` ... | the menu |

- **The command line counts for this session only.** It doesn't change the images set in `np2.cfg`.
- **np2.cfg** is read from and written to the current directory.
- **A hard disk set in `np2.cfg` stays connected** when you give only floppies. If the PC-98 starts from it instead of the floppy, empty `HDD1FILE=`.
- **CDs under DOS** need the CD drivers `NECCDD.SYS` and `MSCDEX.EXE`, which are not included.

**Keys**

| Key | Action |
|---|---|
| F11 or middle mouse button | NP2 menu: disks, reset, settings, keyboard/joystick mode |
| Ctrl+F11 | Quit |

The NetWalker has no numeric keypad. For games that move with the numpad, use menu → Device → **JoyKey-1**. The arrow keys then act as a joystick, with Z/Return and X/Space as buttons.

**Useful settings in `np2.cfg`**

| Setting | Meaning |
|---|---|
| `clk_mult=20` | Processor speed in steps of about 2.5 MHz: 4 is 10 MHz, 20 is 49 MHz. On an Eee PC, Touhou 2 to 5 run best at 20 with `np2-386` |
| `ExMemory=3` | Extended memory in MB. PC-9821 games often want 3 or more |
| `SNDboard=4` | Sound board; 4 is the PC-9801-86, which some games need for speech and samples |
| `DIPswtch=3e f3 7b` | Graphics clock at 2.5 MHz, for games that stop with "GDC is in 5 MHz mode" |
| `SampleHz=0` | No sound |

**Display**
- `NP2_KMS_SCALE=smooth|sharp|none` picks the scaling, for KMS and X11.
- `NP2_X11=0` (x86) and `NP2_KMS=0` (console) go back to drawing through SDL.

**Font**
- If a `FONT.ROM` dump of a real PC-98 font is in the current directory, it is used.
- Otherwise NP2 builds its font from a TrueType font linked as `default.ttf`. A 16-pixel font such as IPA Gothic works well.

## Building

All commands run in `sdl/`; the programs end up in `bin/`.

### NetWalker (ARM)

You need an armv7a hard-float cross toolchain (`armv7a-unknown-linux-gnueabihf-`) and a target root filesystem with SDL 1.2 (or sdl12-compat), SDL_ttf, freetype and libdrm.

```sh
cd sdl
R=/path/to/target/rootfs
make -f makefile.rpi386 SYSROOT=$R              # -> ../bin/np2-386
make -f makefile.rpi386 SYSROOT=$R PC9821=1     # -> ../bin/np2-9821

# The 286 makefile comes from np2pi and uses the computer's own compiler unless told otherwise
X=armv7a-unknown-linux-gnueabihf
make -f makefile.rpi SYSROOT=$R CC="$X-gcc --sysroot=$R" AS=$X-as \
     SDL_CONFIG=true SDL_CFLAGS="-I$R/usr/include/SDL -D_GNU_SOURCE=1 -D_REENTRANT" \
     NP2BIN=../bin/np2-286                      # -> ../bin/np2-286
```

`make -f makefile.rpi` without the extra settings builds `bin/np2` on an ARM computer itself.

The 386 makefile also supports profile-guided optimisation (`PGO=gen` / `PGO=use`), which makes a big difference. See the comments at its top and the "Building" section of the changelog.

### 32-bit x86

You need a 32-bit gcc, SDL 1.2 (or sdl12-compat), SDL_ttf, libX11 and libXext.

```sh
cd sdl
CFLAGS="-O2 -march=bonnell -pipe" ./build-x86.sh     # -> ../bin/np2-286, np2-386, np2-9821
```

- `-march=bonnell` is for the Intel Atom N270; use your own processor's name. The fast display code needs SSE2 (`-march=` or `-msse2`).
- Profile-guided optimisation works here too; see the comments at the top of the script.
- `X11=0` builds without the direct X11 display.

### Tests

`tests/hosttest.py` builds the emulator for a 64-bit Linux PC with gcc's memory checks and runs the tests in `tests/`.

## Documentation

- [changelog.md](changelog.md): changes and measurements of this fork
- [docs/porting.md](docs/porting.md): developer notes on NP2's build defines and the platform interface (translated from the original Japanese readme)
- [docs/upstream-history.md](docs/upstream-history.md): upstream NP2 / xnp2 version history (translated from the original Japanese update.txt)

## Credits and license

- **Neko Project II:** Yui and contributors.
- **i386c core and xnp2 (X11 port):** NONAKA Kimihiro.
- **np2pi:** irori.
- **License:** the repository has no single license file. Files with a copyright header (e.g. the i386c core, BSD-style) are under the terms stated there. The rest follows the original Neko Project II distribution terms. np2nw's own changes are offered under the same terms as the files they modify.
