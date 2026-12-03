/* 86 PCM (PC9821 build): the sound device is faster than the emulation and empties the buffer
 * while the interrupt handler refills it. The next interrupt must not get lost */
#include "boot.h"
#include "fmboard.h"
int main(void) {
	int i;
	boot(NULL, 0);
	iocore_out8(0xa468, 0x0a); iocore_out8(0xa468, 0x02);
	iocore_out8(0xa468, 0x22); iocore_out8(0xa46a, 16);
	iocore_out8(0xa468, 0x02); iocore_out8(0xa46a, 0x32);
	for (i=0; i<4096; i++) iocore_out8(0xa46c, 0);
	iocore_out8(0xa468, 0xa2);
	iocore_out8(0xa468, 0x82);						/* handler: acknowledge, refill */
	for (i=0; i<2048; i++) iocore_out8(0xa46c, 0);
	pcm86.realbuf = 1000;							/* the device has played more than that */
	pcm86gen_checkbuf();							/* as sound_sync() in the next write does */
	CHECK(pcm86.reqirq);
	iocore_out8(0xa468, 0xa2);						/* enable again: clears the flag */
	CHECK(pcm86.reqirq && nevent_iswork(NEVENT_86PCM));
	CPU_CLOCK += pccore.realclock / 100;
	pcm86_cb(NULL);
	CHECK(pcm86.irqflag);
	return 0;
}
