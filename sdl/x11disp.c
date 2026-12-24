/* x11disp.c - direct X11 presentation for np2nw (takes the place of kmsdisp.c on a desktop PC).
 *
 * SDL_Flip goes through sdl12-compat and SDL2: the whole frame is converted, scaled and copied,
 * about 30 ms per frame on an Atom N270, more than twice a PC-98 frame (17.7 ms).  Here only the
 * changed lines are scaled, straight from the emulator's RGB565 into shared memory, and put into
 * the window.  1.5x (640x400 on a 1024x600 or 960x600 screen) has its own SSE2 code.
 * XRender is not used for the scaling: on the GMA 950 the X server does it on the CPU, slowly.
 * SDL still owns the (full screen) window and all input: the picture is drawn in a child window
 * that selects no input events.
 *
 * NP2_X11=0 turns this off (SDL_Flip again); NP2_KMS_SCALE=smooth|sharp|none picks the scaling. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include <SDL.h>
#include <SDL_syswm.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/extensions/XShm.h>
#ifdef __SSE2__
#include <emmintrin.h>
#endif
#include "kmsdisp.h"
#include "x11disp.h"

#define MAXLINES 480
#define MAXW 640

static struct {
	Display *dpy;
	Window parent, win;
	GC gc;
	Visual *visual;
	XImage *img;
	XShmSegmentInfo shm;
	int attached;
	int w, h, srch;		/* surface size; lines shown (400 or 480) */
	int pw, ph;		/* size of the SDL window */
	int dw, dh, ox, oy;	/* size and place of the picture in it, black around */
	int mode, busy, full;
	unsigned flips;
	uint16_t *xmap;		/* other scales: source column and weight of the next one */
	unsigned char *xfrac;
	unsigned char dirty[MAXLINES];
} x;

static int x_failed;
static int on_error(Display *d, XErrorEvent *e) { (void)d; (void)e; x_failed = 1; return 0; }

static void free_image(void) {
	if (x.attached) { XShmDetach(x.dpy, &x.shm); XSync(x.dpy, False); x.attached = 0; }
	if (x.img) { x.img->data = NULL; XDestroyImage(x.img); x.img = NULL; }
	if (x.shm.shmaddr) { shmdt(x.shm.shmaddr); x.shm.shmaddr = NULL; }
	free(x.xmap); free(x.xfrac); x.xmap = NULL; x.xfrac = NULL;
	x.busy = 0;
}

/* the picture's size and place in the SDL window */
static void picture_size(void) {
	if ((x.mode == KMSDISP_UNSCALED) || (x.pw < x.w) || (x.ph < x.srch)) { x.dw = x.w; x.dh = x.srch; }
	else if (x.pw * x.srch <= x.ph * x.w) { x.dw = x.pw; x.dh = x.pw * x.srch / x.w; }
	else { x.dh = x.ph; x.dw = x.ph * x.w / x.srch; }
	/* a slightly wider or taller screen: use the fast and even 1.5x */
	if ((x.dw >= x.w * 3 / 2) && (x.dw < x.w * 3 / 2 + 80) && (x.dh >= x.srch * 3 / 2)) { x.dw = x.w * 3 / 2; x.dh = x.srch * 3 / 2; }
	x.ox = (x.pw - x.dw) / 2; x.oy = (x.ph - x.dh) / 2;
}

/* position in the SDL window -> emulated pixel; on the black border: the nearest one */
static void window_to_picture(int *px, int *py) {
	int mx = *px - x.ox, my = *py - x.oy;

	if (mx < 0) mx = 0;
	if (mx > x.dw - 1) mx = x.dw - 1;
	if (my < 0) my = 0;
	if (my > x.dh - 1) my = x.dh - 1;
	*px = (2 * mx + 1) * x.w / (2 * x.dw); *py = (2 * my + 1) * x.srch / (2 * x.dh);	/* pixel centres */
}

