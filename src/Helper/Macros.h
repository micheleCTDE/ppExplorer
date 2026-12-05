#ifndef MACROS_INCLUDED
#define MACROS_INCLUDED

// --- Macros ---
#define EMPTY_STRING _T("")
#define SIZEOF_ARRAY(array)	(sizeof(array)/sizeof(array[0]))


// --- Constant values ---
enum
{
	SIZE_KB=1<<10,  //	     1024
	SIZE_MB=1<<20,  //    1048576
	SIZE_GB=1<<30   // 1073741824
};


#endif