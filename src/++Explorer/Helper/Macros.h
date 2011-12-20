#ifndef MACROS_INCLUDED
#define MACROS_INCLUDED

// --- Macros ---
#define EMPTY_STRING _T("")
#define SIZEOF_ARRAY(array)	(sizeof(array)/sizeof(array[0]))


// --- Constant values ---
enum
{
	SIZE_KB=	    1024,
	SIZE_MB=   1048576,
	SIZE_GB=1073741824
};


// --- Templates ---
template <class C>
void ReleasePointer(C *&pointer)
{
	if (pointer)
	{
		pointer->Release();
		pointer=NULL;
	}
}

#endif