static void column_map(void) {
	int i;

	for (i=0; i<x.dw; i++) {
		int p = (int)(((2 * i + 1) * (int64_t)x.w * 128) / x.dw) - 128;	/* centre of pixel i, 1/256 */
		if (p < 0) p = 0;
		if (p > (x.w - 1) * 256) p = (x.w - 1) * 256;
		if (x.mode == KMSDISP_SHARP) p = (p + 128) & ~255;
		x.xmap[i] = p >> 8; x.xfrac[i] = p & 255;
	}
}

/* fits the picture into the SDL window and makes a shared image of its size; 0 = failed */
static int layout(void) {
	XWindowChanges c;
	XErrorHandler old;

	free_image();
	picture_size();
	c.x = 0; c.y = 0; c.width = x.pw; c.height = x.ph; c.stack_mode = Above;
	XConfigureWindow(x.dpy, x.win, CWX | CWY | CWWidth | CWHeight | CWStackMode, &c);
	XClearWindow(x.dpy, x.win);
	x.full = 1;

	x.xmap = (uint16_t *)malloc(x.dw * sizeof(uint16_t));
	x.xfrac = (unsigned char *)malloc(x.dw);
	x.img = XShmCreateImage(x.dpy, x.visual, 24, ZPixmap, NULL, &x.shm, x.dw, x.dh);
	if ((x.xmap == NULL) || (x.xfrac == NULL) || (x.img == NULL) || (x.img->bits_per_pixel != 32)) return 0;
	column_map();
	x.shm.shmid = shmget(IPC_PRIVATE, x.img->bytes_per_line * x.dh, IPC_CREAT | 0600);
	if (x.shm.shmid < 0) return 0;
	x.shm.shmaddr = x.img->data = (char *)shmat(x.shm.shmid, NULL, 0);
	if (x.shm.shmaddr == (char *)-1) {
		x.shm.shmaddr = x.img->data = NULL;
		shmctl(x.shm.shmid, IPC_RMID, NULL);
		return 0;
	}
	x.shm.readOnly = True;
	XSync(x.dpy, False);
	x_failed = 0;
	old = XSetErrorHandler(on_error);
	x.attached = XShmAttach(x.dpy, &x.shm);
	XSync(x.dpy, False);
	XSetErrorHandler(old);
	shmctl(x.shm.shmid, IPC_RMID, NULL);		/* goes away with the last user */
	if (x_failed) x.attached = 0;
	return x.attached;
}

void kmsdisp_close(void) {
	XErrorHandler old;

	if (x.dpy == NULL) return;
	old = XSetErrorHandler(on_error);	/* SDL may have destroyed the window already */
	free_image();
	if (x.win) XDestroyWindow(x.dpy, x.win);
	XSync(x.dpy, False);
	XSetErrorHandler(old);
	XCloseDisplay(x.dpy);
	memset(&x, 0, sizeof(x));
}

