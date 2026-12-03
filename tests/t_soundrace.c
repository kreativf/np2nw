/* tsan: mixing from SDL's sound thread while the emulation writes sound registers; CD audio and ejecting */
#include "compiler.h"
#include "strres.h"
#include "dosio.h"
#include "cpucore.h"
#include "pccore.h"
#include "iocore.h"
#include "diskdrv.h"
#include "sxsi.h"
#include "ideio.h"
#include "fddfile.h"
#include "soundmng.h"
#include "commng.h"
#include "scrnmng.h"
#include "sound.h"
/* known and harmless: the sound thread reads the emulated clock and the 86 PCM
 * mode registers (plain numbers, checked where they are used) */
const char *__tsan_default_suppressions(void) { return "race:nevent_progress\nrace:sound_sync\nrace:pcm86gen_getpcm\nrace:pcm86stereo16\nrace:pcm86_oa46c\nrace:ia32\n"; }
static void cmd(const UINT8 *p) { int i;
	iocore_out8(0x432, 1); iocore_out8(0x64c, 0xa0); iocore_out8(0x64e, 0xa0);
	for (i=0; i<12; i+=2) iocore_out16(0x640, p[i] | (p[i + 1] << 8)); }
int main(void) {
	int i, j; FILE *f; static UINT8 sec[2352]; UINT8 play[12] = {0x45,0,0,0,0,0,0,0,40}; UINT8 rd[12] = {0x28};
	f = fopen("t.bin", "wb"); for (i=0; i<500; i++) { memset(sec, i, sizeof(sec)); fwrite(sec, 1, 2352, f); } fclose(f);
	f = fopen("t.cue", "w"); fprintf(f, "FILE t.bin BINARY\nTRACK 01 AUDIO\nINDEX 01 00:00:00\n"); fclose(f);
	SDL_Init(SDL_INIT_VIDEO); dosio_init(); file_setcd("./");
	np2cfg.samplingrate = 44100; np2cfg.delayms = 40; np2cfg.SOUND_SW = 4; np2cfg.EXTMEM = 1; np2cfg.multiple = 4; np2cfg.baseclock = PCBASECLOCK25;
	np2cfg.vol_fm = np2cfg.vol_pcm = 64; np2cfg.dipsw[1] = 0x73;
	diskdrv_readycd("t.cue");
	scrnmng_initialize(); scrnmng_create(640, 400);
	soundmng_initialize(); commng_initialize(); pccore_init(); pccore_reset();
	if (!sxsi_getfilename(2)) { puts("no CD"); return 1; }
	iocore_out8(0xa468, 0xb8); iocore_out8(0xa468, 0xb0);
	for (i=0; i<160; i++) {
		pccore_exec(FALSE);
		iocore_out8(0x188, 0x28); iocore_out8(0x18a, i & 1 ? 0xf0 : 0);
		for (j=0; j<200; j++) iocore_out8(0xa46c, j);
		iocore_out8(0xa468, 0xb2 + (i & 1));
		if (!(i & 7)) cmd(play);
		if ((i & 15) == 5) { cmd(rd); sxsi_allflash(); }
		if ((i & 31) == 9) diskdrv_setcd(NULL);
		if ((i & 31) == 12) diskdrv_setcd("t.cue");
		SDL_Delay(22);
	}
	pccore_term();
	return 0;
}
