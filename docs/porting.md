# Porting Neko Project II

Developer notes from upstream NP2 describing the compile-time defines a port
can set and the platform interface a port must implement.

(Translated from the original Japanese `readme.txt`.)

## Defines

### `MEMOPTIMIZE` — limiting memory usage for optimization

`MEMOPTIMIZE` takes a value from 0 to 2. The expected setting depends on the
target CPU:

- `MEMOPTIMIZE` undefined: machines with an enabled L2 cache, Celeron 333A or
  later
- `MEMOPTIMIZE = 0`: x86
- `MEMOPTIMIZE = 1`: desktop RISC such as PowerPC
- `MEMOPTIMIZE = 2`: embedded RISC such as StrongARM

### `REG8` / `REG16` — argument and return-value optimization

These are for compilers that do not optimize well when function arguments or
return values use a type other than `int`. Normally the definitions in
`common.h` are used.

- `REG8`: a `UINT8` value. If `sizeof(REG8) != 1`, the upper bits must be
  zero-filled.
- `REG16`: a `UINT16` value. If `sizeof(REG16) != 2`, the upper bits must be
  zero-filled.

In both cases the side that sets the value does the zero-fill, and the side
that reads it assumes it has already been zero-filled.

### OS language selection

- `OSLANG_SJIS`: interpret Shift-JIS kanji encoding
- `OSLANG_EUC`: interpret EUC kanji encoding

Line breaks:

- `OSLINEBREAK_CR`: MacOS, `"\r"`
- `OSLINEBREAK_LF`: Unix, `"\n"`
- `OSLINEBREAK_CRLF`: Windows, `"\r\n"`

Note: at present the line break is set individually in the following source
files (because on Windows some APIs want `\r\n` and others `\n`):

- `common/_memory.c`
- `debugsub.c`
- `statsave.c`

String functions (used to select what `milstr.h` provides):

- `SUPPORT_ANK`: link the ANK string functions
- `SUPPORT_SJIS`: link the SJIS string functions
- `SUPPORT_EUC`: link the EUC string functions

Note: currently `milstr.h` still defines all of these unconditionally. From
ver0.73 the definitions are removed from `milstr.h`, and whatever is specified
in `compiler.h` applies.

### `CPUCORE_IA32`

Use the IA32 architecture. Things to note when using i386c:

- On a CPU panic or when showing a warning, it calls an API named `msgbox()`.
  Define it suitably, for example in `compiler.h`.
- On architectures without `sigsetjmp(3)` and `siglongjmp(3)`, add the
  following defines, for example to `compiler.h`:

```c
#define sigjmp_buf              jmp_buf
#define sigsetjmp(env, mask)    setjmp(env)
#define siglongjmp(env, val)    longjmp(env, val)
```

### Other feature defines

- `CPUSTRUC_MEMWAIT`: move the memory wait values into the `cpucore`
  structure (`vramop`).
- `CGWND_FONTPTR`: give `cgwindow` a font pointer. Currently this has little
  practical effect.
- `SUPPORT_CRT15KHZ`: support 15.98 kHz horizontal scan (DIPSW 1-1).
- `SUPPORT_CRT31KHZ`: support 31.47 kHz horizontal scan. The Fellow-type
  machines use this.
- `SUPPORT_PC9821`: support the PC-9821 extensions. This naturally requires a
  386, and it also requires `SUPPORT_CRT31KHZ` (because the high-resolution
  BIOS is used).
- `SUPPORT_PC9861K`: support the PC-9861K (RS-232C expansion interface).
- `SUPPORT_IDEIO`: support IDE at the I/O level. It can do little more than
  ATA reads, though.
- `SUPPORT_SASI`: support SASI hard disks. If this is not defined, the disk
  interface always operates as IDE.
- `SUPPORT_SCSI`: support SCSI hard disks. It does not work at all.
- `SUPPORT_S98`: capture S98 logs.
- `SUPPORT_WAVEREC`: provide a function that writes a WAV file at the sound
  level. Sound output stops while writing, so it is mostly for debugging.

## Screen

The PC-9801 series screen is 641x400 by default. That does not fit in VGA
(640 pixels wide), so to force it into VGA the horizontal screen size is
expressed as `width + extend`:

- `8 < width < 640`
- `8 < height < 480`
- `extend = 0` or `1`

```c
typedef struct {
	BYTE	*ptr;		// VRAM pointer
	int		xalign;		// x offset
	int		yalign;		// y offset
	int		width;		// width
	int		height;		// height
	UINT	bpp;		// screen color depth in bits
	int		extend;		// width extension
} SCRNSURF;
```

