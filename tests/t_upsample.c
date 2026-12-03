/* 11025/22050 Hz -> 44100 Hz: right length, values and no jumps between two calls */
#include "../sdl/soundmng.c"
#define CHECK(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
int main(void) {
	static SINT16 in[2000], out[2][8004], a[8004]; int m, i, c; SINT16 l[2];
	for (i=0; i<2000; i++) in[i] = (SINT16)((i & 1) ? -32768 + i * 30 : 32767 - i * 30);
	for (m=1; m<=4; m*=2) {
		l[0] = l[1] = 0; memset(out, 0x77, sizeof(out)); memset(a, 0x77, sizeof(a));
		if (m == 1) continue;
		upsample(out[0], in, 1000, m, l);
		CHECK(out[0][2000 * m] == 0x7777);
		for (i=0; i<1000; i++) for (c=0; c<2; c++) {
			int prev = i ? in[(i - 1) * 2 + c] : 0, cur = in[i * 2 + c], j;
			for (j=1; j<=m; j++) CHECK(abs(out[0][(i * m + j - 1) * 2 + c] - (prev + (cur - prev) * j / m)) <= 1);
		}
		l[0] = l[1] = 0;
		upsample(a, in, 300, m, l); upsample(a + 600 * m, in + 600, 700, m, l);
		CHECK(!memcmp(a, out[0], 4000 * m));
	}
	return 0;
}
