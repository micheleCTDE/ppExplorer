#ifndef CHECK_INCLUDED
#define CHECK_INCLUDED

#include <cstdio>

extern int g_iChecks;
extern int g_iFailures;

#define CHECK(condition) \
	do \
	{ \
		g_iChecks++; \
		if (!(condition)) \
		{ \
			g_iFailures++; \
			printf("FAILED %s(%d): %s\n",__FUNCTION__,__LINE__,#condition); \
		} \
	} \
	while (0)

/* The tests of the shell provider. The one that uses the Recycle Bin leaves a file in it, so it only runs when asked for. */
void RunShellProviderTests(bool bRecycleBin);

/* Loads the Android driver and prints the phones that it finds. */
void RunAndroidTests();

#endif
