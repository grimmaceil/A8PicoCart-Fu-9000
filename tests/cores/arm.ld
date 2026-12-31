/* arm.c and a core, all of it in the RP2040's RAM: code and constants, then .bss, the stack from the end of RAM down */
ENTRY(entry)
SECTIONS
{
	. = 0x20000000;
	.text : { KEEP(*(.start)) *(.text* .nes_ram.* .rodata* .data* .time_critical*) }
	.init_array : { KEEP(*(.init_array* .ctors*)) }
	.bss : { *(.bss* COMMON) }
	/DISCARD/ : { *(.ARM.* .comment) }
	ASSERT(SIZEOF(.init_array) == 0, "a constructor: in the cart it would run before its overlay is loaded")
	ASSERT(. <= 0x20041000, "over the RAM (4K left for the stack)")
}
