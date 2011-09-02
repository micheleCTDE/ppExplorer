#ifndef MYTREEVIEWINTERNAL_INCLUDED
#define MYTREEVIEWINTERNAL_INCLUDED

#define DEFAULT_ITEM_ALLOCATION		100

/* Timer information. */
#define DIRECTORYMODIFIED_TIMER_ID		0
#define DIRECTORYMODIFIED_TIMER_ELAPSE	500

#define DRAGEXPAND_TIMER_ID		1
#define DRAGEXPAND_TIMER_ELAPSE	800

typedef struct
{
	HWND			hTreeView;
	LPITEMIDLIST	pidlFull;
	HTREEITEM		hItem;
} TreeViewInfo_t;

int CALLBACK CompareItemsStub(LPARAM lParam1,LPARAM lParam2,LPARAM lParamSort);

#endif