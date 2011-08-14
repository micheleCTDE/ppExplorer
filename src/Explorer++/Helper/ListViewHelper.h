#ifndef LISTVIEWHELPER_INCLUDED
#define LISTVIEWHELPER_INCLUDED

namespace NListView
{
	void	ActivateOneClickSelect(HWND hListView,BOOL bActivate,UINT uHoverTime);
	void	FocusItem(HWND hListView,int iItem,BOOL bFocus);
	int		GetColumnCount(HWND hListView);
	void	HandleInsertionMark(HWND hListView,int iItemFocus,POINT *ppt);
	int		InvertSelection(HWND hListView);
	void	SelectAllItems(HWND hListView,const bool bSelect);
	void	SelectItem(HWND hListView,int iItem,BOOL bSelect);
	void	SetAutoArrange(HWND hListView,BOOL bAutoArrange);
	void	SetBackgroundImage(HWND hListView,UINT uImage);
	void	SetGridlines(HWND hListView,BOOL bEnableGridlines);
	void	SwapItems(HWND hListView,int iItem1,int iItem2);
	void	SwapItemsNolParam(HWND hListView,int iItem1,int iItem2);
}

#endif