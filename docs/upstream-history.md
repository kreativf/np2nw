# Neko Project II upstream history

Version history and developer notes from upstream NP2, translated from the
original Japanese `update.txt`. Newest versions are at the top. The
developer notes that opened the original file are at the end.

## ver0.83 → ver0.84

- i386c: various changes
- i386c: fixed bugs in the `rcl` and `rcr` instructions
- i386c: fixed the stack pointer going out of sync when an exception occurs
  during instruction execution
- i386c: fixed interrupt gates and trap gates setting an invalid error code
- i386c: fixed the segment limit check
- i386c: fixed `enter`, `leave`, `call`, `pusha` and `popa` raising an
  exception from the stack size check even in real mode
- i386c: fixed a bug when loading segment registers
- i386c: fixed the error code push during task gate handling
- i386c: fixed `iret` raising an exception, depending on the values on the
  stack, when returning to virtual-8086 mode
- i386c: fixed the operand size used when transferring to another code
  segment through a gate, which was taken from the stack segment instead of
  the gate type
- BIOS: 1F90h: fixed A20 not being restored after it was enabled
- BIOS: 1Bh: fixed memory access

### (Win32)

- Now built with NASM 2.09
- Fixed hostdrv being unusable in the Unicode build (`np2nt.exe`)

### (X11)

- Added a menu for STATSAVE
- Renamed the resume and STATSAVE files:
  - resume: `${HOME}/.np2/sav/sav` → `${HOME}/.np2/sav/np2.sav`
  - STATSAVE: `${HOME}/.np2/sav/s00` → `${HOME}/.np2/sav/np2.s00`
- Fixed the config file name ending up in the font path
- Added a menu for changing the emulation window size
- Stopped using deprecated GLib and GTK+ interfaces
- Reduced CPU usage
- The sound driver can now be changed from the configuration dialog
- Fixed a crash when sound is enabled in some environments
- No longer disables the deprecated GLib and GTK+ interfaces
- Now uses Autotools (`configure`) for building and installing
- When saving a file over an existing file of the same name, an overwrite
  confirmation dialog is shown (GTK+ 2.8 or later only)
- Added the Help key to the F12 key function assignments
- The "floppy disk image Files" filter in the file dialog now shows `.flp`
  files
- Fixed the LCD option in Screen Option staying checked after unchecking it
- Fixed the FDD seek sound not playing
- Fixed an out-of-bounds array access at 8 bpp color depth

## ver0.82 → ver0.83

### (X11)

- The file dialog now recognizes disk images with upper-case extensions
- The "IDE disk image Files" filter in the file dialog now shows `.hdi` and
  `.tfd` files

## ver0.81a → ver0.82

- MPU-PC98II: fixed the MIDI reset on mode switch
- VERMOUTH: replaced with version 1.15

### (Win9x)

- Fixed a module detection bug

### (X11)

- Fixed the I/O port of the PC-9801-26K not being configurable
- Fullscreen mode support
- Functions assigned to the F11 key:
  - toggle fullscreen mode
  - toggle the menu while in fullscreen

## ver0.81 → ver0.81a

- 80286 (ARM version): fixed the interrupt handler
- MOUSE: fixed the button flags
- PIT: fixed the serial counter
- HOSTDRV: fixed file extensions being removed (regression in ver0.81)
- BIOS: fixed the FDC switch/signal

## ver0.80 → ver0.81

- 80286 (x86 version): fixed `rep ins` and the two-byte `mov8` instruction
- 80286 (x86 version): clock fixes (`enter`)
- 80286 (C version): clock fixes (`cmp`, `jcc`, `test`, `enter`)
- 80286 (ARM version): fixed the `pop ss` instruction
- 80286 (ARM version): clock fixes (`cmp`, `jcc`, `test`, `enter`)
- 80286 (C version): fixed the `rep outsw` instruction
- MPU-PC98II: fixed the conductor
- MPU-PC98II: added the Request PC / Tempo commands
- DMA: added self-initialization
- GDC: fixed the flags on soft reset
- GRCG: fixed the flags on soft reset
- PIT: fixed the serial counter
- MOUSE: fixed interrupts
- ATRIC: fixed time running backwards
- SOUND: fixed the address bus
- WSS: fixed the data transfer size
- BIOS: 1842h: fixed it destroying the screen mode (regression in ver0.75)
- BIOS: fixed the CRT BIOS flag (PC-9821 mode)
- BIOS: fixed being unable to resume after a statsave taken during FDD access
- Fixed make/break handling of some (well, most…) keys
- Memory fixes (C core)
- Support for more than 16 MB of memory (IA32)

