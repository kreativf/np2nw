#include	<sys/time.h>
#include	"compiler.h"
#include	"kmsdisp.h"
// #include	<sys/time.h>
// #include	<signal.h>
// #include	<unistd.h>
#include	"mousemng.h"
#include	"scrnmng.h"
#include	"scrndraw.h"
#include	"vramhdl.h"
#include	"menubase.h"


/* PC-9821: 640x480 modes. The surface is always 480 lines high; with 400-line
 * modes only the first 400 are used and shown */
#if defined(SUPPORT_PC9821)
#define	SCRN_MAXH	480
#else
#define	SCRN_MAXH	400
#endif

typedef struct {
	BOOL		enable;
	int			width;
	int			height;
	int			bpp;
	SDL_Surface	*surface;
	VRAMHDL		vram;
} SCRNMNG;

typedef struct {
	int		width;
	int		height;
} SCRNSTAT;

static const char app_name[] = "Neko Project II";

static	SCRNMNG		scrnmng;
static	int			scrnmng_kms;	/* presenting through kmsdisp.c, not SDL_Flip */
#if defined(NP2_X11DISP)
#include	"x11disp.h"
static	int			scrnmng_x11;	/* kmsdisp.c is x11disp.c: X11 shows the mouse pointer itself */
#else
#define	scrnmng_x11		0
#endif

int		scrnmng_bench_timing;
double	scrnmng_bench_flip_time;
UINT	scrnmng_bench_flip_count;
static	SCRNSTAT	scrnstat;
static	SCRNSURF	scrnsurf;

typedef struct {
	int		xalign;
	int		yalign;
	int		width;
	int		height;
	int		srcpos;
	int		dstpos;
} DRAWRECT;

static BOOL calcdrawrect(SDL_Surface *surface,
								DRAWRECT *dr, VRAMHDL s, const RECT_T *rt) {

	int		pos;

	dr->xalign = surface->format->BytesPerPixel;
	dr->yalign = surface->pitch;
	dr->srcpos = 0;
	dr->dstpos = 0;
	dr->width = min(scrnmng.width, s->width);
	dr->height = min(scrnmng.height, s->height);
	if (rt) {
		pos = max(rt->left, 0);
		dr->srcpos += pos;
		dr->dstpos += pos * dr->xalign;
		dr->width = min(rt->right, dr->width) - pos;

		pos = max(rt->top, 0);
		dr->srcpos += pos * s->width;
		dr->dstpos += pos * dr->yalign;
		dr->height = min(rt->bottom, dr->height) - pos;
	}
	if ((dr->width <= 0) || (dr->height <= 0)) {
		return(FAILURE);
	}
	return(SUCCESS);
}


void scrnmng_initialize(void) {

	scrnstat.width = 640;
	scrnstat.height = 400;
}

static int screenbpp() {
#if defined(SCREEN_BPP)
	return(SCREEN_BPP);
#else
const SDL_VideoInfo	*vinfo;
	vinfo = SDL_GetVideoInfo();
	if (vinfo == NULL) {
		fprintf(stderr, "Error: SDL_GetVideoInfo: %s\n", SDL_GetError());
		return(0);
	}
	return(vinfo->vfmt->BitsPerPixel);
#endif
}

/* NetWalker: on the Linux console (no X), present through kmsdisp.c (NEON
 * scaling into RGB565 dumb buffers + page flips) instead of SDL_Flip, which
 * costs ~17 ms of CPU per frame in sdl12-compat + SDL2 kmsdrm + GLES.
 * NP2_KMS=0 turns this off, NP2_KMS_SCALE=smooth|sharp|none picks the scaler. */
static int kms_want(void) {

	const char	*e;

	e = getenv("NP2_KMS");
	if ((e) && (e[0] == '0')) {
		return(0);
	}
	if ((getenv("DISPLAY")) || (getenv("WAYLAND_DISPLAY"))) {
		return(0);
	}
	e = getenv("SDL_VIDEODRIVER");
	return((e == NULL) || (!strcmp(e, "kmsdrm")) || (!strcmp(e, "KMSDRM")));
}

