/* starts the emulated machine without a screen loop. CD image: cd or NULL */
#include "compiler.h"
#include "strres.h"
#include "dosio.h"
#include "cpucore.h"
#include "pccore.h"
#include "iocore.h"
#include "diskdrv.h"
#include "fddfile.h"
#include "sxsi.h"
#include "ideio.h"
#include "soundmng.h"
#include "commng.h"
#include "scrnmng.h"
#include "sound.h"
#define CHECK(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
static UINT32 rnd_s = 1;
static UINT32 rnd(void) { rnd_s ^= rnd_s << 13; rnd_s ^= rnd_s >> 17; rnd_s ^= rnd_s << 5; return rnd_s & 0x7fffffff; }
static void boot(const char *cd, int hz) {
	SDL_Init(SDL_INIT_VIDEO); dosio_init(); file_setcd("./");
	np2cfg.samplingrate = hz; np2cfg.delayms = 40; np2cfg.SOUND_SW = 4; np2cfg.EXTMEM = 1; np2cfg.multiple = 4; np2cfg.baseclock = PCBASECLOCK25;
	np2cfg.vol_fm = np2cfg.vol_pcm = 64; np2cfg.dipsw[1] = 0x73;
	if (cd) diskdrv_readycd(cd);
	scrnmng_initialize(); scrnmng_create(640, 400);
	soundmng_initialize(); commng_initialize(); pccore_init(); pccore_reset();
}
static void makecd(void) {
	int i; FILE *f; static UINT8 s[2352];
	unlink("t.bin"); f = fopen("t.bin", "wb");
	for (i=0; i<500; i++) { memset(s, i, sizeof(s)); memcpy(s, "\0\xff\xff\xff\xff\xff\xff\xff\xff\xff\xff\0\0\0\0\1", 16); fwrite(s, 1, 2352, f); }
	fclose(f);
	f = fopen("t.cue", "w");
	fprintf(f, "FILE t.bin BINARY\nTRACK 01 MODE1/2352\nINDEX 01 00:00:00\nTRACK 02 AUDIO\nINDEX 00 00:02:00\nINDEX 01 00:02:10\nTRACK 03 AUDIO\nINDEX 01 00:04:00\n");
	fclose(f);
}