### Internal changes

- You will probably need to change

  ```c
  #define OEMTEXT(string)    (string)
  ```

  to

  ```c
  #define OEMTEXT(string)    string
  ```

- DMA, EGC and so on in the CPU folders were nearly identical code, so they
  were moved to the `mem` folder and shared.
- The Shift-JIS in `embed` is now the native encoding. On EUC platforms
  `SUPPORT_SJIS` is no longer needed. Also, the character encoding of the
  arguments to `fontmng_getsize` and `fontmng_getdrawsize` changed from SJIS
  to EUC.
- `codecnv` and `ucscnv` moved to `/codecnv`.
- The debug code in `pccore.c` and elsewhere was getting in the way, so it
  moved to the `trap` folder. You do not need to look at it unless
  `ENABLE_TRAP` is defined.

## ver0.79 → ver0.80

- BIOS: fixed the scroll command
- BIOS: fixed the system port (practically meaningless on i286/V30)
- GDC: the step flag is now reflected
- FDC: fixed the ready signal
- i286x: `div` instruction (i286-mode side)
- i286c: `div` instruction (V30-mode side)

### (X11)

- Joystick support (available only when SDL is used as the sound driver)
- Fixed garbled drawing of the key display and software keyboard when the
  screen depth is 24 bpp
- Support for creating T98-Next (`.NHD`) and Anex (`.HDI`) hard disk images

### (MacOSX)

- Added Japanese resources
- Enabled the software keyboard

## ver0.78 → ver0.79

- CGROM: fixed JIS83 box-drawing characters
- CGROM: fixed two-byte half-width character access
- 86PCM: fixed buffering
- BEEP: fixed BEEP PCM
- BIOS: fixed double-step cylinder seeks for 2D-type disks
- BIOS: fixed the FDD interrupt flag
- AMD98: added register reads
- VRAM: fixed skip-line drawing
- BMPSave: fixed saving with skip-line enabled

### (Win9x)

- Enabled the software keyboard

### (MacOSX)

- Calendar support

### Internal changes

- These now return `const`:

  ```c
  char *file_getext(const char *path);
  char *file_getname(const char *path);
  ```

- To mark the occasion, GIF saving is now supported. Link `vram/scrnsave.c`
  instead of `vram/scrnbmp.c`, then:

  ```c
  SCRNSAVE ss = scrnsave_get();
  scrnsave_writegif(ss, "out.gif", SCRNSAVE_AUTO);
  scrnsave_trash(ss);
  ```

  For BMP use `scrnsave_writebmp(ss, "out.bmp", SCRNSAVE_AUTO);`.

  Note that np21 in VGA mode can exceed 256 colors (GIF cannot be saved when
  `ss->type == SCRNSAVE_24BIT`).

## ver0.77 → ver0.78

- PIC: fixed the slave mask
- CGROM: fixed JIS83 box-drawing characters
- TEXTRAM: fixed JIS83 box-drawing characters
- 86PCM: fixed the interrupt status
- BIOS: memory is now cleared completely at boot. This is for Rance II; it
  may cause problems with other hot starts.
- BIOS: fixed the line drawing algorithm
- BIOS: fixed an abnormal circle radius
- BIOS: fixed JIS83 box-drawing characters
- LIO: support for BOX drawing with interior fill
- LIO: support for half-width hiragana
- LIO: provisional circle support

### (X11)

- Software keyboard support

### Internal changes

- Added file: `/lio/gcircle.c`

## ver0.76 → ver0.77

- BIOS: fixed the FDC BIOS
- FDD: fixed disk access becoming impossible after a reset made while the
  disk seek sound was playing

### (X11)

- Fixed compilation on architectures other than i386

## ver0.74 → ver0.76 (branch...)