int x11disp_open(int width, int height, int bpp) {
	SDL_SysWMinfo wm;
	XWindowAttributes wa;
	XSetWindowAttributes sa;
	const char *e;

	if (((e = getenv("NP2_X11")) != NULL) && (e[0] == '0')) return 1;
	SDL_VERSION(&wm.version);
	if ((bpp != 16) || (width > MAXW) || (height > MAXLINES) || (SDL_GetWMInfo(&wm) <= 0) || (wm.subsystem != SDL_SYSWM_X11)) return 1;
	memset(&x, 0, sizeof(x));
	if ((x.dpy = XOpenDisplay(NULL)) == NULL) return 1;
	x.parent = wm.info.x11.window;
	x.w = width; x.h = height; x.srch = (height > 400) ? 400 : height;
	x.mode = KMSDISP_SMOOTH;
	if ((e = getenv("NP2_KMS_SCALE")) != NULL) {
		if (!strcmp(e, "sharp")) x.mode = KMSDISP_SHARP;
		else if ((!strcmp(e, "none")) || (!strcmp(e, "1"))) x.mode = KMSDISP_UNSCALED;
	}
	XSelectInput(x.dpy, x.parent, StructureNotifyMask);	/* first, so that no size change is missed */
	if ((!XShmQueryExtension(x.dpy)) || (!XGetWindowAttributes(x.dpy, x.parent, &wa)) || (wa.depth != 24) ||
		(wa.visual->red_mask != 0xff0000) || (wa.visual->green_mask != 0xff00) || (wa.visual->blue_mask != 0xff)) goto fail;
	x.visual = wa.visual; x.pw = wa.width; x.ph = wa.height;
	sa.background_pixel = 0; sa.border_pixel = 0; sa.colormap = wa.colormap; sa.event_mask = ExposureMask;
	x.win = XCreateWindow(x.dpy, x.parent, 0, 0, width, height, 0, wa.depth, InputOutput, wa.visual,
							CWBackPixel | CWBorderPixel | CWColormap | CWEventMask, &sa);
	x.gc = XCreateGC(x.dpy, x.win, 0, NULL);
	if (!layout()) goto fail;
	XMapWindow(x.dpy, x.win);
	XSync(x.dpy, False);
	return 0;

fail:
	fprintf(stderr, "X11: direct display not available, using SDL\n");
	kmsdisp_close();
	return 1;
}

int kmsdisp_open(int srcw, int srch, int scale) { (void)srcw; (void)srch; (void)scale; return 1; }
void x11disp_mouse(int *mx, int *my) {
	Window root, child;
	int rx, ry, px, py;
	unsigned mask;

	if ((x.dpy == NULL) || (!XQueryPointer(x.dpy, x.win, &root, &child, &rx, &ry, &px, &py, &mask))) return;
	window_to_picture(&px, &py);
	*mx = px; *my = py;
}

int kmsdisp_active(void) { return x.dpy != NULL; }
double kmsdisp_scale(void) { return x.dw ? (double)x.dw / x.w : 1.0; }
unsigned kmsdisp_flips(void) { return x.flips; }

void kmsdisp_setheight(int srch) {
	if ((x.dpy == NULL) || (srch > x.h) || (srch == x.srch)) return;
	x.srch = srch;
	if (!layout()) kmsdisp_close();
}

void kmsdisp_dirty(int y0, int y1) {
	if (y0 < 0) y0 = 0;
	if (y1 > MAXLINES) y1 = MAXLINES;
	if (y0 < y1) memset(x.dirty + y0, 1, y1 - y0);
}

void kmsdisp_dirtylines(const unsigned char *dirty, int lines, int step) {
	int y;
	if (lines * step > MAXLINES) lines = MAXLINES / step;
	if (step == 2) {
		for (y=0; y<lines; y++) if (dirty[y]) x.dirty[y * 2] = x.dirty[y * 2 + 1] = 1;
	}
	else {
		for (y=0; y<lines; y++) if (dirty[y]) x.dirty[y] = 1;
	}
}

/* ---- scaling ---- */

static inline uint32_t to32(unsigned p) {
	unsigned r = p >> 11, g = (p >> 5) & 63, b = p & 31;
	return (((r << 3) | (r >> 2)) << 16) | (((g << 2) | (g >> 4)) << 8) | ((b << 3) | (b >> 2));
}

static inline uint32_t avg32(uint32_t a, uint32_t b) {		/* rounds up, like pavgb */
	return (a | b) - (((a ^ b) >> 1) & 0x7f7f7f7f);
}

