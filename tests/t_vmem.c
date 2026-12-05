/* segment checks of data accesses in protected and virtual-8086 mode, with random descriptors
 * (limits, expand-down, 16/32 bit, checked or not), offsets near the limits, paging on and off.
 * Prints a hash of every result, fault and memory state: vmem.sh compares builds with and
 * without the inline fast path (cpu_memfast.h) */
#include "boot.h"
#include "cpu.h"
#include "ia32.mcr"
static sigjmp_buf jb; static int fnum, ferr; static UINT64 H = 1469598103934665603ULL;
void CPUCALL __wrap_exception(int num, int err) { fnum = num; ferr = err; siglongjmp(jb, 1); }
static void h(UINT32 v) { H = (H ^ v) * 1099511628211ULL; }
#define PD 0x00020000
#define PT0 (PD + 0x1000)
static UINT32 CPUCALL addf(UINT32 v, void *arg) { return v + (UINT32)(intptr_t)arg; }
static const UINT32 limits[] = { 0, 1, 2, 3, 0xffe, 0xfff, 0x1000, 0x7fff, 0xfffd, 0xfffe, 0xffff, 0x10000, 0xfffff, 0xfffffffe, 0xffffffff };
static void seg(int i) {
	descriptor_t *d = &CPU_STAT_SREG(i);
	if (!(rnd() & 3)) {		/* as segdesc_set_default() in vm86 mode */
		memset(d, 0, sizeof(*d)); d->u.seg.segbase = (rnd() & 0x3fff) << 4; d->u.seg.limit = 0xffff; d->u.seg.wr = 1;
		d->valid = 1; d->p = 1; d->s = 1; d->type = CPU_SEGDESC_TYPE_WR << CPU_DESC_H_TYPE_SHIFT; d->dpl = d->rpl = 3;
		d->flag = CPU_DESC_FLAG_READABLE | CPU_DESC_FLAG_WRITABLE;
	}
	else {
		memset(d, 0, sizeof(*d));
		d->u.seg.limit = limits[rnd() % (sizeof(limits) / sizeof(limits[0]))];
		d->u.seg.segbase = (rnd() & 1) ? (rnd() & 0x3ffff) : 0x30000 - (rnd() & 0xff);
		d->s = (rnd() % 10) != 0; d->p = (rnd() % 10) != 0; d->valid = (rnd() % 12) != 0;
		d->d = rnd() & 1; d->u.seg.c = !(rnd() % 6); d->u.seg.wr = (rnd() % 5) != 0; d->u.seg.ec = !(rnd() % 4);
		d->type = (d->u.seg.c ? 8 : 0) | (d->u.seg.ec ? 4 : 0) | (d->u.seg.wr ? 2 : 0) | (rnd() & 1);
		d->flag = rnd() & 7;		/* checked before or not, whole address space or not */
	}
	h(d->flag);
}
int main(void) {
	int i, j, op, idx; UINT32 a, v; SINT32 n = getenv("N") ? atoi(getenv("N")) : 2000000; volatile int faults = 0, oks = 0;
	rnd_s = getenv("SEED") ? atoi(getenv("SEED")) : 1;
	boot(NULL, 0);
	for (a=0x20000; a<0x60000; a++) mem[a] = rnd();
	memset(mem + PD, 0, 0x2000); memp_write32(PD, PT0 | 7);
	for (i=0; i<1024; i++) memp_write32(PT0 + i * 4, ((i * 0x1000) & 0xfffff) | ((rnd() % 9) ? 7 : rnd() & 7));
	CPU_STAT_PM = 1; CPU_CR0 |= 1; CPU_A20EN(TRUE); set_cr3(PD);
	for (i=0; i<CPU_SEGREG_NUM; i++) seg(i);
	for (i=0; i<n; i++) {
		fnum = -1; op = rnd() % 48; idx = rnd() % CPU_SEGREG_NUM;
		if (!sigsetjmp(jb, 0)) {
			const descriptor_t *d = &CPU_STAT_SREG(idx);
			UINT32 l = d->u.seg.limit;
			switch (rnd() % 4) { case 0: a = rnd() & 0xffff; break; case 1: a = l - (rnd() & 7) + 3; break; case 2: a = rnd() * 3; break; default: a = (rnd() & 0xff) - 4; break; }
			v = rnd() * 77777;
			if (op < 6) v = cpu_vmemoryread_b(idx, a);
			else if (op < 12) v = cpu_vmemoryread_w(idx, a);
			else if (op < 16) v = cpu_vmemoryread_d(idx, a);
			else if (op < 20) cpu_vmemorywrite_b(idx, a, v);
			else if (op < 24) cpu_vmemorywrite_w(idx, a, v);
			else if (op < 28) cpu_vmemorywrite_d(idx, a, v);
			else if (op < 30) v = cpu_vmemory_RMW_b(idx, a, addf, (void *)(intptr_t)(v & 255));
			else if (op < 32) v = cpu_vmemory_RMW_w(idx, a, addf, (void *)(intptr_t)(v & 255));
			else if (op < 34) v = cpu_vmemory_RMW_d(idx, a, addf, (void *)(intptr_t)(v & 255));
			else if (op < 35) v = (UINT32)cpu_vmemoryread_q(idx, a);
			else if (op < 41) { seg(idx); v = 0; }
			else if (op < 43) { CPU_STAT_PAGING = rnd() & 1; if (CPU_STAT_PAGING) CPU_CR0 |= 0x80000000; else CPU_CR0 &= ~0x80000000; paging_dropshortcuts(); v = 0; }
			else if (op < 45) { set_cpl((rnd() & 1) ? 3 : 0); v = 0; }
			else if (op < 46) { CPU_STAT_VM86 = rnd() & 1; v = 0; }
			else if (op < 47) { j = rnd() & 1023; memp_write32(PT0 + j * 4, ((j * 0x1000) & 0xfffff) | ((rnd() % 9) ? 7 : rnd() & 7)); tlb_flush_page(j << 12); v = 0; }
			else { tlb_flush(1); v = 0; }
			h(v); oks++;
		}
		else { h(fnum); h(ferr); h(CPU_CR2); faults++; }
		for (j=0; j<CPU_SEGREG_NUM; j++) h(CPU_STAT_SREG(j).flag & 3);	/* WHOLEADR is only a cache of the limit check */
		if (!(i & 4095)) for (j=0x20000; j<0x60000; j+=4) h(*(UINT32 *)(mem + j));
	}
	for (j=0; j<0x100000; j+=4) h(*(UINT32 *)(mem + j));
	printf("hash %016llx ok %d faults %d\n", (unsigned long long)H, oks, faults);
	return 0;
}