- DMA: fixed the bank/address mask
- PIC: support for special mask mode
- PIT: support for the multiple latch command (uPD71054)
- CGROM: fixed two-byte half-width character handling
- CGWINDOW: fixed word access behavior (MacOS9/MacOSX/x11/SDL)
- MOUSE: fixed the uPD8255 command register
- 86PCM: fixed the buffer advancing even while stopped
- CS4231: PIO support
- BIOS: fixed vectors 08/1A/1F
- BIOS: fixed behavior on reset

### (Windows9x)

- PageUp and PageDown are swapped on AT machines

### Internal changes

- In general: if a file does not exist, drop it from the project; if you get
  link errors, grep for the symbol and add the file.
- Added files:
  - `/bios/bios1f.c`
  - `/bios/biosfd80.res`
  - `/cbus/ideio.h`
  - `/cbus/ideio.c` (when `SUPPORT_IDEIO` is defined)
  - `/cbus/atapicmd.h`
  - `/cbus/atapicmd.c` (when `SUPPORT_IDEIO` is defined)
  - `/cbus/idebios.res`
  - `/io/pcidev.h`
  - `/io/pcidev.c` (when `SUPPORT_PC9821` is defined)
- Removed files:
  - `/bios/bios02.c`
  - `/bios/bios08.c`
  - `/bios/biosboot.res`
  - `/common/pf_key.tbl`
  - `/sound/wavemix.h`
  - `/sound/wavemix.c`
  - `/sound/rhythmg.c`
  - `/lio/gview.c`
  - `/lio/gcolor1.c`
  - `/lio/gcolor2.c`
  - `/lio/gcls.c`
- The ROM images are being migrated from MASM to NASM.
- Do not define `SUPPORT_IDEIO` (it does not work properly yet).
- Testing hardware EMS enabled on IA32 as well.

## ver0.74 → ver0.75

- GDC: fixed vectors not being initialized
- GDC: fixed patterns
- ITF/BIOS: fixed behavior on reset
- BIOS: 1842h: fixed the monochrome flag
- EGC speedup (?)
- Rhythm fix (removed the PCM 44 kHz 16-bit mono restriction)
- LIO fixes

### (Windows)

- (I286X) fixed EGC byte access
- (I286X) fixed string instructions
- Floppy drive connection state can be specified

### (MacOS9)

- Floppy drive connection state can be specified
- MPU-PC98II settings dialog

### (WinCE)

- (I286A) memory fixes
- GDC: support for the 1.79 MHz GDC clock

### (X11)

- The architecture can be selected in the Configure dialog

### (MacOSX)

- Floppy drive connection state can be specified (FDD1 and FDD2 only)
- DIP switch images in the settings dialog
- MIDI playback through CoreMIDI
- Extended MPU-PC98II settings dialog
- Key Display support (clicking the mouse switches between FM and MIDI)

### 200-line mode (officially supported, `#define SUPPORT_CRT15KHZ`)

The 200-line mode found on the PC-9801 series (except the FELLOW, PC-9821 and
high-resolution machines) can now be set with `DIPswtch` in the
configuration file:

- 400-line mode: `DIPswtch=3e ?? ??`
- 200-line mode: `DIPswtch=3f ?? ??`

This corresponds to DIPSW 1-1 and is not what is usually called "200-line
mode" on the PC-9801VM and later.

Note: the usual 200-line mode on PC-98 machines doubles 640x200 vertically
and actually runs in 400-line mode.

This feature does not work correctly with the BIOS.ROM of the FELLOW, PC-9821
or high-resolution machines, which removed the DIPSW 1-1 switching. For this
reason NP2 does not provide a setting switch for it.

If you change `DIPswtch` while resuming, the screen mode can no longer be
changed correctly (the same thing happens when you change the DIP switches on
a running PC-98). Always reset afterwards.

### Key settings

Create a text file named `key.txt` in the same folder as `bios.rom` and so
on, and write the key settings in it.

Format:

```
[keyname] = [key1] (key2) (key3)
[keyname] [TAB] [key1] (key2) (key3)
userkey[1-2] = [key1] (key2) (key3) ... (key15)
```

Key names:

