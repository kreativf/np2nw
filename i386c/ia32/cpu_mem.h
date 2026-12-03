/*
 * Copyright (c) 2002-2004 NONAKA Kimihiro
 * All rights reserved.
 *
 * Redistribution and use in source and binary forms, with or without
 * modification, are permitted provided that the following conditions
 * are met:
 * 1. Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 * 2. Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the distribution.
 *
 * THIS SOFTWARE IS PROVIDED BY THE AUTHOR ``AS IS'' AND ANY EXPRESS OR
 * IMPLIED WARRANTIES, INCLUDING, BUT NOT LIMITED TO, THE IMPLIED WARRANTIES
 * OF MERCHANTABILITY AND FITNESS FOR A PARTICULAR PURPOSE ARE DISCLAIMED.
 * IN NO EVENT SHALL THE AUTHOR BE LIABLE FOR ANY DIRECT, INDIRECT,
 * INCIDENTAL, SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT
 * NOT LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 * DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 * THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 * (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE OF
 * THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#ifndef	IA32_CPU_CPU_MEM_H__
#define	IA32_CPU_CPU_MEM_H__

#include "memory.h"
#include "segments.h"
#include "shortcut.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * memory access check
 */
void MEMCALL cpu_stack_push_check(UINT16 s, descriptor_t *sdp, UINT32 sp, UINT len, BOOL is32bit);
void MEMCALL cpu_stack_pop_check(UINT16 s, descriptor_t *sdp, UINT32 sp, UINT len, BOOL is32bit);
#define	SS_PUSH_CHECK1(sp, len, is32bit) \
	cpu_stack_push_check(CPU_SS_INDEX, &CPU_SS_DESC, (sp), (len), (is32bit))
#define	SS_POP_CHECK1(sp, len, is32bit) \
	cpu_stack_pop_check(CPU_SS_INDEX, &CPU_SS_DESC, (sp), (len), (is32bit))
#define	SS_PUSH_CHECK(sp, len) \
	SS_PUSH_CHECK1((sp), (len), CPU_SS_DESC.d)
#define	SS_POP_CHECK(sp, len) \
	SS_POP_CHECK1((sp), (len), CPU_SS_DESC.d)

/*
 * virtual address function
 */
void MEMCALL cpu_vmemorywrite_b(int idx, UINT32 offset, UINT8 value);
#define	cpu_vmemorywrite(i,o,v)		cpu_vmemorywrite_b(i,o,v)
void MEMCALL cpu_vmemorywrite_w(int idx, UINT32 offset, UINT16 value);
void MEMCALL cpu_vmemorywrite_d(int idx, UINT32 offset, UINT32 value);
void MEMCALL cpu_vmemorywrite_q(int idx, UINT32 offset, UINT64 value);
void MEMCALL cpu_vmemorywrite_f(int idx, UINT32 offset, const REG80 *value);
UINT8 MEMCALL cpu_vmemoryread_b(int idx, UINT32 offset);
#define	cpu_vmemoryread(i,o)		cpu_vmemoryread_b(i,o)
UINT16 MEMCALL cpu_vmemoryread_w(int idx, UINT32 offset);
UINT32 MEMCALL cpu_vmemoryread_d(int idx, UINT32 offset);
UINT64 MEMCALL cpu_vmemoryread_q(int idx, UINT32 offset);
REG80 MEMCALL cpu_vmemoryread_f(int idx, UINT32 offset);
UINT32 MEMCALL cpu_vmemory_RMW_b(int idx, UINT32 offset, UINT32 (CPUCALL *func)(UINT32, void *), void *arg);
UINT32 MEMCALL cpu_vmemory_RMW_w(int idx, UINT32 offset, UINT32 (CPUCALL *func)(UINT32, void *), void *arg);
UINT32 MEMCALL cpu_vmemory_RMW_d(int idx, UINT32 offset, UINT32 (CPUCALL *func)(UINT32, void *), void *arg);

/*
 * code fetch
 */
