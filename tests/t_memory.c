/* physical memory accesses at the end of the 4 GB address space stay inside the emulated memory */
#include "compiler.h"
#include "cpucore.h"
#include "pccore.h"
#define CHECK(x) do { if (!(x)) { printf("line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
extern UINT8 vramex[], tramupdate[];
int main(void) {
	UINT8 b[32]; UINT32 a; int i;
	ia32_setextsize(0);
	CHECK(CPU_EXTLIMIT16 >= 0x100000);
	ia32_setextsize(1 << 20);
	CPU_ADRSMASK = 0xffffffff;
	for (a=0xfffffff0; a!=0; a++) {
		memp_write32(a, 0x12345678);
		(void)memp_read32(a); (void)memp_read16(a);
		memp_write16(a, 0x5678);
	}
	for (i=0; i<32; i++) mem[i] = 0x40 + i;
	for (i=1; i<32; i++) {
		memset(b, 0, sizeof(b));
		memp_reads(0 - (UINT32)i, b, 32);
		CHECK(b[i - 1] == 0xff);
		if (i < 31) CHECK(b[i] == 0x40);	/* wraps to address 0 */
		memp_writes(0 - (UINT32)i, b, 32);
	}
	/* block writes to the text screen are seen by the drawing code */
	tramupdate[0] = 0;
	memset(b, 0x41, sizeof(b));
	memp_writes(0xa0000, b, 4);
	CHECK(tramupdate[0] != 0);
	/* no extended memory: instructions above 1 MB + 64 KB are not read from the host */
	ia32_setextsize(0);
	CPU_STAT_CS_BASE = 0;
	(void)cpu_codefetch_w(0x00200000);
	CHECK(CPU_EXTLIMIT16 >= 0x100000);
	return 0;
}
