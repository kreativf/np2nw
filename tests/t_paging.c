/* paged memory and code fetches against random page tables. Prints a hash of every result, fault,
 * page table and memory state: paging.sh compares builds with and without the shortcuts */
#include "boot.h"
#include "cpu.h"
#include "ia32.mcr"
static sigjmp_buf jb; static int fnum, ferr; static UINT64 H = 1469598103934665603ULL;
extern void __real_exception(int num, int err);
void CPUCALL __wrap_exception(int num, int err) { fnum = num; ferr = err; siglongjmp(jb, 1); }
static void h(UINT32 v) { H = (H ^ v) * 1099511628211ULL; }
#define PD 0x00020000		/* page directory, two page tables behind it */
#define PT0 (PD + 0x1000)
#define PT1 (PD + 0x2000)
static UINT32 lin(void) {
	/* addresses that share TLB entries, near page ends */
	static UINT32 p;
	if (!(rnd() & 3)) p = (rnd() % 3) * 64 + (rnd() % 6) + ((rnd() & 1) ? 1024 : 0);
	UINT32 o = (rnd() & 1) ? rnd() & 0xfff : 0xff8 + (rnd() & 7);
	return (p << 12) + o;
}
static UINT32 phys(void) {
	switch(rnd() % 12) {
		case 0: return 0xa0000 + (rnd() % 5) * 0x1000;		/* text RAM, VRAM */
		case 1: return 0xe8000 + (rnd() % 24) * 0x1000;		/* ROM */
		case 2: return 0x0010f000;
		case 3: return 0x00110000 + (rnd() % 3) * 0x1000;
		case 4: return 0x001ff000 + (rnd() % 3) * 0x1000;		/* the end of memory */
		case 5: return 0x00f00000 + (rnd() % 0x80) * 0x1000;	/* 256 color memory */
		case 6: return 0xfff00000 + (rnd() % 0x80) * 0x1000;
		case 7: return 0xfffff000;
		case 8: return PD + (rnd() % 3) * 0x1000;				/* the page tables themselves */
		default: return 0x30000 + (rnd() % 12) * 0x1000;
	}
}
static UINT32 CPUCALL addf(UINT32 v, void *arg) { return v + (UINT32)(intptr_t)arg; }
static void pte(void) { UINT32 a = ((rnd() & 1) ? PT1 : PT0) + ((rnd() % 3) * 64 + rnd() % 6) * 4, v = phys() | ((rnd() & 3) ? 7 : rnd() & 0x67);
	if (rnd() & 7) v |= 1; memp_write32(a, v); h(v); }
int main(void) {
	int i, j, op; UINT32 a, v; SINT32 n = getenv("N") ? atoi(getenv("N")) : 3000000; volatile int faults = 0, oks = 0;
	rnd_s = getenv("SEED") ? atoi(getenv("SEED")) : 1;
	boot(NULL, 0);
	for (a=0x30000; a<0x40000; a++) mem[a] = rnd();
	for (i=0; i<CPU_SEGREG_NUM; i++) { descriptor_t *d = &CPU_STAT_SREG(i); memset(d, 0, sizeof(*d)); d->u.seg.limit = 0xffffffff; d->u.seg.segbase = 0; d->u.seg.g = 1; d->s = 1; d->p = 1; d->d = 1; d->valid = 1; d->rpl = 0; d->u.seg.wr = 1; d->flag = CPU_DESC_FLAG_READABLE | CPU_DESC_FLAG_WRITABLE | CPU_DESC_FLAG_WHOLEADR; }
	memset(mem + PD, 0, 0x3000);
	memp_write32(PD, PT0 | 7); memp_write32(PD + 4, PT1 | 7);
	for (i=0; i<400; i++) pte();
	CPU_STAT_PM = 1; CPU_A20EN(TRUE); set_cr3(PD); CPU_STAT_PAGING = 1; CPU_CR0 |= 0x80000001;
	for (i=0; i<n; i++) {
		fnum = -1; op = rnd() % 64; if (op > 56 && (rnd() & 3)) op = rnd() % 57;
		if (!sigsetjmp(jb, 0)) {
			a = lin(); v = rnd() * 77777;
			switch(op) {
				default:
					if (op < 12) v = cpu_vmemoryread_b(CPU_DS_INDEX, a);
					else if (op < 18) v = cpu_vmemoryread_w(CPU_DS_INDEX, a);
					else if (op < 24) v = cpu_vmemoryread_d(CPU_DS_INDEX, a);
					else if (op < 28) cpu_vmemorywrite_b(CPU_DS_INDEX, a, v);
					else if (op < 32) cpu_vmemorywrite_w(CPU_DS_INDEX, a, v);
					else if (op < 36) cpu_vmemorywrite_d(CPU_DS_INDEX, a, v);
					else if (op < 38) v = cpu_vmemory_RMW_b(CPU_DS_INDEX, a, addf, (void *)(intptr_t)(v & 255));
					else if (op < 40) v = cpu_vmemory_RMW_w(CPU_DS_INDEX, a, addf, (void *)(intptr_t)(v & 255));
					else if (op < 42) v = cpu_vmemory_RMW_d(CPU_DS_INDEX, a, addf, (void *)(intptr_t)(v & 255));
					else if (op < 46) v = cpu_codefetch_fast(a);
					else if (op < 49) v = cpu_codefetch_w_fast(a);
					else if (op < 52) v = cpu_codefetch_d_fast(a);
					else if (op < 54) { v = cpu_kmemoryread_d(a); }
					else if (op < 55) { cpu_kmemorywrite_w(a, v); v = 0; }
					else if (op < 57) { v = (UINT32)cpu_vmemoryread_q(CPU_DS_INDEX, a); }
					else goto next;
					break;
				case 57: pte(); if (rnd() & 1) tlb_flush_page(a); break;		/* stale TLB entries are allowed */
				case 58: if (!(rnd() & 3)) set_cr3(PD); break;
				case 59: if (!(rnd() & 3)) { CPU_CR0 ^= CPU_CR0_WP; CPU_STAT_WP = (CPU_CR0 & CPU_CR0_WP) ? 0x10 : 0; paging_dropshortcuts(); } break;	/* as MOV CR0 does */
				case 60: set_cpl((rnd() & 1) ? 3 : 0); break;
				case 61: if (!(rnd() & 7)) CPU_A20EN(rnd() & 1); break;
				case 62: if (!(rnd() & 3)) tlb_flush(1); break;
				case 63: CPU_STAT_CS_BASE = 0; CPU_STAT_CS_LIMIT = (rnd() & 1) ? 0xffffffff : 0x3000 + rnd() % 0x80000; break;
			}
			h(v); oks++;
		}
		else { h(fnum); h(ferr); h(CPU_CR2); faults++; }
next:	if (!(i & 4095)) { for (j=0x20000; j<0x40000; j+=4) h(*(UINT32 *)(mem + j)); for (j=0; j<0x100000; j+=64) h(CPU_EXTMEM[j]); }
		if (!(i & 65535)) { for (a=0x30000; a<0x40000; a++) mem[a] = a * 7; }
	}
	for (j=0; j<0x100000; j++) h(CPU_EXTMEM[j]);
	printf("hash %016llx ok %d faults %d", (unsigned long long)H, oks, faults);
#if defined(IA32_PAGING_VERIFY)
	{ extern UINT64 paging_verified; fprintf(stderr, "shortcuts checked: %llu\n", paging_verified); }
#endif
	return 0;
}
