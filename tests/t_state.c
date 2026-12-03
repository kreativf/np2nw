/* damaged save states: events, IDE, disks and 86 PCM sections */
#include "boot.h"
static UINT8 *st; static long len;
static UINT8 *sec(const char *n, UINT32 *size) {
	long p = 48;
	while (p < len) { UINT32 l = *(UINT32 *)(st + p + 12); if (!strncmp((char *)st + p, n, 10)) { *size = l; return st + p + 16; } p += 16 + ((l + 15) & ~15); }
	printf("no section %s\n", n); exit(1);
}
static void put(void) { FILE *f = fopen("s2.sav", "wb"); fwrite(st, 1, len, f); fclose(f); }
int main(void) {
	FILE *f; UINT8 *p, *org; UINT32 l; int i, j, k; static const char *names[] = {"EVENT", "IDE", "FMBOARD"};
	makecd(); boot("t.cue", 0);
	for (i=0; i<30; i++) pccore_exec(FALSE);
	CHECK(statsave_save("s.sav") == 0);
	f = fopen("s.sav", "rb"); fseek(f, 0, SEEK_END); len = ftell(f); rewind(f); st = malloc(len); org = malloc(len); fread(st, 1, len, f); fclose(f); memcpy(org, st, len);
	CHECK(statsave_load("s.sav") == 0);
	p = sec("EVENT", &l); *(UINT32 *)p = 100000; put();
	statsave_load("s2.sav"); memcpy(st, org, len);
	for (k=0; k<3; k++) {
		for (i=0; i<60; i++) {
			memcpy(st, org, len); p = sec(names[k], &l);
			/* the events' code addresses are ids; only numbers are changed here */
			for (j=0; j<40; j++) p[(k == 0) ? rnd() % 8 : (k == 2) ? l - 1 - rnd() % (65536 + 48) : rnd() % l] = rnd();
			put(); statsave_load("s2.sav");
			iocore_out8(0x432, rnd() & 1);
			for (j=0; j<5000; j++) { iocore_inp16(0x640); iocore_out16(0x640, 0); iocore_out8(0xa46c, j); }
		}
	}
	memcpy(st, org, len); put();
	CHECK(statsave_load("s2.sav") == 0);
	for (i=0; i<10; i++) pccore_exec(FALSE);
	pccore_term();
	return 0;
}