static int kms_init(int width, int height) {

	const char	*e;
	int			scale;
	char		speed[32];

	scale = KMSDISP_SMOOTH;
	e = getenv("NP2_KMS_SCALE");
	if (e) {
		if (!strcmp(e, "sharp")) {
			scale = KMSDISP_SHARP;
		}
		else if ((!strcmp(e, "none")) || (!strcmp(e, "1"))) {
			scale = KMSDISP_UNSCALED;
		}
	}
	if (kmsdisp_open(width, height, scale) != 0) {
		fprintf(stderr, "KMS: direct display not available, using SDL\n");
		return(0);
	}
	atexit(kmsdisp_close);
	/* SDL keeps reading keyboard and mouse through evdev, but leaves the
	 * display alone. Mouse motion is scaled like it was by SDL's scaling to
	 * the panel: one panel pixel of movement = 1/scale emulated pixels. */
	setenv("SDL_VIDEODRIVER", "evdev", 1);
	sprintf(speed, "%f", 1.0 / kmsdisp_scale());
	setenv("SDL_MOUSE_NORMAL_SPEED_SCALE", speed, 0);
	setenv("SDL_MOUSE_RELATIVE_SPEED_SCALE", speed, 0);
	return(1);
}

/* present the SDL surface: SDL_Flip, or the changed lines through kmsdisp */
static void present(SDL_Surface *surface) {

#if defined(NP2_X11DISP)
	if ((scrnmng_x11) && (!kmsdisp_active())) {	/* it gave up: SDL_Flip again */
		scrnmng_kms = 0;
		scrnmng_x11 = 0;
	}
#endif
	if (scrnmng_kms) {
		kmsdisp_present(surface->pixels, surface->pitch);
	}
	else {
		SDL_Flip(surface);
	}
}

static void present_dirty(int y0, int y1) {

	if (scrnmng_kms) {
		kmsdisp_dirty(y0, y1);
	}
}

/* called by scrndraw_draw: which surface lines it has redrawn (dirty[y] != 0
 * means line y, or lines 2y and 2y+1 when step is 2) */
void scrnmng_dirtylines(const UINT8 *dirty, int lines, int step) {

	if (scrnmng_kms) {
		kmsdisp_dirtylines(dirty, lines, step);
	}
}

#if defined(NP2_X11DISP)
/* called by SDL for each new event: mouse positions for the menu as x11disp.c shows the picture.
 * A game only gets relative movement, so there the X server is not asked. */
static int x11_eventfilter(const SDL_Event *ev) {

	SDL_Event	*e = (SDL_Event *)ev;
	int			x, y;

	if (e->type == SDL_MOUSEMOTION) {
		if (menuvram) {
			x = e->motion.x;
			y = e->motion.y;
			x11disp_mouse(&x, &y);
			e->motion.x = x;
			e->motion.y = y;
		}
	}
	else if ((e->type == SDL_MOUSEBUTTONDOWN) || (e->type == SDL_MOUSEBUTTONUP)) {
		if ((menuvram) || (e->button.button == SDL_BUTTON_MIDDLE)) {
			x = e->button.x;
			y = e->button.y;
			x11disp_mouse(&x, &y);
			e->button.x = x;
			e->button.y = y;
		}
	}
	return(1);
}
#endif

