/*
 * kmsdisp.c - direct DRM/KMS presentation for the Linux console (NetWalker)
 *
 * Without X, SDL 1.2 runs as sdl12-compat on SDL2's kmsdrm driver. There every
 * SDL_Flip converts the whole 640x400 RGB565 surface to ARGB8888 in software,
 * uploads it as a GLES texture and lets the GPU scale it: ~17 ms of CPU per
 * frame on the i.MX515. This module instead scales the surface with NEON
 * straight into RGB565 dumb buffers (the panel's native format) and page-flips
 * them. Only the source lines that changed since a buffer was last written are
 * redrawn into it.
 *
 * Three buffers: one on screen, one with a page flip pending, one to draw into.
 * Flips are never waited for: a helper thread handles the flip-done events and
 * issues the next queued flip, so the emulation thread never blocks on vblank.
 * If a newer frame is ready before the queued one reached the screen, the
 * queued buffer is simply redrawn (the panel refreshes at ~51 Hz, the PC-98 at
 * 56.4 Hz, so some frames are never shown, as with any vsynced display).
 *
 * Input stays with SDL (scrnmng.c switches SDL to its "evdev" video driver,
 * which reads keyboard and mouse like kmsdrm does but leaves the display alone).
 */

#include	<stdio.h>
#include	<stdlib.h>
#include	<string.h>
#include	<errno.h>
#include	<fcntl.h>
#include	<poll.h>
#include	<pthread.h>
#include	<unistd.h>
#include	<sys/mman.h>
#include	<xf86drm.h>
#include	<xf86drmMode.h>
#include	<drm_fourcc.h>
#if defined(__ARM_NEON) || defined(__ARM_NEON__)
#include	<arm_neon.h>
#endif
#include	"kmsdisp.h"

#define	KMS_NBUF	3
#define	KMS_MAXH	480

typedef struct {
	uint32_t	handle;
	uint32_t	fb;
	uint32_t	pitch;		/* bytes */
	uint32_t	size;
	uint8_t		*map;
	uint8_t		dirty[KMS_MAXH];	/* source lines changed since this buffer was drawn */
#if defined(SUPPORT_PC9821)
	int			clear;		/* the picture size changed: clear the borders first */
#endif
} KMSBUF;

static struct {
	int				fd;
	int				stopfd[2];
	uint32_t		crtc;
	uint32_t		conn;
	drmModeModeInfo	mode;
	drmModeCrtc		*saved;
	int				scale;		/* KMSDISP_SMOOTH / SHARP / UNSCALED */
#if defined(SUPPORT_PC9821)
	int				scale400;	/* the same for 400-line screens */
#endif
	int				srcw, srch;
	int				dstx, dsty;	/* top left of the picture on the panel */
	KMSBUF			buf[KMS_NBUF];
	int				anydirty;	/* changes not drawn into any buffer yet */
	/* shared with the flip thread (lock) */
	pthread_mutex_t	lock;
	pthread_t		thread;
	int				thread_ok;
	int				front;		/* on screen */
	int				flipping;	/* page flip pending to this buffer, -1 none */
	int				queued;		/* drawn, waiting for the pending flip, -1 none */
	unsigned		flips;
} kms = { .fd = -1, .stopfd = { -1, -1 } };


/* ---- scalers: two source lines -> three panel lines (1.5x), or 1:1 ---- */

#if defined(__ARM_NEON) || defined(__ARM_NEON__)
/* per-channel floor((a + b) / 2) of RGB565 pixels */
static inline uint16x8_t avg565(uint16x8_t a, uint16x8_t b) {
	return(vaddq_u16(vandq_u16(a, b),
			vshrq_n_u16(vandq_u16(veorq_u16(a, b), vdupq_n_u16(0xf7de)), 1)));
}

/* smooth: columns a b -> a (a+b)/2 b, lines A B -> A (A+B)/2 B
 * (close to the linear filtering SDL's GPU scaler did). w: multiple of 16 */