- Main keys: `0`–`9` `A`–`Z` `-` `^` `\` (the ¥ key) `@` `[` `]` `;` `:` `,`
  `.` `/` `_` `STOP` `COPY` `ESC` `TAB` `BS` `RET` `SPC` `XFER` `NFER` `INS`
  `DEL` `RLUP` `RLDN` `HMCL` `HELP`
- Function keys: `F1`–`F10` `VF1`–`VF5`
- Numeric keypad: `[0]`–`[9]` `[-]` `[/]` `[*]` `[+]` `[=]` `[,]` `[.]`
- Shift keys: `SHIFT` `CAPS` `KANA` `GRPH` `CTRL`

Normal keys can map to up to 3 keys pressed together, userkeys to up to 15.
The `[=]` key gets split at the `=`, so either separate with a TAB or write it
as `[EQU]`.

Examples:

```
W = UP                 (turn the diamond of keys into cursor keys…)
S = LEFT
D = RIGHT
X = DOWN
[7] = [4] [8]          (keypad diagonals as simultaneous presses…)
[9] = [6] [8]
[1] = [4] [2]
[3] = [6] [2]
userkey1 = CTRL XFER   (CTRL+XFER, toggles the FEP/input method)
userkey2 = D O A Z     (D+O+A+Z pressed together)
```

### Internal changes

- Moved `win9x/unasm` to generic (and added P6 and FPU instruction support).
- Moved `np2info` to generic:
  - the escape syntax changed from `!KEY` to `%KEY%`
  - with `ex == NULL` it should use the OS's line break
  - (for MacOSX, `np2info.cpp` will probably just move over as is)
- The keystat code that lived in `io/serial.*` moved to `/keystat.*`: link
  `keystat.c` and include `keystat.h`.
- `SUPPORT_WAVEMIX` was removed and replaced by `SUPPORT_SWSEEKSND`. If the
  platform does seek sounds in hardware, it would be nice if you defined
  `SUPPORT_HWSEEKSND`.
- Call `keystat_initialize` (`keystat_reset`) to initialize…

## ver0.73 → ver0.74

- SASI support at the I/O level (INT3/DMA#0/BIOS: d0000-d0fff)
- SCSI hard disk support
- np2qn-style HOSTDRV support
- Extended memory fix (80286)
- VRAM: fixed memory corruption on the normal display
- GDC: support for the 1.79 MHz GDC clock
- GDC: the scan frequency is now variable
- GDC: fixed the mask being mirrored left to right
- GDC: fixed text processing (uPD7220A? cmd:05)
- GDC: fixed the VECTE command (R) (added the undocumented T)
- GDC: fixed the TEXTE command (SL/T) (added the undocumented L/C/R)
- GDC: fixed behavior while the GRCG/EGC is active
- EGC: fixed the mask flag
- FDC: fixed DMA and status
- SERIAL: fixed the keyboard status
- uPD4990: fixed undefined output while on hold
- RHYTHM: fixed resume not being applied
- ADPCM: fixed sample reads with MSB/LSB swapped
- BIOS: the screen mode set by the DIP switches is applied at boot
- BIOS: results of 1840h/1841h/1842h/1847h are now written to the work memory
- BIOS: 1847h: fixed the mask not being mirrored left to right
- BIOS: support for 1848h/1849h/184ah
- ITF: fixed BEEP not being initialized on the PC-9801VM/PC-286
- ITF: a hardware reset is now done when SSP finishes
- IDE: the DIP switch setting (SW2-6) is now honored

### (Windows)

- (I286X) fixed the `sidt` instruction
- (I286X) fixed text RAM access
- (I286X) fixed interrupts
- (I286X) fixed the EGC shifter
- Fixed the About dialog
- ROMEO and so on…

### (MacOS9)

- Fixed the keypad `[+]` and `[/]` keys
- `file_attr()` now returns `FILEATTR_READONLY`…

### (MacOSX)

- Fixed the keypad `[+]` and `[/]` keys
- `file_attr()` now returns `FILEATTR_READONLY`…
- Fixed the tool window
- FDI image support (that was quick, Yui!)
- Fullscreen fix (probably…)
- Mouse drag support (a silly mistake, oops)

### Userkey

`userkey1` and `userkey2` can be set to any keys by editing the cfg file.

Format:

```
userkey1 = [key1] (key2) (key3)...
```

Key names:

- Main keys: `0`–`9` `A`–`Z` `-` `^` `\` (the ¥ key) `@` `[` `]` `;` `:` `,`
  `.` `/` `_` `STOP` `COPY` `ESC` `TAB` `BS` `RET` `SPC` `XFER` `NFER` `INS`
  `DEL` `RLUP` `RLDN` `HMCL` `HELP`
- Function keys: `F1`–`F10` `VF1`–`VF5`
- Numeric keypad: `[0]`–`[9]` `[-]` `[/]` `[*]` `[+]` `[=]` `[,]` `[.]`
- Shift keys: `SHIFT` `CAPS` `KANA` `GRPH` `CTRL`

Examples:

```
userkey1 = CTRL XFER   (CTRL+XFER, for toggling the FEP/input method)
userkey2 = D O A Z     (D+O+A+Z pressed together)
```

This is a simple implementation and will change in ver0.75. In ver0.74 the
shift keys may also end up in an inconsistent state.

### Internal changes

- `pccore.h` now includes `statsave.h` → remove `#include "statsave.h"`.
- Renamed `io/extmem` to `io/emsio`. (IA32 does not need `emsio`, but it may
  be needed for the NEC EMS bank scheme.)
