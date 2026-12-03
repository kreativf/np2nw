/* sdrawex.c - 256-colour (PC-9821) line drawing for the builds that use
 * arm/sdraw.s instead of vram/sdraw.c (16 bpp, plasma layout only) */

#include	"compiler.h"

#if defined(SUPPORT_PC9821)

#include	"scrnmng.h"
#include	"scrndraw.h"
#include	"sdraw.h"
#include	"palettes.h"

#define	SDSYM(sym)				sdraw16##sym
#define	SDSETPIXEL(ptr, pal)	*(UINT16 *)(ptr) = np2_pal16[(pal)]
#include	"sdrawex.mcr"

const SDRAWFN *sdraw_getproctblex(const SCRNSURF *surf) {

	return((surf->bpp == 16) ? sdraw16pex : NULL);
}

#endif