static void scale15_smooth(uint8_t *d, int dpitch, const uint8_t *s, int spitch, int w) {
	const uint16_t *s0 = (const uint16_t *)s;
	const uint16_t *s1 = (const uint16_t *)(s + spitch);
	uint16_t *d0 = (uint16_t *)d;
	uint16_t *d1 = (uint16_t *)(d + dpitch);
	uint16_t *d2 = (uint16_t *)(d + dpitch * 2);
	int x;

	for (x=0; x<w; x+=16) {
		uint16x8x2_t a = vld2q_u16(s0 + x);
		uint16x8x2_t b = vld2q_u16(s1 + x);
		uint16x8x3_t o0, o1, o2;
		o0.val[0] = a.val[0];
		o0.val[1] = avg565(a.val[0], a.val[1]);
		o0.val[2] = a.val[1];
		o2.val[0] = b.val[0];
		o2.val[1] = avg565(b.val[0], b.val[1]);
		o2.val[2] = b.val[1];
		o1.val[0] = avg565(o0.val[0], o2.val[0]);
		o1.val[1] = avg565(o0.val[1], o2.val[1]);
		o1.val[2] = avg565(o0.val[2], o2.val[2]);
		vst3q_u16(d0, o0);
		vst3q_u16(d1, o1);
		vst3q_u16(d2, o2);
		d0 += 24;
		d1 += 24;
		d2 += 24;
	}
}

/* sharp: nearest neighbour, columns a b -> a a b, lines A B -> A A B */
static void scale15_sharp(uint8_t *d, int dpitch, const uint8_t *s, int spitch, int w) {
	const uint16_t *s0 = (const uint16_t *)s;
	const uint16_t *s1 = (const uint16_t *)(s + spitch);
	uint16_t *d0 = (uint16_t *)d;
	uint16_t *d1 = (uint16_t *)(d + dpitch);
	uint16_t *d2 = (uint16_t *)(d + dpitch * 2);
	int x;

	for (x=0; x<w; x+=16) {
		uint16x8x2_t a = vld2q_u16(s0 + x);
		uint16x8x2_t b = vld2q_u16(s1 + x);
		uint16x8x3_t o0, o2;
		o0.val[0] = a.val[0];
		o0.val[1] = a.val[0];
		o0.val[2] = a.val[1];
		o2.val[0] = b.val[0];
		o2.val[1] = b.val[0];
		o2.val[2] = b.val[1];
		vst3q_u16(d0, o0);
		vst3q_u16(d1, o0);
		vst3q_u16(d2, o2);
		d0 += 24;
		d1 += 24;
		d2 += 24;
	}
}
#else
static inline uint16_t avg565(uint16_t a, uint16_t b) {
	return((a & b) + (((a ^ b) & 0xf7de) >> 1));
}

static void scale15_smooth(uint8_t *d, int dpitch, const uint8_t *s, int spitch, int w) {
	const uint16_t *s0 = (const uint16_t *)s;
	const uint16_t *s1 = (const uint16_t *)(s + spitch);
	uint16_t *d0 = (uint16_t *)d;
	uint16_t *d1 = (uint16_t *)(d + dpitch);
	uint16_t *d2 = (uint16_t *)(d + dpitch * 2);
	int x;

	for (x=0; x<w; x+=2) {
		uint16_t a0 = s0[x], a1 = s0[x+1], am = avg565(a0, a1);
		uint16_t b0 = s1[x], b1 = s1[x+1], bm = avg565(b0, b1);
		d0[0] = a0; d0[1] = am; d0[2] = a1;
		d1[0] = avg565(a0, b0); d1[1] = avg565(am, bm); d1[2] = avg565(a1, b1);
		d2[0] = b0; d2[1] = bm; d2[2] = b1;
		d0 += 3;
		d1 += 3;
		d2 += 3;
	}
}

static void scale15_sharp(uint8_t *d, int dpitch, const uint8_t *s, int spitch, int w) {
	const uint16_t *s0 = (const uint16_t *)s;
	const uint16_t *s1 = (const uint16_t *)(s + spitch);
	uint16_t *d0 = (uint16_t *)d;
	uint16_t *d1 = (uint16_t *)(d + dpitch);
	uint16_t *d2 = (uint16_t *)(d + dpitch * 2);
	int x;

	for (x=0; x<w; x+=2) {
		d0[0] = d0[1] = d1[0] = d1[1] = s0[x];
		d0[2] = d1[2] = s0[x+1];
		d2[0] = d2[1] = s1[x];
		d2[2] = s1[x+1];
		d0 += 3;
		d1 += 3;
		d2 += 3;
	}
}
#endif


/* ---- page flips ---- */

static int issue_flip(int b) {		/* lock held */

	if (drmModePageFlip(kms.fd, kms.crtc, kms.buf[b].fb,
										DRM_MODE_PAGE_FLIP_EVENT, NULL) != 0) {
		return(-1);
	}
	kms.flipping = b;
	kms.flips++;
	return(0);
}

