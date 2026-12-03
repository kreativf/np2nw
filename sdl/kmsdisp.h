/* kmsdisp.h - direct DRM/KMS presentation (see kmsdisp.c) */

#ifndef NP2_KMSDISP_H
#define NP2_KMSDISP_H

enum {
	KMSDISP_SMOOTH		= 0,	/* 1.5x, interpolated (like SDL's GPU scaling) */
	KMSDISP_SHARP		= 1,	/* 1.5x, nearest neighbour */
	KMSDISP_UNSCALED	= 2		/* 1:1, centred */
};

#ifdef __cplusplus
extern "C" {
#endif

int kmsdisp_open(int srcw, int srch, int scale);
void kmsdisp_close(void);
int kmsdisp_active(void);
double kmsdisp_scale(void);
unsigned kmsdisp_flips(void);
#if defined(SUPPORT_PC9821)
void kmsdisp_setheight(int srch);
#endif
void kmsdisp_dirty(int y0, int y1);
void kmsdisp_dirtylines(const unsigned char *dirty, int lines, int step);
void kmsdisp_present(const void *pixels, int pitch);

#ifdef __cplusplus
}
#endif

#endif
