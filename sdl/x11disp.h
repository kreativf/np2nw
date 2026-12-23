/* x11disp.h - direct X11 presentation (see x11disp.c); the rest of its interface is kmsdisp.h */

#ifndef NP2_X11DISP_H
#define NP2_X11DISP_H

#ifdef __cplusplus
extern "C" {
#endif

/* 0 = in use, otherwise the caller goes on with SDL_Flip */
int x11disp_open(int width, int height, int bpp);

#ifdef __cplusplus
}
#endif

#endif
