// A console's player from its test harness (tests/sms/host.c, tests/cores/arm.c) on the real Pico, in margin.c's place for core 0's
// loop: build.sh puts it in front of the harness. The game stays where the cart's drive has it; slots: its 512 byte pieces there
#include <stdint.h>
#include <string.h>
extern struct play { uint32_t size, frames, mach; char script[64]; } play;
extern uint16_t slots[1024];
void tell(int n, uint32_t a);		// 1 a frame starts, 2 it ends, 3 done (a: the hashes), 4 a rule broken, 5 refused (a: why)
int player(void);
#define CFG			(&play)
#define TELL(n, a)	tell(n, (uint32_t)(a))
#define SLOT(k)		slots[k]
#define BASE		0x10000000
#define main		player