UINT8 MEMCALL cpu_codefetch(UINT32 offset);
UINT16 MEMCALL cpu_codefetch_w(UINT32 offset);
UINT32 MEMCALL cpu_codefetch_d(UINT32 offset);

/*
 * code fetch fast path (inline): plain RAM below CPU_MEMREADMAX (conventional
 * memory, read directly as memp_read*() does) or extended memory above
 * USE_HIMEM, when no paging translation is needed. Everything else (paging,
 * memory mapped devices/ROM, limit violations) goes to the out-of-line
 * functions, so the semantics are those of cpu_codefetch*() exactly.
 */
#if defined(__GNUC__)
#define	CPU_MEM_INLINE	STATIC_INLINE __attribute__((always_inline))
#else
#define	CPU_MEM_INLINE	STATIC_INLINE
#endif

CPU_MEM_INLINE const UINT8 *
cpu_codefetch_ptr(UINT32 offset, UINT len)
{
	UINT32 addr;

	addr = CPU_STAT_CS_BASE + offset;
	if (CPU_STAT_PM) {
		if (offset > CPU_STAT_CS_LIMIT - (len - 1))
			return NULL;
		if (CPU_STAT_PAGING) {
#if defined(IA32_PAGING_SHORTCUT)
			UINT32 pos = addr - codepage.laddr;
			if ((pos <= 0x1000 - len) && (codepage.mode == CPU_STAT_USER_MODE)) {
				PAGING_VERIFY(addr, len, (1 << 1) | CPU_STAT_USER_MODE, codepage.host + pos);
				return codepage.host + pos;
			}
#endif
			return NULL;
		}
	}
	if (addr < CPU_MEMREADMAX - (len - 1))
		return mem + addr;
	addr &= CPU_ADRSMASK;
	if ((addr >= USE_HIMEM) && (addr < CPU_EXTLIMIT16 - (len - 1)))
		return CPU_EXTMEMBASE + addr;
	return NULL;
}

CPU_MEM_INLINE UINT8
cpu_codefetch_fast(UINT32 offset)
{
	const UINT8 *p = cpu_codefetch_ptr(offset, 1);
	if (p)
		return *p;
	return cpu_codefetch(offset);
}

CPU_MEM_INLINE UINT16
cpu_codefetch_w_fast(UINT32 offset)
{
	const UINT8 *p = cpu_codefetch_ptr(offset, 2);
	if (p)
		return LOADINTELWORD(p);
	return cpu_codefetch_w(offset);
}

CPU_MEM_INLINE UINT32
cpu_codefetch_d_fast(UINT32 offset)
{
	const UINT8 *p = cpu_codefetch_ptr(offset, 4);
	if (p)
		return LOADINTELDWORD(p);
	return cpu_codefetch_d(offset);
}

/*
 * data access fast path (inline) for real mode: same as the out-of-line
 * functions, which in real mode go straight to memp_read*()/memp_write*()
 * whose first case is plain RAM below CPU_MEMREADMAX/CPU_MEMWRITEMAX.
 */
#if !defined(IA32_CPU_MEM_NO_FASTPATH)
#define	CPU_VMEM_FAST_RW(width, valtype, len, LOAD, STORE) \
CPU_MEM_INLINE valtype \
cpu_vmemoryread_##width##_fast(int idx, UINT32 offset) \
{ \
	if (!CPU_STAT_PM) { \
		UINT32 addr = CPU_STAT_SREGBASE(idx) + offset; \
		if (addr < CPU_MEMREADMAX - ((len) - 1)) \
			return LOAD(mem + addr); \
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

/*
 * additional physical address function
 */
UINT64 MEMCALL cpu_memoryread_q(UINT32 paddr);
REG80 MEMCALL cpu_memoryread_f(UINT32 paddr);
void MEMCALL cpu_memorywrite_q(UINT32 paddr, UINT64 value);
void MEMCALL cpu_memorywrite_f(UINT32 paddr, const REG80 *value);

#ifdef __cplusplus
}
#endif

#endif	/* !IA32_CPU_CPU_MEM_H__ */