/* one line, 1.5 times as wide: A B -> A (A+B)/2 B   (sharp: A A B) */
static void line15(uint32_t *d, const uint16_t *s, int w, int sharp) {
	int i = 0;
#ifdef __SSE2__
	const __m128i mr = _mm_set1_epi16((short)0xf800), mg = _mm_set1_epi16(0x07e0), mb = _mm_set1_epi16(0x001f);
	const __m128i lo3 = _mm_set1_epi16(0x0007), lo2 = _mm_set1_epi16(0x0003);
	for (; i + 8 <= w; i += 8, d += 12) {
		__m128i p = _mm_loadu_si128((const __m128i *)(s + i));
		__m128i r = _mm_srli_epi16(_mm_and_si128(p, mr), 8), g = _mm_srli_epi16(_mm_and_si128(p, mg), 3), b = _mm_slli_epi16(_mm_and_si128(p, mb), 3);
		__m128i gb, q[2];
		int k;
		r = _mm_or_si128(r, _mm_and_si128(_mm_srli_epi16(r, 5), lo3));
		g = _mm_or_si128(g, _mm_and_si128(_mm_srli_epi16(g, 6), lo2));
		b = _mm_or_si128(b, _mm_and_si128(_mm_srli_epi16(b, 5), lo3));
		gb = _mm_or_si128(b, _mm_slli_epi16(g, 8));
		q[0] = _mm_unpacklo_epi16(gb, r); q[1] = _mm_unpackhi_epi16(gb, r);
		for (k=0; k<2; k++) {			/* A B C D -> A m B, C n D */
			__m128i v = q[k];
			__m128i a = _mm_shuffle_epi32(v, _MM_SHUFFLE(2, 2, 0, 0));	/* A A C C */
			__m128i c = _mm_shuffle_epi32(v, _MM_SHUFFLE(3, 3, 1, 1));	/* B B D D */
			__m128i m = sharp ? a : _mm_avg_epu8(a, c);			/* m m n n */
			__m128i am = _mm_unpacklo_epi32(v, m);				/* A m B m */
			__m128i nd = _mm_unpackhi_epi32(m, v);				/* n C n D */
			_mm_storel_epi64((__m128i *)(d + k * 6), am);			/* A m */
			_mm_storel_epi64((__m128i *)(d + k * 6 + 2), _mm_shuffle_epi32(v, _MM_SHUFFLE(3, 3, 2, 1)));	/* B C */
			_mm_storel_epi64((__m128i *)(d + k * 6 + 4), _mm_srli_si128(nd, 8));	/* n D */
		}
	}
#endif
	for (; i + 2 <= w; i += 2, d += 3) {
		uint32_t a = to32(s[i]), b = to32(s[i + 1]);
		d[0] = a; d[1] = sharp ? a : avg32(a, b); d[2] = b;
	}
}

static void avgline(uint32_t *d, const uint32_t *a, const uint32_t *b, int n) {
	int i = 0;
#ifdef __SSE2__
	for (; i + 4 <= n; i += 4)
		_mm_storeu_si128((__m128i *)(d + i), _mm_avg_epu8(_mm_loadu_si128((const __m128i *)(a + i)), _mm_loadu_si128((const __m128i *)(b + i))));
#endif
	for (; i < n; i++) d[i] = avg32(a[i], b[i]);
}

static inline uint32_t mix32(uint32_t a, uint32_t b, unsigned f) {	/* f/256 of b */
	uint32_t rb = (((a & 0xff00ff) * (256 - f) + (b & 0xff00ff) * f) >> 8) & 0xff00ff;
	uint32_t g = (((a & 0xff00) * (256 - f) + (b & 0xff00) * f) >> 8) & 0xff00;
	return rb | g;
}

#define SRC(y) ((const uint16_t *)(src + (y) * pitch))
#define DST(y) ((uint32_t *)(x.img->data + (y) * x.img->bytes_per_line))