- `np2cfg.hddfile[2]` → `np2cfg.sasihdd[2]`
- `void diskdrv_sethdd(REG8 drv, const char *fname);`
  - `drv` is the BIOS device number:
    - `0x00`–`0x01`: SASI #0-1
    - `0x20`–`0x23`: SCSI #0-3 (only when `SUPPORT_SCSI` is defined)
- `bios/sxsibios.c` must be linked.
- `cbus/sasiio.c`: link when `SUPPORT_SCSI` is defined.
- `cbus/scsiio.c`, `cbus/scsicmd.c`: link when `SUPPORT_SCSI` is defined.
- Hardware EMS is disabled on IA32:
  - changed to `#define CPU_SETEXTSIZE() init_mem()` (done)
  - removed the EMM part of `memory.c` (done)
  - changed cpumem `extmem_size` to `CPU_EXTMEM`, `CPU_EXTMEMSIZE` (done)
  - removed `protectmem_size` (done)

  However, since `emm386.exe` cannot be used, maybe hardware EMS would be
  better left enabled? It looks like it would be consistent. Using the NEC
  EMS bank scheme on top of a 386 or later is just too silly.
- Moved `FTYPE` from `dosio.h` to `common.h`.
- Quietly made FDI images readable.
- Floppy drives: the code now looks at `np2cfg.fddequip`. The default is two
  drives: `np2cfg.fddequip = 0x03` (drive 1 = bit 0 … drive 4 = bit 3). The
  equipment state actually in use is `fdc.equip`, updated on reset. Change it
  in `main()`, write it to the cfg, and so on, as needed.
- S98 is now linked only when `SUPPORT_S98` is defined (Win9x, MacOSX,
  x11 (`USE_GTK`)).
- PC9861K is now linked only when `SUPPORT_PC9861K` is defined (meaningless
  if the port has no serial communication support).
- userkey:
  - in `ini.c`, update `np2cfg.userkey` with `profile_setkeys` and
    `profile_getkeys`
  - add key codes `0x76` and `0x77` to some key on the keyboard

### Memo

- Why does the real machine clear VRAM on a floppy boot?

## ver0.72 → ver0.73

- More optimizations, mainly for RISC, part 2
- Support for the EPSON PC series architecture
- ARM CPU core support
- CPU (I286C): fixed the single-step interrupt
- CPU (I286C): fixed the clock counts of `int3` / `int imm8` / `into`
- CPU (I286C): fixed `shl r/m8,cl` / `shr r/m8,cl`
- CPU (I286C): `sar r/m` (workaround for an eVC3/eVC4 compiler bug)
- CPU (I286C/I286X/I286A): group 7 and such…
- DMAC: fixed address and counter being swapped on input
- PIT: fixed the beep counter
- NP2SYSP: fixed a freeze the moment the port is accessed
- CALENDAR: fixed the time not incrementing
- ITF: fixed corruption of the emulator's internal memory when extended
  memory is used