The surface size is `(width + extend) x height`. (The original note writes
`extern` here, a typo for `extend`.)

### `const SCRNSURF *scrnmng_surflock(void)`

Begin drawing to the screen.

### `void scrnmng_surfunlock(const SCRNSURF *surf)`

End drawing to the screen. The screen is updated at this point.

### `scrnmng_setwidth` / `scrnmng_setextend` / `scrnmng_setheight`

```c
void scrnmng_setwidth(int posx, int width)
void scrnmng_setextend(int extend)
void scrnmng_setheight(int posy, int height)
```

Change the drawing size:

- Resize the window.
- In fullscreen mode, change the displayed area instead.
- `SCRNSURF` must return these values.
- `posx` and `width` are multiples of 8.

### `BOOL scrnmng_isfullscreen(void)`

Get the fullscreen state. Not used by the NP2 core.

- return: nonzero when in fullscreen

### `BOOL scrnmng_haveextend(void)`

Get the width state.

- return: nonzero if the width extension is supported

### `UINT scrnmng_getbpp(void)`

Get the screen color depth.

- return: number of bits (8/16/24/32)

### `void scrnmng_palchanged(void)`

Notification that the palette has been updated (only needed when 8-bit
screens are supported).

### `RGB16 scrnmng_makepal16(RGB32 pal32)`

Create a 16-bit color from an `RGB32` value (only needed when 16-bit screens
are supported).

## Sound

NP2's sound data is obtained from `sound.c` through these functions:

```c
const SINT32 *sound_pcmlock(void)
void sound_pcmunlock(const SINT32 *hdl)
```

- `SOUND_CRITICAL`: insert a semaphore (see `sndcsec.c`).
- `SOUNDRESERVE`: size of the reserve buffer, in milliseconds.

These are for platforms that process sound in an interrupt. `SOUNDRESERVE`
gives the maximum interrupt latency. (On Win9x the port watches its own ring
buffer, so there is no interrupt and sound writes arrive exactly on schedule;
this handling was not needed there.)

### `UINT soundmng_create(UINT rate, UINT ms)`

Allocate the sound stream.

- input:
  - `rate`: sampling rate (11025/22050/44100)
  - `ms`: sample buffer size in milliseconds
- return: number of samples in the buffer actually obtained

The port does not have to honor `ms` (SDL and others restrict the buffer
size). NP2's sound buffer handling uses only the return value.

### `void soundmng_destroy(void)`

Shut down the sound stream.

### `void soundmng_reset(void)`

Reset the sound stream.

### `void soundmng_play(void)`

Start playing the sound stream.

### `void soundmng_stop(void)`

Stop the sound stream.

### `void soundmng_sync(void)`

Sound stream callback.

### `void soundmng_setreverse(BOOL reverse)`

Set output channel reversal for the sound stream.

- input: `reverse`: nonzero swaps left and right

### `BOOL soundmng_pcmplay(UINT num, BOOL loop)`

Play a PCM sample.

- input:
  - `num`: PCM number
  - `loop`: nonzero to loop

### `void soundmng_pcmstop(UINT num)`

Stop a PCM sample.

- input: `num`: PCM number

## Mouse

### `BYTE mousemng_getstat(SINT16 *x, SINT16 *y, int clear)`

Get the mouse state.

- input: `clear`: if nonzero, reset the counters after reading the state
- output:
  - `*x`: x movement count since the last clear
  - `*y`: y movement count since the last clear
- return:
  - bit 7: left button state (0 = pressed)
  - bit 5: right button state (0 = pressed)

## Serial / parallel / MIDI

### `COMMNG commng_create(UINT device)`

Open a serial device.

- input: device number
- return: handle (NULL on failure)

### `void commng_destroy(COMMNG hdl)`

Close a serial device.

- input: handle (the original text repeats "NULL on failure" here, i.e. the
  handle may be NULL)

## Joystick

### `BYTE joymng_getstat(void)`

Get the joystick state.

- return:
  - bit 0: up (0 = pressed)
  - bit 1: down
  - bit 2: left
  - bit 3: right
  - bit 4: rapid-fire button 1
  - bit 5: rapid-fire button 2
  - bit 6: button 1
  - bit 7: button 2

## System

### `void sysmng_update(UINT bitmap)`

Called when the system state changes.

### `void sysmng_cpureset(void)`

Called on reset.

### `void taskmng_exit(void)`

Exit the system.
