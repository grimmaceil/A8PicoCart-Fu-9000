/* test_a52.c's: where core 0 would wait, core 1 is played */
void core1(void);
#define __wfe() core1()
#define __dmb()
