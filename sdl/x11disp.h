/* x11disp.h - direct X11 presentation (see x11disp.c); the rest of its interface is kmsdisp.h */

#ifndef NP2_X11DISP_H
#define NP2_X11DISP_H

#ifdef __cplusplus
extern "C" {
#endif

/* 0 = in use, otherwise the caller goes on with SDL_Flip */
int x11disp_open(int width, int height, int bpp);

/* the mouse pointer's place in the emulated picture; unchanged when not in use. SDL's own positions
 * are for its scaling of the whole surface, also when only 400 of the 480 lines are shown */
void x11disp_mouse(int *mx, int *my);

#ifdef __cplusplus
}
#endif

#endif
