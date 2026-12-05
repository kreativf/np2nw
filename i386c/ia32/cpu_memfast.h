#ifndef	IA32_CPU_CPU_MEMFAST_H__
#define	IA32_CPU_CPU_MEMFAST_H__

/* included from cpu.h after paging.h */

/*
 * data access fast path (inline).
 * Real mode: same as the out-of-line functions, which go straight to
 * memp_read*()/memp_write*() whose first case is plain RAM below
 * CPU_MEMREADMAX/CPU_MEMWRITEMAX.
 * Protected and virtual-8086 mode: only when the segment was checked before
 * (CPU_DESC_FLAG_READABLE/WRITABLE), is expand-up and the access is inside the
 * limit (stricter than check_limit_upstairs()), and the page has a shortcut
 * (paging) or is plain RAM (no paging). Everything else goes to the
 * out-of-line functions, so the results and exceptions are theirs.
 */
CPU_MEM_INLINE UINT8 *
cpu_vmem_pm_ptr(int idx, UINT32 offset, UINT len, UINT32 flag, int ucrw, UINT32 plainmax)
{
	const descriptor_t *sdp = &CPU_STAT_SREG(idx);
	UINT32 addr;

#if defined(IA32_NO_VMEM_PM_FAST)	/* for tests/vmem.sh */
	return NULL;
#endif
	if (!(sdp->flag & flag) || !SEG_IS_VALID(sdp) ||
	    (SEG_IS_DATA(sdp) && SEG_IS_EXPANDDOWN_DATA(sdp)) ||
	    (sdp->u.seg.limit < len - 1) ||
	    (offset > sdp->u.seg.limit - (len - 1)))
		return NULL;
	addr = sdp->u.seg.segbase + offset;
	if (CPU_STAT_PAGING) {
#if defined(IA32_PAGING_SHORTCUT)
		return datapage_ptr(addr, len, ucrw | CPU_STAT_USER_MODE);
#else
		return NULL;
#endif
	}
	if (addr < plainmax - (len - 1))
		return mem + addr;
	return NULL;
}

/* loads and stores by width, for cpu_mem.mcr */
#define	CPU_VMEM_LOAD_b(p)	(*(p))
#define	CPU_VMEM_STORE_b(p, v)	(*(p) = (UINT8)(v))
#define	CPU_VMEM_LOAD_w(p)	LOADINTELWORD(p)
#define	CPU_VMEM_STORE_w(p, v)	STOREINTELWORD((p), (v))
#define	CPU_VMEM_LOAD_d(p)	LOADINTELDWORD(p)
#define	CPU_VMEM_STORE_d(p, v)	STOREINTELDWORD((p), (v))
#define	CPU_VMEM_LOAD_q(p)	((UINT64)LOADINTELDWORD(p) | ((UINT64)LOADINTELDWORD((p) + 4) << 32))
#define	CPU_VMEM_STORE_q(p, v)	do { STOREINTELDWORD((p), (UINT32)(v)); STOREINTELDWORD((p) + 4, (UINT32)((v) >> 32)); } while (0)

#if !defined(IA32_CPU_MEM_NO_FASTPATH)
/* Protected/vm86 mode only in the out-of-line functions: inline it was
 * 9 % slower on the NetWalker (code size). IA32_VMEM_PM_INLINE: inline too */
#if defined(IA32_VMEM_PM_INLINE)
#define	CPU_VMEM_PM_INLINE	1
#else
#define	CPU_VMEM_PM_INLINE	0
#endif