BOOL scrnmng_create(int width, int height) {

	char			s[256];
	int				bpp;
	SDL_Surface		*surface;
	SDL_PixelFormat	*fmt;
	BOOL			r;

	if (kms_want()) {
		scrnmng_kms = kms_init(width, height);
	}
#if defined(SUPPORT_PC9821)
	height = SCRN_MAXH;
#endif
	if (SDL_InitSubSystem(SDL_INIT_VIDEO | SDL_INIT_TIMER) < 0) {
		fprintf(stderr, "Error: SDL_Init: %s\n", SDL_GetError());
		return(FAILURE);
	}
	SDL_WM_SetCaption(app_name, app_name);

	bpp = screenbpp();
	if (!bpp) {
		return(FAILURE);
	}

	SDL_VideoDriverName(s, sizeof(s));

	/* KMS: SDL only handles input, a window of the emulated screen's size
	 * keeps its mouse coordinates in emulated pixels */
	surface = SDL_SetVideoMode(width, height, bpp, (scrnmng_kms) ? SDL_SWSURFACE :
		    (SDL_HWSURFACE | SDL_ANYFORMAT | SDL_FULLSCREEN));
	if (surface == NULL) {
		fprintf(stderr, "Error: SDL_SetVideoMode: %s\n", SDL_GetError());
		return(FAILURE);
	}

	r = FALSE;
	fmt = surface->format;
#if defined(SUPPORT_8BPP)
	if (fmt->BitsPerPixel == 8) {
		r = TRUE;
	}
#endif
#if defined(SUPPORT_16BPP)
	if ((fmt->BitsPerPixel == 16) && (fmt->Rmask == 0xf800) &&
		(fmt->Gmask == 0x07e0) && (fmt->Bmask == 0x001f)) {
		r = TRUE;
	}
#endif
#if defined(SUPPORT_24BPP)
	if (fmt->BitsPerPixel == 24) {
		r = TRUE;
	}
#endif
#if defined(SUPPORT_32BPP)
	if (fmt->BitsPerPixel == 32) {
		r = TRUE;
	}
#endif
#if defined(SCREEN_BPP)
	if (fmt->BitsPerPixel != SCREEN_BPP) {
		r = FALSE;
	}
#endif
	if ((r) && (scrnmng_kms) && ((surface->w != width) || (surface->h != height) ||
		(fmt->BitsPerPixel != 16) || (surface->pitch & 1))) {
		fprintf(stderr, "Error: KMS: unexpected SDL surface\n");
		r = FALSE;
	}
	if (r) {
		scrnmng.enable = TRUE;
		scrnmng.width = width;
		scrnmng.height = height;
		scrnmng.bpp = fmt->BitsPerPixel;
#if defined(NP2_X11DISP)
		if ((!scrnmng_kms) && (x11disp_open(width, height, fmt->BitsPerPixel) == 0)) {
			scrnmng_kms = 1;
			scrnmng_x11 = 1;
			SDL_SetEventFilter(x11_eventfilter);
		}
#endif
		return(SUCCESS);
	}
	else {
		fprintf(stderr, "Error: Bad screen mode");
		return(FAILURE);
	}
}

void scrnmng_destroy(void) {

	scrnmng.enable = FALSE;
	if (scrnmng_kms) {
		if (scrnmng_bench_timing) {
			printf("NP2_BENCH kms: %u page flips\n", kmsdisp_flips());
		}
		kmsdisp_close();
		scrnmng_kms = 0;
	}
}

RGB16 scrnmng_makepal16(RGB32 pal32) {

	RGB16	ret;

	ret = (pal32.p.r & 0xf8) << 8;
#if defined(SIZE_QVGA)
	ret += (pal32.p.g & 0xfc) << (3 + 16);
#else
	ret += (pal32.p.g & 0xfc) << 3;
#endif
	ret += pal32.p.b >> 3;
	return(ret);
}

void scrnmng_setwidth(int posx, int width) {

	scrnstat.width = width;
}

void scrnmng_setheight(int posy, int height) {

#if defined(SUPPORT_PC9821)
	SDL_Surface	*surface;

	if ((scrnstat.height > 400) != (height > 400)) {
		if (scrnmng_kms) {
			kmsdisp_setheight((height > 400) ? 480 : 400);
		}
		surface = SDL_GetVideoSurface();
		if ((surface != NULL) && (scrnmng.vram == NULL) &&
			(SDL_LockSurface(surface) == 0)) {
			memset(surface->pixels, 0, surface->pitch * surface->h);
			SDL_UnlockSurface(surface);
		}
		scrndraw_changepalette();		/* all lines are redrawn */
	}
#endif
	scrnstat.height = height;
}

const SCRNSURF *scrnmng_surflock(void) {

	SDL_Surface	*surface;

	if (scrnmng.vram == NULL) {
		surface = SDL_GetVideoSurface();
		if (surface == NULL) {
			return(NULL);
		}
		SDL_LockSurface(surface);
		scrnmng.surface = surface;
		scrnsurf.ptr = (BYTE *)surface->pixels;
		scrnsurf.xalign = surface->format->BytesPerPixel;
		scrnsurf.yalign = surface->pitch;
		scrnsurf.bpp = surface->format->BitsPerPixel;
	}
	else {
		scrnsurf.ptr = scrnmng.vram->ptr;
		scrnsurf.xalign = scrnmng.vram->xalign;
		scrnsurf.yalign = scrnmng.vram->yalign;
		scrnsurf.bpp = scrnmng.vram->bpp;
	}
	scrnsurf.width = min(scrnstat.width, 640);
	scrnsurf.height = min(scrnstat.height, SCRN_MAXH);
	scrnsurf.extend = 0;
	return(&scrnsurf);
}

