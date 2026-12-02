#include	<sys/param.h>
#include	<stdio.h>
#include	<stdlib.h>
#include	<stdarg.h>
#include	<stddef.h>
#include	<string.h>
#include	<unistd.h>
#include	<assert.h>
#include	<pthread.h>
#include	<SDL.h>

#define	SLZAURUS
#define BYTESEX_LITTLE
#define	OSLANG_UTF8
#define	OSLINEBREAK_LF
#define SIZE_VGA

typedef	signed int		INT;

typedef	signed int		SINT;

typedef	unsigned char	UCHAR;
typedef	unsigned short	USHORT;
typedef	unsigned int	UINT;
typedef	unsigned long	ULONG;

typedef	signed char		SINT8;
typedef	unsigned char	UINT8;
typedef	signed short	SINT16;
typedef	unsigned short	UINT16;
typedef	signed int		SINT32;
typedef	unsigned int	UINT32;

typedef	int				BOOL;
typedef	signed char		CHAR;
typedef	signed char		TCHAR;
typedef	unsigned char	BYTE;


#ifndef	TRUE
#define	TRUE	1
#endif

#ifndef	FALSE
#define	FALSE	0
#endif

#ifndef	MAX_PATH
#define	MAX_PATH	MAXPATHLEN
#endif

#ifndef	max
#define	max(a,b)	(((a) > (b)) ? (a) : (b))
#endif
#ifndef	min
#define	min(a,b)	(((a) < (b)) ? (a) : (b))
#endif

#ifndef	ZeroMemory
#define	ZeroMemory(d,n)		bzero((d),(n))
#endif
#ifndef	CopyMemory
#define	CopyMemory(d,s,n)	memcpy((d),(s),(n))
#endif
#ifndef	FillMemory
#define	FillMemory(a, b, c)	memset((a),(c),(b))
#endif

#ifndef	roundup
#define	roundup(x, y)	((((x)+((y)-1))/(y))*(y))
#endif

#if SDL_BYTEORDER == SDL_BIG_ENDIAN
#define	BYTESEX_BIG
#else /* SDL_BYTEORDER == SDL_LIL_ENDIAN */
#define	BYTESEX_LITTLE
#endif	/* SDL_BYTEORDER == SDL_BIG_ENDIAN */

#define	UNUSED(v)	((void)(v))

#ifndef	NELEMENTS
#define	NELEMENTS(a)	((int)(sizeof(a) / sizeof(a[0])))
#endif


// for ARM optimize
#define	REG8		UINT
#define REG16		UINT
#define	LOW12(a)	((((UINT32)(a)) << 20) >> 20)
#define	LOW14(a)	((((UINT32)(a)) << 18) >> 18)
#define	LOW15(a)	((((UINT32)(a)) << 17) >> 17)
#define	LOW16(a)	((UINT16)(a))
#define	HIGH16(a)	(((UINT32)(a)) >> 16)


#define	BRESULT				UINT
#define	OEMCHAR				char
#define	OEMTEXT(string)		string
#define	OEMSPRINTF			sprintf
#define	OEMSTRLEN			strlen

#if !defined(SIZE_VGA)
#define	RGB16		UINT32
#define	SIZE_QVGA
#endif


/* NetWalker (Cortex-A8, ARMv7-A): unaligned LDR/LDRH/STR/STRH are supported in
 * user space, so little-endian Intel loads/stores can be single instructions
 * instead of byte-by-byte composition (memcpy() of a fixed small size compiles
 * to one unaligned-safe load/store). */
#if defined(__ARM_FEATURE_UNALIGNED) && defined(__ARMEL__)
static __inline__ UINT32 np2_ld32le(const void *p) { UINT32 v; memcpy(&v, p, 4); return v; }
static __inline__ UINT16 np2_ld16le(const void *p) { UINT16 v; memcpy(&v, p, 2); return v; }
static __inline__ void np2_st32le(void *p, UINT32 v) { memcpy(p, &v, 4); }
static __inline__ void np2_st16le(void *p, UINT16 v) { memcpy(p, &v, 2); }
#define	LOADINTELDWORD(a)		np2_ld32le((const void *)(a))
#define	LOADINTELWORD(a)		np2_ld16le((const void *)(a))
#define	STOREINTELDWORD(a, b)	np2_st32le((void *)(a), (UINT32)(b))
#define	STOREINTELWORD(a, b)	np2_st16le((void *)(a), (UINT16)(b))
#endif

/* NetWalker: IA-32 (i386c) core build */
#define	CPUCORE_IA32
#include	<setjmp.h>
typedef	signed long long	SINT64;
typedef	unsigned long long	UINT64;
#define	IOOUTCALL
#define	IOINPCALL
#define	msgbox(title, msg)	fprintf(stderr, "%s: %s\n", (title), (msg))

#include	"common.h"
#include	"milstr.h"
#include	"_memory.h"
#include	"rect.h"
#include	"lstarray.h"
#include	"trace.h"


#define	GETTICK()			SDL_GetTicks()
#define	__ASSERT(s)
#define	SPRINTF				sprintf
#define	STRLEN				strlen
#define	SDL_main			main

#define	VERMOUTH_LIB
// #define	SOUND_CRITICAL

#define	SUPPORT_UTF8

#define	SUPPORT_16BPP
#define	MEMOPTIMIZE		2

#define	SOUNDRESERVE	100
#define	OPNGENARM

/* i386c keeps the memory waits in vramop, not in the CPU struct */

#define	SUPPORT_CRT15KHZ
#define	SUPPORT_HOSTDRV
#define	SUPPORT_SWSEEKSND
#define	SUPPORT_IDEIO
#define	SUPPORT_SASI
#define	SUPPORT_SCSI

#define	SCREEN_BPP		16
