// Replaces the game's SlCallStack.cpp, which walks an x86 stack for the debug version of its memory: no stacks here.
int SlGetCallStack(void**, int, int)
{
	return 0;
}
