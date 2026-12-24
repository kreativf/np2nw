/* checks the scaling of sdl/x11disp.c without an X server, for many window sizes:
 *   gcc -O2 -msse2 -o x11scale tests/x11scale.c $(sdl-config --cflags --libs) -lXext -lX11 && ./x11scale
 * - redrawing only the changed lines gives the same picture as redrawing everything
 * - smooth scaling stays within 4/255 of a floating point version (two positions rounded to 1/256,
 *   two truncated mixes: at most 1 each), 1:1 is exact
 * - nothing is written outside the lines reported as changed
 * - a click on the middle of any emulated pixel is reported as that pixel */
#include "../sdl/x11disp.c"
#include <math.h>

static uint16_t src[480 * 640];
static uint32_t *buf, *ref;

static double chan(uint32_t p, int c) { return (p >> (c * 8)) & 255; }

static double want(int px, int py, int c) {	/* bilinear, pixel centres */
	double fx = (px + .5) * x.w / x.dw - .5, fy = (py + .5) * x.srch / x.dh - .5, u, v;
	int ax, ay, bx, by;
	if (fx < 0) fx = 0;
	if (fy < 0) fy = 0;
	if (fx > x.w - 1) fx = x.w - 1;
	if (fy > x.srch - 1) fy = x.srch - 1;
	ax = (int)fx; ay = (int)fy; u = fx - ax; v = fy - ay;
	bx = ax + (ax < x.w - 1); by = ay + (ay < x.srch - 1);
#define P(X, Y) chan(to32(src[(Y) * 640 + (X)]), c)
	return (P(ax, ay) * (1 - u) + P(bx, ay) * u) * (1 - v) + (P(ax, by) * (1 - u) + P(bx, by) * u) * v;
}

int main(void) {
	static const int size[][2] = {{640,400},{640,480},{800,480},{800,600},{960,600},{1024,600},{1024,768},{1280,720},
								{1280,800},{1366,768},{1440,900},{1680,1050},{1920,1080},{1920,1200},{500,300}};
	static XImage im;
	int n, h, m, bad = 0;

	srand(1);
	x.w = 640; x.h = 480; x.img = &im;
	for (n=0; n<(int)(sizeof(size) / sizeof(size[0])); n++) for (h=400; h<=480; h+=80) for (m=0; m<3; m++) {
		int i, k, y, d0, d1, partial = 0, outside = 0, mouse = 0, fast;
		double worst = 0;
		x.srch = h; x.pw = size[n][0]; x.ph = size[n][1]; x.mode = m;
		picture_size();
		fast = (x.dw * 2 == x.w * 3) && (x.dh * 2 == h * 3);
		im.bytes_per_line = x.dw * 4;
		buf = (uint32_t *)calloc(x.dw * x.dh, 4); ref = (uint32_t *)calloc(x.dw * x.dh, 4);
		x.xmap = (uint16_t *)malloc(x.dw * 2); x.xfrac = (unsigned char *)malloc(x.dw);
		column_map();
		for (i=0; i<640*480; i++) src[i] = rand() ^ (rand() << 5);
		im.data = (char *)buf;
		scale((char *)src, 1280, 0, h, &d0, &d1);
		if ((d0 != 0) || (d1 != x.dh)) outside++;
		if (!fast) for (y=0; y<x.dh; y+=7) for (i=0; i<x.dw; i++) for (k=0; k<3; k++) {
			double e = 0;
			if (m == KMSDISP_SMOOTH) e = fabs(chan(buf[y * x.dw + i], k) - want(i, y, k));
			else if (m == KMSDISP_UNSCALED) e = (buf[y * x.dw + i] != to32(src[y * 640 + i])) ? 255 : 0;
			if (e > worst) worst = e;
		}
		for (y=0; y<h; y++) for (i=0; i<640; i++) {
			int mx = x.ox + (2 * i + 1) * x.dw / (2 * 640), my = x.oy + (2 * y + 1) * x.dh / (2 * h);
			window_to_picture(&mx, &my);
			if ((mx != i) || (my != y)) mouse++;
		}
		for (k=0; k<60; k++) {		/* change some lines, redraw only those */
			int a = rand() % h, b = a + 1 + rand() % ((k & 1) ? 3 : 40);
			if (b > h) b = h;
			for (i=a*640; i<b*640; i++) src[i] = rand() ^ (rand() << 5);
			memcpy(ref, buf, x.dw * x.dh * 4);
			im.data = (char *)buf; scale((char *)src, 1280, a, b, &d0, &d1);
			if (memcmp(ref, buf, d0 * x.dw * 4) || memcmp(ref + d1 * x.dw, buf + d1 * x.dw, (x.dh - d1) * x.dw * 4)) outside++;
			im.data = (char *)ref; scale((char *)src, 1280, 0, h, &d0, &d1);
			if (memcmp(ref, buf, x.dw * x.dh * 4)) partial++;
		}
		if ((partial) || (outside) || (mouse) || (worst > 4)) {
			printf("FAIL window %dx%d lines %d mode %d picture %dx%d: %d wrong partial redraws, %d outside, %d wrong mouse positions, error %.1f\n",
					x.pw, x.ph, h, m, x.dw, x.dh, partial, outside, mouse, worst);
			bad++;
		}
		else if (m == 0) printf("ok   window %dx%d lines %d: picture %dx%d%s, error %.1f\n", x.pw, x.ph, h, x.dw, x.dh, fast ? " (fast 1.5x)" : "", worst);
		free(buf); free(ref); free(x.xmap); free(x.xfrac);
	}
	return bad != 0;
}
