# np2nw: Neko Project II for the Sharp NetWalker

np2nw is a PC-9801 / PC-98 emulator for the **Sharp PC-Z1 NetWalker**, a 2009 pocket computer. It has a Freescale i.MX515 processor (one ARM Cortex-A8 at 800 MHz), 512 MB of RAM and a 1024×600 screen.

It runs PC-98 games directly on the Linux console, without X. It's a fork of [np2pi](https://github.com/irori/np2pi) by irori, which ported Neko Project II (NP2) by Yui to the Raspberry Pi with SDL 1.2.

What this fork adds:
- **A fast 386 build.** The C 386 core is about 2.4× faster than upstream np2pi on this hardware, from building without PIE, real-mode fast paths, profile-guided optimisation and reusing the ARM-assembly drawing code.
- **Floppy images on the command line.**
- **A software mouse pointer in the NP2 menu.** The NetWalker's display has no hardware cursor.
- **A benchmark mode** for reproducible speed and correctness tests.

[changelog.md](changelog.md) has the full history, the measurements, and which games need which core.

## Two builds

| Binary | Core | Use it for |
|---|---|---|
| `np2-286` | i286a: hand-written ARM assembly, very fast | Games that run on a 286 (V30/80286). Usually the best choice |
| `np2-386` | i386c: C, slower | Games that need a 386: 32-bit code or protected mode |

Games whose CONFIG.SYS loads a 386 memory manager (VEM486, EMM386) run much slower on the 386 build. If the game doesn't really need it, use the 286 build or load HIMEM.SYS instead. See the changelog for details.

## Building

You need an armv7a hard-float cross toolchain and a target root filesystem with SDL 1.2 (or sdl12-compat) and SDL_ttf.

```sh
cd sdl
make -f makefile.rpi386 SYSROOT=/path/to/target/rootfs     # 386 build -> ../bin/np2-386
make -f makefile.rpi                                        # 286 build
```

The 386 makefile also supports profile-guided optimisation (`PGO=gen` / `PGO=use`); see the comments at its top and the "Building" section of the changelog.

### 32-bit x86

np2nw also runs on old PCs and netbooks under X11. You need a 32-bit gcc, SDL 1.2 (or sdl12-compat), SDL_ttf, libX11 and libXext.

```sh
cd sdl
CFLAGS="-O2 -march=bonnell -pipe" ./build-x86.sh     # -> ../bin/np2-286, np2-386, np2-9821
```

`-march=bonnell` is for the Intel Atom N270; use your own processor's name. The x86 builds use the C versions of the drawing and sound code. The 286 and 386 builds are about equally fast there, so the only reason to pick one is what the game needs. Profile-guided optimisation works too; see the comments at the top of the script.

The picture goes straight to X11 instead of through SDL, which is about 8× faster on an Atom. It needs a processor with SSE2 for that speed (`-march=` or `-msse2`). When running:
- `NP2_X11=0` goes back to SDL.
- `NP2_KMS_SCALE=smooth|sharp|none` picks the scaling.

## Running

```sh
np2-386 [IMAGE.hdi] [FLOPPY1 [FLOPPY2 ...]]
```

- **Files:** the emulator reads and writes `np2.cfg` in the current directory.
- **Hard disk:** set the hard-disk image there (`HDD1FILE=`) or pass it on the command line.
- **Floppies:** floppy images on the command line go into drives 1–4 in order.
- **CD:** a `.iso` or `.cue` on the command line, `--cd FILE`, `CDROMIMG=` in `np2.cfg`, or the F11 menu. DOS also needs its CD driver (`NECCDD.SYS` and `MSCDEX.EXE`, not included).

**Keys**

| Key | Action |
|---|---|
| F11 or middle mouse button | NP2 menu: disks, reset, settings, keyboard/joystick mode |
| Ctrl+F11 | Quit |

The NetWalker has no numeric keypad. For games that move with the numpad, use menu → Device → **JoyKey-1**. The arrow keys then act as a joystick, with Z/Return and X/Space as buttons.

**Font**
- If a `FONT.ROM` dump of a real PC-98 font is present, it is used.
- Otherwise NP2 builds its font from a TrueType font linked as `default.ttf`. A 16-pixel font such as IPA Gothic works well.

## Documentation

- [changelog.md](changelog.md): changes and measurements of this fork
- [docs/porting.md](docs/porting.md): developer notes on NP2's build defines and the platform interface (translated from the original Japanese readme)
- [docs/upstream-history.md](docs/upstream-history.md): upstream NP2 / xnp2 version history (translated from the original Japanese update.txt)

## Credits and license

- **Neko Project II:** Yui and contributors.
- **i386c core and xnp2 (X11 port):** NONAKA Kimihiro.
- **np2pi:** irori.
- **License:** the repository has no single license file. Files with a copyright header (e.g. the i386c core, BSD-style) are under the terms stated there. The rest follows the original Neko Project II distribution terms. np2nw's own changes are offered under the same terms as the files they modify.