#define	CPU_VMEM_FAST_RW(width, valtype, len, LOAD, STORE) \
CPU_MEM_INLINE valtype \
cpu_vmemoryread_##width##_fast(int idx, UINT32 offset) \
{ \
	if (!CPU_STAT_PM) { \
		UINT32 addr = CPU_STAT_SREGBASE(idx) + offset; \
		if (addr < CPU_MEMREADMAX - ((len) - 1)) \
			return LOAD(mem + addr); \
	} \
	else if (CPU_VMEM_PM_INLINE) { \
		const UINT8 *p = cpu_vmem_pm_ptr(idx, offset, (len), \
		    CPU_DESC_FLAG_READABLE, CPU_PAGE_READ_DATA, CPU_MEMREADMAX); \
		if (p != NULL) \
			return LOAD(p); \
	} \
	return cpu_vmemoryread_##width(idx, offset); \
} \
CPU_MEM_INLINE void \
cpu_vmemorywrite_##width##_fast(int idx, UINT32 offset, valtype value) \
{ \
	if (!CPU_STAT_PM) { \
		UINT32 addr = CPU_STAT_SREGBASE(idx) + offset; \
		if (addr < CPU_MEMWRITEMAX - ((len) - 1)) { \
			STORE(mem + addr, value); \
			return; \
		} \
	} \
	else if (CPU_VMEM_PM_INLINE) { \
		UINT8 *p = cpu_vmem_pm_ptr(idx, offset, (len), \
		    CPU_DESC_FLAG_WRITABLE, CPU_PAGE_WRITE_DATA, CPU_MEMWRITEMAX); \
		if (p != NULL) { \
			STORE(p, value); \
			return; \
		} \
	} \
	cpu_vmemorywrite_##width(idx, offset, value); \
} \
CPU_MEM_INLINE UINT32 \
cpu_vmemory_RMW_##width##_fast(int idx, UINT32 offset, UINT32 (CPUCALL *func)(UINT32, void *), void *arg) \
{ \
	if (!CPU_STAT_PM) { \
		UINT32 addr = CPU_STAT_SREGBASE(idx) + offset; \
		if (addr < CPU_MEMWRITEMAX - ((len) - 1)) { \
			valtype value = LOAD(mem + addr); \
			UINT32 result = (*func)(value, arg); \
			STORE(mem + addr, (valtype)result); \
			return value; \
		} \
	} \
	else if (CPU_VMEM_PM_INLINE) { \
		UINT8 *p = cpu_vmem_pm_ptr(idx, offset, (len), \
		    CPU_DESC_FLAG_WRITABLE, CPU_PAGE_WRITE_DATA, CPU_MEMWRITEMAX); \
		if (p != NULL) { \
			valtype value = LOAD(p); \
			UINT32 result = (*func)(value, arg); \
			STORE(p, (valtype)result); \
			return value; \
		} \
	} \
	return cpu_vmemory_RMW_##width(idx, offset, func, arg); \
}

#define	CPU_VMEM_LOAD8(p)	(*(p))
#define	CPU_VMEM_STORE8(p, v)	(*(p) = (UINT8)(v))
CPU_VMEM_FAST_RW(b, UINT8, 1, CPU_VMEM_LOAD8, CPU_VMEM_STORE8)
CPU_VMEM_FAST_RW(w, UINT16, 2, LOADINTELWORD, STOREINTELWORD)
CPU_VMEM_FAST_RW(d, UINT32, 4, LOADINTELDWORD, STOREINTELDWORD)

#undef	cpu_vmemorywrite
#undef	cpu_vmemoryread
#define	cpu_vmemoryread(i,o)		cpu_vmemoryread_b_fast(i,o)
#define	cpu_vmemoryread_b(i,o)		cpu_vmemoryread_b_fast(i,o)
#define	cpu_vmemoryread_w(i,o)		cpu_vmemoryread_w_fast(i,o)
#define	cpu_vmemoryread_d(i,o)		cpu_vmemoryread_d_fast(i,o)
#define	cpu_vmemorywrite(i,o,v)		cpu_vmemorywrite_b_fast(i,o,v)
#define	cpu_vmemorywrite_b(i,o,v)	cpu_vmemorywrite_b_fast(i,o,v)
#define	cpu_vmemorywrite_w(i,o,v)	cpu_vmemorywrite_w_fast(i,o,v)
#define	cpu_vmemorywrite_d(i,o,v)	cpu_vmemorywrite_d_fast(i,o,v)
#define	cpu_vmemory_RMW_b(i,o,f,a)	cpu_vmemory_RMW_b_fast(i,o,f,a)
#define	cpu_vmemory_RMW_w(i,o,f,a)	cpu_vmemory_RMW_w_fast(i,o,f,a)
#define	cpu_vmemory_RMW_d(i,o,f,a)	cpu_vmemory_RMW_d_fast(i,o,f,a)
#endif	/* !IA32_CPU_MEM_NO_FASTPATH */

#endif	/* !IA32_CPU_CPU_MEMFAST_H__ */