/* NetWalker: the i.MX5 display has no hardware cursor plane, so SDL (KMSDRM)
 * shows no mouse pointer. While the NP2 menu is open, draw a small arrow into
 * the surface just for the flip and restore the pixels afterwards. */
static const char *swcursor_shape[] = {
	"X",
	"XX",
	"X.X",
	"X..X",
	"X...X",
	"X....X",
	"X.....X",
	"X......X",
	"X.......X",
	"X........X",
	"X.....XXXXX",
	"X..X..X",
	"X.X X..X",
	"XX  X..X",
	"X    X..X",
	"     XXXX",
};
#define SWCUR_W	11
#define SWCUR_H	16

static void swcursor_apply(SDL_Surface *surface, int mx, int my, UINT32 *save, int restore) {

	int		x, y, bpp;
	UINT32	black, white;

	bpp = surface->format->BytesPerPixel;
	black = SDL_MapRGB(surface->format, 0, 0, 0);
	white = SDL_MapRGB(surface->format, 255, 255, 255);
	for (y=0; y<SWCUR_H; y++) {
		const char *l = swcursor_shape[y];
		BYTE *row;
		if ((my + y < 0) || (my + y >= surface->h)) continue;
		row = (BYTE *)surface->pixels + (my + y) * surface->pitch;
		for (x=0; l[x]; x++) {
			BYTE *px;
			UINT32 *sv = save + y * SWCUR_W + x;
			UINT32 c = (l[x] == 'X') ? black : white;
			if ((l[x] == ' ') || (mx + x < 0) || (mx + x >= surface->w)) continue;
			px = row + (mx + x) * bpp;
			if (bpp == 2) {
				if (restore) *(UINT16 *)px = (UINT16)*sv;
				else { *sv = *(UINT16 *)px; *(UINT16 *)px = (UINT16)c; }
			}
			else if (bpp == 4) {
				if (restore) *(UINT32 *)px = *sv;
				else { *sv = *(UINT32 *)px; *(UINT32 *)px = c; }
			}
		}
	}
}

static void menu_flip(SDL_Surface *surface) {

	UINT32	save[SWCUR_W * SWCUR_H];
	int		mx, my;

	if ((menuvram == NULL) || (scrnmng_x11) || (SDL_LockSurface(surface) < 0)) {
		present(surface);
		return;
	}
	SDL_GetMouseState(&mx, &my);
	swcursor_apply(surface, mx, my, save, 0);
	SDL_UnlockSurface(surface);
	present_dirty(my, my + SWCUR_H);
	present(surface);
	if (SDL_LockSurface(surface) < 0) return;
	swcursor_apply(surface, mx, my, save, 1);
	SDL_UnlockSurface(surface);
	present_dirty(my, my + SWCUR_H);	/* the next present removes it there */
}