/* scale the changed surface lines y0..y1-1; returns the lines of the image that changed */
static void scale(const char *src, int pitch, int y0, int y1, int *d0, int *d1) {
	int y, i;

	if ((x.dw * 2 == x.w * 3) && (x.dh * 2 == x.srch * 3)) {
		y0 &= ~1; y1 = (y1 + 1) & ~1;
		if (y1 > x.srch) y1 = x.srch;
		*d0 = y0 / 2 * 3; *d1 = y1 / 2 * 3;
		for (y=y0; y<y1; y+=2) {
			int d = y / 2 * 3, sharp = (x.mode == KMSDISP_SHARP);
			line15(DST(d), SRC(y), x.w, sharp);
			line15(DST(d + 2), SRC(y + 1), x.w, sharp);
			if (sharp) memcpy(DST(d + 1), DST(d), x.dw * 4);
			else avgline(DST(d + 1), DST(d), DST(d + 2), x.dw);
		}
		return;
	}
	if ((x.dw == x.w) && (x.dh == x.srch)) {
		*d0 = y0; *d1 = y1;
		for (y=y0; y<y1; y++) for (i=0; i<x.w; i++) DST(y)[i] = to32(SRC(y)[i]);
		return;
	}
	*d0 = (y0 - 1) * x.dh / x.srch - 1; *d1 = (y1 + 1) * x.dh / x.srch + 2;
	if (*d0 < 0) *d0 = 0;
	if (*d1 > x.dh) *d1 = x.dh;
	for (y=*d0; y<*d1; y++) {
		int p = (int)(((2 * y + 1) * (int64_t)x.srch * 128) / x.dh) - 128, f;
		const uint16_t *a, *b;
		uint32_t *d = DST(y);
		if (p < 0) p = 0;
		if (p > (x.srch - 1) * 256) p = (x.srch - 1) * 256;
		if (x.mode == KMSDISP_SHARP) p = (p + 128) & ~255;
		f = p & 255; a = SRC(p >> 8); b = f ? SRC((p >> 8) + 1) : a;
		for (i=0; i<x.dw; i++) {
			int s = x.xmap[i], n = s + (x.xfrac[i] != 0);
			uint32_t t = mix32(to32(a[s]), to32(a[n]), x.xfrac[i]);
			d[i] = f ? mix32(t, mix32(to32(b[s]), to32(b[n]), x.xfrac[i]), f) : t;
		}
	}
}

void kmsdisp_present(const void *pixels, int pitch) {
	XEvent ev;
	int y, y0, y1, d0, d1, any = 0;

	if (x.dpy == NULL) return;
	if (x.busy) {			/* the server must be done with the shared memory */
		XSync(x.dpy, False);
		x.busy = 0;
	}
	while (XEventsQueued(x.dpy, QueuedAfterReading)) {
		XNextEvent(x.dpy, &ev);
		if (ev.type == Expose) x.full = 1;
		else if ((ev.type == ConfigureNotify) && (ev.xconfigure.window == x.parent) &&
				((ev.xconfigure.width != x.pw) || (ev.xconfigure.height != x.ph))) {
			x.pw = ev.xconfigure.width; x.ph = ev.xconfigure.height;
			if (!layout()) {
				kmsdisp_close();	/* scrnmng.c goes on with SDL_Flip */
				return;
			}
		}
	}
	if (x.full) memset(x.dirty, 1, x.srch);
	for (y=0; y<x.srch; ) {
		if (!x.dirty[y]) { y++; continue; }
		y0 = y; y1 = y + 1;	/* join runs of changed lines with small gaps between them */
		for (y++; (y < x.srch) && (y < y1 + 8); y++) if (x.dirty[y]) y1 = y + 1;
		y = y1;
		scale((const char *)pixels, pitch, y0, y1, &d0, &d1);
		XShmPutImage(x.dpy, x.win, x.gc, x.img, 0, d0, x.ox, x.oy + d0, x.dw, d1 - d0, False);
		any = 1;
	}
	if (any) {
		XFlush(x.dpy);
		x.busy = 1;
		x.flips++;
		memset(x.dirty, 0, sizeof(x.dirty));
		x.full = 0;
	}
}