static void flip_done(int fd, unsigned int seq, unsigned int sec,
										unsigned int usec, void *data) {

	(void)fd; (void)seq; (void)sec; (void)usec; (void)data;
	pthread_mutex_lock(&kms.lock);
	if (kms.flipping >= 0) {
		kms.front = kms.flipping;
		kms.flipping = -1;
	}
	if (kms.queued >= 0) {
		int b = kms.queued;
		kms.queued = -1;
		if (issue_flip(b) != 0) {
			kms.queued = b;
		}
	}
	pthread_mutex_unlock(&kms.lock);
}

static void *flip_thread(void *arg) {

	drmEventContext	ev;
	struct pollfd	p[2];

	(void)arg;
	memset(&ev, 0, sizeof(ev));
	ev.version = 2;
	ev.page_flip_handler = flip_done;
	p[0].fd = kms.fd;
	p[0].events = POLLIN;
	p[1].fd = kms.stopfd[0];
	p[1].events = POLLIN;
	while (1) {
		if (poll(p, 2, -1) < 0) {
			if (errno == EINTR) {
				continue;
			}
			break;
		}
		if (p[1].revents) {
			break;
		}
		if (p[0].revents & POLLIN) {
			drmHandleEvent(kms.fd, &ev);
		}
	}
	return(NULL);
}


/* ---- setup ---- */

static int create_buffer(KMSBUF *b, int w, int h) {

	struct drm_mode_create_dumb	cd;
	struct drm_mode_map_dumb	md;
	uint32_t	handles[4] = {0}, pitches[4] = {0}, offsets[4] = {0};

	memset(&cd, 0, sizeof(cd));
	cd.width = w;
	cd.height = h;
	cd.bpp = 16;
	if (drmIoctl(kms.fd, DRM_IOCTL_MODE_CREATE_DUMB, &cd) != 0) {
		return(-1);
	}
	b->handle = cd.handle;
	b->pitch = cd.pitch;
	b->size = (uint32_t)cd.size;
	handles[0] = cd.handle;
	pitches[0] = cd.pitch;
	if (drmModeAddFB2(kms.fd, w, h, DRM_FORMAT_RGB565, handles, pitches,
											offsets, &b->fb, 0) != 0) {
		return(-1);
	}
	memset(&md, 0, sizeof(md));
	md.handle = cd.handle;
	if (drmIoctl(kms.fd, DRM_IOCTL_MODE_MAP_DUMB, &md) != 0) {
		return(-1);
	}
	b->map = (uint8_t *)mmap(NULL, b->size, PROT_READ | PROT_WRITE, MAP_SHARED,
															kms.fd, md.offset);
	if (b->map == MAP_FAILED) {
		b->map = NULL;
		return(-1);
	}
	memset(b->map, 0, b->size);
	memset(b->dirty, 1, sizeof(b->dirty));
	return(0);
}

static void destroy_buffer(KMSBUF *b) {

	struct drm_mode_destroy_dumb	dd;

	if (b->map) {
		munmap(b->map, b->size);
		b->map = NULL;
	}
	if (b->fb) {
		drmModeRmFB(kms.fd, b->fb);
		b->fb = 0;
	}
	if (b->handle) {
		memset(&dd, 0, sizeof(dd));
		dd.handle = b->handle;
		drmIoctl(kms.fd, DRM_IOCTL_MODE_DESTROY_DUMB, &dd);
		b->handle = 0;
	}
}

/* the first connected connector and the CRTC that drives it */
static int find_output(void) {

	drmModeRes			*res;
	drmModeConnector	*con;
	drmModeEncoder		*enc;
	int					i, j, r;

	res = drmModeGetResources(kms.fd);
	if (res == NULL) {
		return(-1);
	}
	r = -1;
	for (i=0; (i<res->count_connectors) && (r < 0); i++) {
		con = drmModeGetConnector(kms.fd, res->connectors[i]);
		if (con == NULL) {
			continue;
		}
		if ((con->connection == DRM_MODE_CONNECTED) && (con->count_modes > 0)) {
			kms.conn = con->connector_id;
			kms.crtc = 0;
			enc = (con->encoder_id) ? drmModeGetEncoder(kms.fd, con->encoder_id) : NULL;
			if (enc) {
				kms.crtc = enc->crtc_id;
				drmModeFreeEncoder(enc);
			}
			for (j=0; (j<con->count_encoders) && (!kms.crtc); j++) {
				enc = drmModeGetEncoder(kms.fd, con->encoders[j]);
				if (enc) {
					int k;
					for (k=0; k<res->count_crtcs; k++) {
						if (enc->possible_crtcs & (1 << k)) {
							kms.crtc = res->crtcs[k];
							break;
						}
					}
					drmModeFreeEncoder(enc);
				}
			}
			kms.saved = (kms.crtc) ? drmModeGetCrtc(kms.fd, kms.crtc) : NULL;
			if ((kms.saved) && (kms.saved->mode_valid)) {
				kms.mode = kms.saved->mode;		/* keep the console's mode */
			}
			else {
				kms.mode = con->modes[0];
				for (j=0; j<con->count_modes; j++) {
					if (con->modes[j].type & DRM_MODE_TYPE_PREFERRED) {
						kms.mode = con->modes[j];
						break;
					}
				}
			}
			if (kms.crtc) {
				r = 0;
			}
		}
		drmModeFreeConnector(con);
	}
	drmModeFreeResources(res);
	return(r);
}

