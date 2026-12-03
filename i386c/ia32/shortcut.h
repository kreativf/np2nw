#ifndef	IA32_CPU_SHORTCUT_H__
#define	IA32_CPU_SHORTCUT_H__

/*
 * Shortcuts past paging() and memp_*(), for plain RAM only. A shortcut exists
 * only while the TLB entry it was made from is valid and unchanged: every TLB
 * update or flush removes it, and so do CR0 writes, A20 changes and a new
 * extended memory size. The privilege level is part of the key. Nothing of the
 * code is cached (only where it is), so self-modifying code needs no care.
 *
 * IA32_NO_PAGING_SHORTCUT: compile without them.
 * IA32_PAGING_VERIFY: check every use against the slow path (slow, for tests).
 */
#if !defined(IA32_NO_PAGING_SHORTCUT)
#define	IA32_PAGING_SHORTCUT
#endif

#if defined(IA32_PAGING_SHORTCUT)
typedef struct {
	UINT32	laddr;		/* linear page */
	const UINT8 *host;
	UINT32	mode;		/* CPU_STAT_USER_MODE, CODEPAGE_NONE: no shortcut */
} CODEPAGE;
#define	CODEPAGE_NONE	0xffffffff

extern CODEPAGE codepage;

void paging_dropshortcuts(void);

#if defined(IA32_PAGING_VERIFY)
void paging_verify(UINT32 laddr, UINT len, int ucrw, const UINT8 *host);
#define	PAGING_VERIFY(laddr, len, ucrw, host)	paging_verify((laddr), (len), (ucrw), (host))
#else
#define	PAGING_VERIFY(laddr, len, ucrw, host)
#endif
#else
#define	paging_dropshortcuts()
#endif

#endif	/* IA32_CPU_SHORTCUT_H__ */
