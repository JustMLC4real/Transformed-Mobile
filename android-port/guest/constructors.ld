/* For the linker: the game's constructors go in a list of their own, where the system does not look for them.
   guest/include/GameImage.h tells why. */
SECTIONS
{
	game_constructors :
	{
		g_firstConstructor = .;
		KEEP(*(SORT_BY_INIT_PRIORITY(.init_array.*)))
		KEEP(*(.init_array))
		g_lastConstructor = .;
	}
}
INSERT BEFORE .dynamic;