int kmsdisp_open(int srcw, int srch, int scale) {

	const char	*dev;
	int			w, h, dw, dh, i;
	uint64_t	cap;

	if ((srch > KMS_MAXH) || (srcw & 15) || (srch & 1)) {
		return(-1);
	}
	dev = getenv("NP2_KMS_DEVICE");
	if (dev == NULL) {
		dev = "/dev/dri/card0";
	}
	kms.fd = open(dev, O_RDWR | O_CLOEXEC);
	if (kms.fd < 0) {
		return(-1);
	}
	if ((drmGetCap(kms.fd, DRM_CAP_DUMB_BUFFER, &cap) != 0) || (!cap) ||
		(find_output() != 0)) {
		goto kd_err;
	}
	w = kms.mode.hdisplay;
	h = kms.mode.vdisplay;
	if ((scale != KMSDISP_UNSCALED) && (w >= srcw * 3 / 2) && (h >= srch * 3 / 2)) {
		dw = srcw * 3 / 2;
		dh = srch * 3 / 2;
	}
	else if ((w >= srcw) && (h >= srch)) {
		scale = KMSDISP_UNSCALED;
		dw = srcw;
		dh = srch;
	}
	else {
		goto kd_err;
	}
	kms.scale = scale;
#if defined(SUPPORT_PC9821)
	kms.scale400 = scale;
#endif
	kms.srcw = srcw;
	kms.srch = srch;
	kms.dstx = (w - dw) / 2;
	kms.dsty = (h - dh) / 2;
	for (i=0; i<KMS_NBUF; i++) {
		if (create_buffer(&kms.buf[i], w, h) != 0) {
			goto kd_err;
		}
	}
	/* fails unless we are DRM master (no X or other KMS client on this device) */
	if (drmModeSetCrtc(kms.fd, kms.crtc, kms.buf[0].fb, 0, 0, &kms.conn, 1,
															&kms.mode) != 0) {
		goto kd_err;
	}
	kms.front = 0;
	kms.flipping = -1;
	kms.queued = -1;
	kms.anydirty = 1;
	pthread_mutex_init(&kms.lock, NULL);
	if ((pipe(kms.stopfd) != 0) ||
		(pthread_create(&kms.thread, NULL, flip_thread, NULL) != 0)) {
		kmsdisp_close();
		return(-1);
	}
	kms.thread_ok = 1;
	return(0);

kd_err:
	for (i=0; i<KMS_NBUF; i++) {
		destroy_buffer(&kms.buf[i]);
	}
	if (kms.saved) {
		drmModeFreeCrtc(kms.saved);
		kms.saved = NULL;
	}
	close(kms.fd);
	kms.fd = -1;
	return(-1);
}

void kmsdisp_close(void) {

	drmModeCrtc	*c;
	int			i;

	if (kms.fd < 0) {
		return;
	}
	if (kms.thread_ok) {
		if (write(kms.stopfd[1], "q", 1) == 1) {
			pthread_join(kms.thread, NULL);
		}
		kms.thread_ok = 0;
	}
	/* give the screen back to the console */
	c = kms.saved;
	if (c && c->buffer_id) {
		drmModeSetCrtc(kms.fd, c->crtc_id, c->buffer_id, c->x, c->y,
														&kms.conn, 1, &c->mode);
	}
	for (i=0; i<KMS_NBUF; i++) {
		destroy_buffer(&kms.buf[i]);
	}
	if (c) {
		drmModeFreeCrtc(c);
		kms.saved = NULL;
	}
	for (i=0; i<2; i++) {
		if (kms.stopfd[i] >= 0) {
			close(kms.stopfd[i]);
			kms.stopfd[i] = -1;
		}
	}
	close(kms.fd);
	kms.fd = -1;
}

