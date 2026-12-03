/* damaged cue sheets, random ATAPI traffic, ejecting in the middle of a transfer */
#include "boot.h"
#include <sys/stat.h>
static void readall(void) {
	_SXSIDEV *s = sxsi_getptr(2); UINT8 raw[2352], buf[4096]; long p, n; UINT t; CDTRK k;
	n = s->totals; k = sxsicd_gettrk(s, &t);
	CHECK(t >= 1 && t <= 99);
	for (p=-2; p<n+2; p += (n > 600) ? n / 300 : 1) { sxsicd_readraw(s, p, raw); sxsi_read(2, p, buf, 4096); sxsicd_findtrk(s, (UINT32)p); }
	(void)k;
}
static void cues(void) {
	static const char *w[] = {"FILE ", "\"t.bin\" ", "t.bin ", "BINARY\n", "WAVE\n", "MOTOROLA\n", "TRACK ", "01 ", "99 ", "-1 ", "AUDIO\n", "MODE1/2352\n",
		"MODE1/2048\n", "MODE2/2336\n", "CDG\n", "INDEX ", "00 ", "00:00:00\n", "00:02:00\n", "00:01:00\n", "99999999:99:99\n", "PREGAP ", "POSTGAP ", "57266230:00:00\n",
		"\n", "\"", "\xef\xbb\xbf", "REM x\n", "::", "\t", "FILE \"\" BINARY\n", "FILE\n", "FILE \"\n", "FILE t.wav WAVE\nTRACK 1 AUDIO\nINDEX 1 0:0:0\n",
		"FILE t.bin BINARY\nTRACK 1 MODE1/2352\nINDEX 1 0:0:0\n", "TRACK 2 AUDIO\nINDEX 1 0:3:0\n", "TRACK 3 AUDIO\nINDEX 0 0:4:0\nINDEX 1 0:5:0\n"};
	int i, j, n, ok = 0; FILE *f; UINT8 wav[300];
	for (i=0; i<3000; i++) {
		f = fopen("f.cue", "wb"); n = 1 + rnd() % 12;
		if (i & 1) fprintf(f, "FILE t.bin BINARY\nTRACK 1 MODE1/2352\nINDEX 1 0:0:0\n");
		for (j=0; j<n; j++) fputs(w[rnd() % NELEMENTS(w)], f);
		if (!(i & 63)) for (j=0; j<9000; j++) fputc('A' + rnd() % 20, f);
		fclose(f);
		memcpy(wav, "RIFF\0\0\0\0WAVEfmt \x10\0\0\0\1\0\2\0\x44\xac\0\0\x10\xb1\2\0\4\0\x10\0data\xff\xff\xff\xff", 44); memset(wav + 44, 1, 256);
		for (j=rnd() % 4; j; j--) wav[12 + rnd() % 32] = rnd();
		f = fopen("t.wav", "wb"); fwrite(wav, 1, rnd() % 300, f); fclose(f);
		sxsi_devclose(2);
		if (sxsi_devopen(2, "f.cue") == SUCCESS) { ok++; readall(); }
	}
	printf("%d usable cue sheets; ", ok);
}
int main(void) {
	int i, j, n, data = 0; UINT8 c[12];
	static const UINT8 ops[] = {0,3,0x12,0x1b,0x1e,0x25,0x28,0x2b,0x42,0x43,0x45,0x46,0x47,0x4b,0x4e,0x55,0x5a,0xa5,0xa8,0xb9,0xbd,0xbe,0xff};
	unlink("t.bin"); makecd(); chmod("t.bin", 0444); boot("t.cue", 22050);	/* a write-protected image */
	CHECK(sxsi_getfilename(2));
	for (i=0; i<60000; i++) {
		iocore_out8(0x432, 1); iocore_out8(0x64c, 0xa0);
		iocore_out8(0x648, rnd()); iocore_out8(0x64a, rnd() & 15);
		iocore_out8(0x64e, (rnd() & 15) ? 0xa0 : rnd());
		for (j=0; j<12; j++) c[j] = (rnd() & 3) ? rnd() % 6 : rnd();
		c[0] = ops[rnd() % sizeof(ops)];
		if (i & 1) { c[2] = c[3] = c[6] = c[7] = 0; c[4] = rnd() & 1; }	/* a possible sector */
		for (j=0; j<12; j+=2) iocore_out16(0x640, c[j] | (c[j + 1] << 8));
		n = rnd() % 4000;
		for (j=0; j<n && (iocore_inp8(0x64e) & 8); j++) {
			if (iocore_inp8(0x644) & 2) { iocore_inp16(0x640); data++; } else iocore_out16(0x640, rnd());
			if (j == 700 && !(rnd() & 31)) diskdrv_setcd(NULL);
		}
		if (!(i & 15)) diskdrv_setcd("t.cue");
		if (!(i & 255)) pccore_exec(FALSE);
		if (!(i & 1023)) { iocore_out8(0x74c, 4); iocore_out8(0x74c, 0); }
	}
	printf("%d data words; ", data); CHECK(data > 100000);
	cues();
	pccore_term();
	return 0;
}
