/* A player as one object, what it doesn't use left out; its variables in pdata and pbss: margin.c makes them fresh for every game */
SECTIONS
{
	.text.player : { *(.text* .time_critical*) }
	.rodata.player : { *(.rodata*) }
	pdata : { *(.data*) }
	pbss : { *(.bss* COMMON) }
}
