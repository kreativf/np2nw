/* 86 PCM (PC9821 build): the FIFO empties in emulated time without sound, and an interrupt
 * for a late refill comes a sample period later, not at once */
#include "boot.h"
#include "fmboard.h"
static void pass(UINT32 clk) { CPU_CLOCK += clk; }		/* time passes: no events are run */
static SINT32 due(void) { return nevent_getremain(NEVENT_86PCM); }
int main(void) {
	int i; UINT32 rate = 22050, sample;
	boot(NULL, 0);
	sample = pccore.realclock / rate; CHECK(sample > 100);
	iocore_out8(0xa468, 0x0a); iocore_out8(0xa468, 0x02);		/* reset the FIFO, 22050 Hz */
	iocore_out8(0xa468, 0x22); iocore_out8(0xa46a, 16);			/* threshold 2176 bytes */
	iocore_out8(0xa468, 0x02); iocore_out8(0xa46a, 0x32);		/* 16 bit stereo: 4 bytes */
	for (i=0; i<32768; i++) iocore_out8(0xa46c, 0);
	CHECK(pcm86.virbuf == 32768);
	iocore_out8(0xa468, 0xa2);									/* play, interrupt on */
	CHECK(due() > 7500 * (SINT32)sample && due() < 7800 * (SINT32)sample);
	pass(sample * 1000);
	iocore_out8(0xa46c, 0);										/* a late write is not lost */
	CHECK(abs((32768 - 4000 + 1) - pcm86.virbuf) <= 8);
	pass(sample * 9000);
	iocore_inp8(0xa468);
	CHECK(pcm86.virbuf < 4);									/* ran empty */
	iocore_out8(0xa468, 0x82);									/* handler: acknowledge, refill too little */
	for (i=0; i<2048; i++) iocore_out8(0xa46c, 0);
	iocore_out8(0xa468, 0xa2);
	CHECK(pcm86.reqirq && due() >= (SINT32)sample - 8 && due() < (SINT32)sample * 2);
	pass(sample * 2);
	iocore_out8(0xa468, 0x22);									/* stopped: does not drain */
	i = pcm86.virbuf; pass(sample * 100); iocore_inp8(0xa468);
	CHECK(pcm86.virbuf == i);
	return 0;
}