int kmsdisp_active(void) {

	return(kms.fd >= 0);
}

double kmsdisp_scale(void) {

	return((kms.scale == KMSDISP_UNSCALED) ? 1.0 : 1.5);
}

unsigned kmsdisp_flips(void) {

	return(kms.flips);
}


/* ---- 400 / 480 line screens ---- */

#if defined(SUPPORT_PC9821)
/* 480 lines do not fit the panel at 1.5x: they are shown 1:1 */
void kmsdisp_setheight(int srch) {

	int		w, h, i;

	if ((kms.fd < 0) || (srch == kms.srch) || (srch > KMS_MAXH) || (srch & 1) ||
		(srch > kms.mode.vdisplay)) {
		return;
	}
	kms.scale = (srch > 400) ? KMSDISP_UNSCALED : kms.scale400;
	kms.srch = srch;
	w = kms.srcw;
	h = srch;
	if (kms.scale != KMSDISP_UNSCALED) {
		w = w * 3 / 2;
		h = h * 3 / 2;
	}
	kms.dstx = (kms.mode.hdisplay - w) / 2;
	kms.dsty = (kms.mode.vdisplay - h) / 2;
	for (i=0; i<KMS_NBUF; i++) {
		memset(kms.buf[i].dirty, 1, sizeof(kms.buf[i].dirty));
		kms.buf[i].clear = 1;
	}
	kms.anydirty = 1;
}
#endif


/* ---- dirty lines ---- */

void kmsdisp_dirty(int y0, int y1) {

	int		i;

	if (y0 < 0) {
		y0 = 0;
	}
	if (y1 > kms.srch) {
		y1 = kms.srch;
	}
	if (y0 >= y1) {
		return;
	}
	for (i=0; i<KMS_NBUF; i++) {
		memset(kms.buf[i].dirty + y0, 1, y1 - y0);
	}
	kms.anydirty = 1;
}

void kmsdisp_dirtylines(const unsigned char *dirty, int lines, int step) {

	int		y, i, d;

	for (y=0; y<lines; y++) {
		if (dirty[y]) {
			d = y * step;
			if (d >= kms.srch) {
				break;
			}
			for (i=0; i<KMS_NBUF; i++) {
				kms.buf[i].dirty[d] = 1;
				if (step == 2) {
					kms.buf[i].dirty[d + 1] = 1;
				}
			}
			kms.anydirty = 1;
		}
	}
}


/* ---- present ---- */

static void draw(KMSBUF *b, const uint8_t *src, int spitch) {

	uint8_t	*base;
	int		y;

#if defined(SUPPORT_PC9821)
	if (b->clear) {
		memset(b->map, 0, b->size);
		b->clear = 0;
	}
#endif
	base = b->map + kms.dsty * b->pitch + kms.dstx * 2;
	if (kms.scale == KMSDISP_UNSCALED) {
		for (y=0; y<kms.srch; y++) {
			if (b->dirty[y]) {
				memcpy(base + y * b->pitch, src + y * spitch, kms.srcw * 2);
			}
		}
	}
	else {
		for (y=0; y<kms.srch; y+=2) {
			if (b->dirty[y] | b->dirty[y + 1]) {
				uint8_t *d = base + (y / 2) * 3 * b->pitch;
				if (kms.scale == KMSDISP_SHARP) {
					scale15_sharp(d, b->pitch, src + y * spitch, spitch, kms.srcw);
				}
				else {
					scale15_smooth(d, b->pitch, src + y * spitch, spitch, kms.srcw);
				}
			}
		}
	}
	memset(b->dirty, 0, kms.srch);
}

void kmsdisp_present(const void *pixels, int pitch) {

	int		b;

	if ((kms.fd < 0) || (!kms.anydirty)) {
		return;
	}
	pthread_mutex_lock(&kms.lock);
	if (kms.queued >= 0) {
		b = kms.queued;			/* not on screen yet: draw the newer frame there */
		kms.queued = -1;
	}
	else {
		for (b=0; b<KMS_NBUF; b++) {
			if ((b != kms.front) && (b != kms.flipping)) {
				break;
			}
		}
	}
	pthread_mutex_unlock(&kms.lock);

	draw(&kms.buf[b], (const uint8_t *)pixels, pitch);
	kms.anydirty = 0;

	pthread_mutex_lock(&kms.lock);
	if ((kms.flipping >= 0) || (issue_flip(b) != 0)) {
		kms.queued = b;
	}
	pthread_mutex_unlock(&kms.lock);
}