static void draw_onmenu(void) {

	RECT_T		rt;
	SDL_Surface	*surface;
	DRAWRECT	dr;
const BYTE		*p;
	BYTE		*q;
const BYTE		*a;
	int			salign;
	int			dalign;
	int			x;

	rt.left = 0;
	rt.top = 0;
	rt.right = min(scrnstat.width, 640);
	rt.bottom = min(scrnstat.height, SCRN_MAXH);
#if defined(SIZE_QVGA)
	rt.right >>= 1;
	rt.bottom >>= 1;
#endif

	surface = SDL_GetVideoSurface();
	if (surface == NULL) {
		return;
	}
	if (!scrnmng_x11) {		/* X11: not needed, and SDL would move the pointer to the middle and back */
		mousemng_hidecursor();
	}
	SDL_LockSurface(surface);
	if (calcdrawrect(surface, &dr, menuvram, &rt) == SUCCESS) {
		switch(scrnmng.bpp) {
#if defined(SUPPORT_16BPP)
			case 16:
				p = scrnmng.vram->ptr + (dr.srcpos * 2);
				q = (BYTE *)surface->pixels + dr.dstpos;
				a = menuvram->alpha + dr.srcpos;
				salign = menuvram->width;
				dalign = dr.yalign - (dr.width * dr.xalign);
				do {
					x = 0;
					do {
						if (a[x] == 0) {
							*(UINT16 *)q = *(UINT16 *)(p + (x * 2));
						}
						q += dr.xalign;
					} while(++x < dr.width);
					p += salign * 2;
					q += dalign;
					a += salign;
				} while(--dr.height);
				break;
#endif
#if defined(SUPPORT_24BPP)
			case 24:
				p = scrnmng.vram->ptr + (dr.srcpos * 3);
				q = (BYTE *)surface->pixels + dr.dstpos;
				a = menuvram->alpha + dr.srcpos;
				salign = menuvram->width;
				dalign = dr.yalign - (dr.width * dr.xalign);
				do {
					x = 0;
					do {
						if (a[x] == 0) {
							q[0] = p[x*3+0];
							q[1] = p[x*3+1];
							q[2] = p[x*3+2];
						}
						q += dr.xalign;
					} while(++x < dr.width);
					p += salign * 3;
					q += dalign;
					a += salign;
				} while(--dr.height);
				break;
#endif
#if defined(SUPPORT_32BPP)
			case 32:
				p = scrnmng.vram->ptr + (dr.srcpos * 4);
				q = (BYTE *)surface->pixels + dr.dstpos;
				a = menuvram->alpha + dr.srcpos;
				salign = menuvram->width;
				dalign = dr.yalign - (dr.width * dr.xalign);
				do {
					x = 0;
					do {
						if (a[x] == 0) {
							*(UINT32 *)q = *(UINT32 *)(p + (x * 4));
						}
						q += dr.xalign;
					} while(++x < dr.width);
					p += salign * 4;
					q += dalign;
					a += salign;
				} while(--dr.height);
				break;
#endif
		}
	}
	SDL_UnlockSurface(surface);
	if (!scrnmng_x11) {
		mousemng_showcursor();
	}
	present_dirty(0, surface->h);
	menu_flip(surface);
}

void scrnmng_surfunlock(const SCRNSURF *surf) {

	SDL_Surface	*surface;

	if (surf) {
		if (scrnmng.vram == NULL) {
			if (scrnmng.surface != NULL) {
				surface = scrnmng.surface;
				scrnmng.surface = NULL;
				SDL_UnlockSurface(surface);
				if (scrnmng_bench_timing) {		// benchmark (NP2_BENCH_FRAMES): time spent presenting
					struct timeval a, b;
					gettimeofday(&a, NULL);
					if (scrnmng_bench_timing != 2) {	// 2: NP2_BENCH_NOFLIP, measure drawing only
						present(surface);
					}
					gettimeofday(&b, NULL);
					scrnmng_bench_flip_time += (b.tv_sec - a.tv_sec) + (b.tv_usec - a.tv_usec) / 1000000.0;
					scrnmng_bench_flip_count++;
				}
				else {
					present(surface);
				}
			}
		}
		else {
			if (menuvram) {
				draw_onmenu();
			}
		}
	}
}


// ----

BOOL scrnmng_entermenu(SCRNMENU *smenu) {

	if (smenu == NULL) {
		goto smem_err;
	}
	vram_destroy(scrnmng.vram);
	scrnmng.vram = vram_create(scrnmng.width, scrnmng.height, FALSE,
																scrnmng.bpp);
	if (scrnmng.vram == NULL) {
		goto smem_err;
	}
	scrndraw_redraw();
	smenu->width = scrnmng.width;
#if defined(SUPPORT_PC9821)
	smenu->height = (scrnstat.height > 400) ? scrnmng.height : 400;
#else
	smenu->height = scrnmng.height;
#endif
	smenu->bpp = (scrnmng.bpp == 32)?24:scrnmng.bpp;
	mousemng_showcursor();
	return(SUCCESS);

smem_err:
	return(FAILURE);
}

void scrnmng_leavemenu(void) {

	VRAM_RELEASE(scrnmng.vram);
	mousemng_hidecursor();
}

