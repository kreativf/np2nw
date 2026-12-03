/* the CD is ejected, changed or flushed while the sound thread reads CD audio from it */
#include "boot.h"
static void cmd(const UINT8 *p) { int i; iocore_out8(0x432, 1); iocore_out8(0x64c, 0xa0); iocore_out8(0x64e, 0xa0);
	for (i=0; i<12; i+=2) iocore_out16(0x640, p[i] | (p[i + 1] << 8)); }
int main(void) {
	UINT8 play[12] = {0x45,0,0,0,0,200,0,0,200}, rd[12] = {0x28}; int i, j, played = 0; UINT32 t;
	makecd(); np2cfg.delayms = 20; boot("t.cue", 44100);
	CHECK(sxsi_getfilename(2)); soundmng_play();
	t = SDL_GetTicks();
	for (i=0; SDL_GetTicks() - t < 4000; i++) {
		cmd(play); cmd(play);
		played += ideio.daplaying != 0;
		if (i & 1) SDL_Delay(rnd() % 12);
		switch(rnd() % 4) {
			case 0: diskdrv_setcd(NULL); CHECK(ideio.daplaying == 0); break;
			case 1: diskdrv_setcd("t.cue"); CHECK(ideio.daplaying == 0); break;
			case 2: sxsi_allflash(); break;
			case 3: cmd(rd); for (j=0; j<1024 && (iocore_inp8(0x64e) & 8); j++) CHECK((iocore_inp16(0x640) & 0xff) == 0); break;	/* sector 0 is all zero */
		}
		diskdrv_setcd("t.cue");
	}
	CHECK(played > 100);
	printf("%d ejects while playing", played);
	pccore_term();
	return 0;
}