- CS4231: fixed it no longer playing
- CS4231: DMA and IRQ can now be changed
- CS4231: default DMA channel changed to #1
- MIDI: fixed STATSAVE
- SOUND: JAST SOUND support
- Vermouth: support for some Roland GS commands

Note: in ver0.73, D000–DFFF becomes RAM in EPSON mode. Do not place the
SOUND BIOS at D000 or D400, or else make sure UMB drivers and the like do not
overwrite it.

### (X11)

- Experimental Qt 2.x support
- Experimental SDL support
- Fixed the beep volume not being saved to the configuration file

### For ver0.73 ports

- Link `io/necio.c` and `io/epsonio.c`.
- Remove `io/itf.c` from the link.
- Model selection in the config (http://retropc.net/yui/cvs/config.gif): set
  `np2cfg.model` to the string `"VM"`, `"VX"` or `"EPSON"`
  (`common/strres` provides `str_VM`, `str_VX` and `str_EPSON` for these).
- JAST SOUND selection (http://retropc.net/yui/cvs/jastsnd.gif): it is on the
  parallel port, so change the platform-dependent `COMMNG.C` to call
  `CMJASTC`. Whether it is used is a per-OS setting (in `np2oscfg`).
- `wavemix` and `sound/getsnd` are not needed in ver0.73, but are planned to
  be used around ver0.74 (as a shared routine for Seeksnd?/OPNA/AMD-98). Not
  sure what to do with the existing seeksnd interface…

### Changes not worth listing in the history

- Added a simple protected mode to i286a/i286c/i286x (no protection, no
  tasks)
- The DMAC can now be relocated
- Adjusted the CPU/EGC structures
- BIOS: DISK BIOS support (however, normal BIOS calls are still simulated at
  the BIOS level without going through the DISK BIOS)
- BIOS: SASI/SCSI BIOS ROM support (BIOS address d000:0000)

  Supplementary note (moved to ver0.74): in most cases the SASI/SCSI BIOS is
  only used at boot, so even if its RAM contents get overwritten, HDD access
  still works. This is fine as long as applications do not access the
  SASI/SCSI BIOS directly. Up to ver0.72 the SASI/SCSI BIOS was not
  supported (that is, not used), so software that worked up to ver0.72 should
  almost certainly still work.
- hostdrv...

## ver0.71 → ver0.72

- Optimizations, mainly for RISC (CPU, BEEP counter, BIOS, etc.)
- CPU: fixed the `aaa` instruction
- PIT: fixed interval timer interrupts and recovery
- VRAM: the relation between SL and LR was wrong
- PC-9801-26K: fixed the status
- PSG: fixed the sound generation timing (on volume changes)
- Mouse: fixed arithmetic for negative movement
- Fixed changes to only some settings not being saved to the cfg
- vermouth: bank switching enabled on Win9x, MacOS and X11
  - done: MacOSX → use `cmver`
  - done: x11 → use `midimod_loadall` instead of
    `midimod_loadprogram`/`rhythm`
- ini/cfg: added `biospath` (an empty string means the dosio current
  directory)

### (MacOSX)

- Fixed the Open/Save dialogs
- Fixed drag and drop
- vermouth now goes through `cmver`
- XFER and NFER are assigned to the Kana and Eisu keys
- The window position is now saved in `np2.cfg`
- The keys previously assigned to F12 are now split between F11 and F12
  (needs reconfiguring)
- NFER and XFER (and Kana) added to the assignable keys
- Command+click now acts as a right click

### (Win9x)

- Fixed garbage left on screen when switching from the standard display to
  the plasma display

### (WinCE)

- Software keyboard support

### (X11)

- Experimental Qt support
- MIT Shared-Memory Extension shared pixmap support
- Reduced wasted work when drawing the screen
- Key Display support

### Notes from Debuneko

- Required: add the defines you need from the following to `compiler.h`:
  - `OSLANG_SJIS`, `OSLANG_EUC`
  - `OSLINEBREAK_CR`, `OSLINEBREAK_LF`, `OSLINEBREAK_CRLF`
  - `SUPPORT_ANK`, `SUPPORT_SJIS`, `SUPPORT_EUC`
- Changes:
  - `(target)/keydisp` → `(generic)/keydisp`
  - `(target)/cmmidi` → `(target)/cmver` (when using only vermouth)

Basically, nothing else should be needed unless you get link errors from the
files added for the WinCE and SDL versions.

## ver0.70 → ver0.71

- CPU: fixed the `enter` instruction (level >= 2) (C version only)
- Memory switch: fixed the initial value (coprocessor flag)
- FDC: Read ID support
- FDD: fixed the cache not being flushed on Write ID
- np2sysp: fixed a wrong port number
- PSG: stereo output support
- PC-9801-14: fixed the DIPSW port, changed the PIT clock
- AMD-98: fixed the clock, resume support

### (Win9x)

- Fixed keydisp PSG
- Mouse fixes

### (MacOS9)

- Mouse support (Classic only)
- Keyboard fixes:
  - key input is suppressed while running in the background
  - Classic: now uses the old Classic routine
  - Carbon: key repeat support
- Menu fixes
- The emulation window is now resizable

### (MacOSX)

- Mouse fixes
- New Disk fixes
- Help support
- Added an IIx-only logo
- Document icons added/changed
- Changed the About display
- AMD-98 support
- Screen rotation support
- Added emulation keys
- The seek sound is now included in the resources (no external file needed)
- Various other small fixes

## Developer notes

### Known issue in the TRACE build

In the TRACE build (`i286_step()`) there are problems such as the
single-step interrupt firing over and over, and interrupts occurring right
after `mov SS`. I'll fix this if I ever have the energy (it only matters when
tracing 286 code anyway…).

### CHARSET_OEM

The idea is to process text in the OS's own character encoding instead of
converting to Shift-JIS every time… It does not work yet. Do not define it.

- `OEMCHAR` (currently fixed to `char`; in the future `UINT16` for UCS-2 and
  `UINT32` for UCS-4)
- Added `OEMTEXT`
- Please check that your port still compiles.

#### Step 1 (WinCE, X11)

Adjust the conversion between the OEM encoding and SJIS (EMBED/hostdrv).
(FONTMNG stays SJIS and the conversion happens in EMBED.)

- Actually… the input to `file_catname` and `file_cmpname` in the X11
  DOSIO is SJIS… (In NP2, file names are supposed to follow `OSLANG`… or so
  I thought, but hostdrv feeds them in as raw SJIS? Oops.)
- The EUC two-byte check `(((c - 0xa1) & 0xff) < 0x5d)` goes wrong on
  half-width katakana (`0x8e`). Would `(c & 0x80)` be better?
- The current… (the original sentence breaks off here)
- Move the `#include` of `codecnv.h` into `compiler.h`.
- Change

  ```c
  #if defined(OSLANG_EUC)
  	codecnv_sjis2euc(tmp, NELEMENTS(tmp), src, (UINT)-1);
  	file_catname(path, tmp, NELEMENTS(path));
  #elif defined(OSLANG_UTF8)
  	oemtext_sjis2oem(tmp, NELEMENTS(tmp), src, (UINT)-1);
  	file_catname(path, tmp, NELEMENTS(path));
  #else
  	file_catname(path, src, NELEMENTS(path));
  #endif
  ```

  by defining

  ```c
  #define oemtext_sjis2oem codecnv_sjis2euc
  #define oemtext_oemsjis2 codecnv_euc2sjis
  ```

  and then writing

  ```c
  #if defined(OSLANG_ANK) || defined(OSLANG_SJIS)
  	file_catname(path, src, NELEMENTS(path));
  #else
  	oemtext_sjis2oem(tmp, NELEMENTS(tmp), src, (UINT)-1);
  	file_catname(path, tmp, NELEMENTS(path));
  #endif
  ```

  instead?
- Memo: http://euc.jp/i18n/charcode.ja.html

#### Step 2 (WinNT, MacOSX)

UCS-2 support for `OEMCHAR`.

#### Step 3 (MacOSX)

Reconcile the ANSI code page and the Macintosh code page.
Memo: http://homepage1.nifty.com/nomenclator/unicode/normalization.htm

#### Step 4 (WinNT, WinCE, MacOSX, X11)

Move the font functions from SJIS to the OEM encoding.