void scrnmng_updatecursor(void) {
	SDL_Surface	*surface;
	surface = SDL_GetVideoSurface();
	if (surface == NULL) {
		return;
	}
	menu_flip(surface);
}

void scrnmng_menudraw(const RECT_T *rct) {

	SDL_Surface	*surface;
	DRAWRECT	dr;
const BYTE		*p;
const BYTE		*q;
	BYTE		*r;
	BYTE		*a;
	int			salign;
	int			dalign;
	int			x;

	if ((!scrnmng.enable) && (menuvram == NULL)) {
		return;
	}
	surface = SDL_GetVideoSurface();
	if (surface == NULL) {
		return;
	}
	if (!scrnmng_x11) {		/* X11: not needed, and SDL would move the pointer to the middle and back */
		mousemng_hidecursor();
	}
	SDL_LockSurface(surface);
	if (rct) {
		present_dirty(rct->top, rct->bottom);
	}
	else {
		present_dirty(0, surface->h);
	}
	if (calcdrawrect(surface, &dr, menuvram, rct) == SUCCESS) {
		switch(scrnmng.bpp) {
#if defined(SUPPORT_16BPP)
			case 16:
				p = scrnmng.vram->ptr + (dr.srcpos * 2);
				q = menuvram->ptr + (dr.srcpos * 2);
				r = (BYTE *)surface->pixels + dr.dstpos;
				a = menuvram->alpha + dr.srcpos;
				salign = menuvram->width;
				dalign = dr.yalign - (dr.width * dr.xalign);
				do {
					x = 0;
					do {
						if (a[x]) {
							if (a[x] & 2) {
								*(UINT16 *)r = *(UINT16 *)(q + (x * 2));
							}
							else {
								a[x] = 0;
								*(UINT16 *)r = *(UINT16 *)(p + (x * 2));
							}
						}
						r += dr.xalign;
					} while(++x < dr.width);
					p += salign * 2;
					q += salign * 2;
					r += dalign;
					a += salign;
				} while(--dr.height);
				break;
#endif
#if defined(SUPPORT_24BPP)
			case 24:
				p = scrnmng.vram->ptr + (dr.srcpos * 3);
				q = menuvram->ptr + (dr.srcpos * 3);
				r = (BYTE *)surface->pixels + dr.dstpos;
				a = menuvram->alpha + dr.srcpos;
				salign = menuvram->width;
				dalign = dr.yalign - (dr.width * dr.xalign);
				do {
					x = 0;
					do {
						if (a[x]) {
							if (a[x] & 2) {
								r[RGB24_B] = q[x*3+0];
								r[RGB24_G] = q[x*3+1];
								r[RGB24_R] = q[x*3+2];
							}
							else {
								a[x] = 0;
								r[0] = p[x*3+0];
								r[1] = p[x*3+1];
								r[2] = p[x*3+2];
							}
						}
						r += dr.xalign;
					} while(++x < dr.width);
					p += salign * 3;
					q += salign * 3;
					r += dalign;
					a += salign;
				} while(--dr.height);
				break;
#endif
#if defined(SUPPORT_32BPP)
			case 32:
				p = scrnmng.vram->ptr + (dr.srcpos * 4);
				q = menuvram->ptr + (dr.srcpos * 3);
				r = (BYTE *)surface->pixels + dr.dstpos;
				a = menuvram->alpha + dr.srcpos;
				salign = menuvram->width;
				dalign = dr.yalign - (dr.width * dr.xalign);
				do {
					x = 0;
					do {
						if (a[x]) {
							if (a[x] & 2) {
								((RGB32 *)r)->p.b = q[x*3+0];
								((RGB32 *)r)->p.g = q[x*3+1];
								((RGB32 *)r)->p.r = q[x*3+2];
							//	((RGB32 *)r)->p.e = 0;
							}
							else {
								a[x] = 0;
								*(UINT32 *)r = *(UINT32 *)(p + (x * 4));
							}
						}
						r += dr.xalign;
					} while(++x < dr.width);
					p += salign * 4;
					q += salign * 3;
					r += dalign;
					a += salign;
				} while(--dr.height);
				break;
#endif
		}
	}
	SDL_UnlockSurface(surface);
	if (!scrnmng_x11) {
		mousemng_showcursor();
	}
	menu_flip(surface);
}

