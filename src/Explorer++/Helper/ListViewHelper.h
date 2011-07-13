#ifndef LISTVIEWHELPER_INCLUDED
#define LISTVIEWHELPER_INCLUDED

namespace NListView
{
	void	SelectItem(HWND hListView,int iItem,BOOL bSelect);
	void	SelectAllItems(HWND hListView,BOOL bSelect);
	int		InvertSelection(HWND hListView);
	void	FocusItem(HWND hListView,int iItem,BOOL bFocus);
	void	SetGridlines(HWND hListView,BOOL bEnableGridlines);
	void	SetAutoArrange(HWND hListView,BOOL bAutoArrange);
	void	ActivateOneClickSelect(HWND hListView,BOOL bActivate,UINT uHoverTime);
	void	AddRemoveExtendedStyle(HWND hListView,DWORD dwStyle,BOOL bAdd);
	void	SetBackgroundImage(HWND hListView,UINT uImage);
	void	SwapItems(HWND hListView,int iItem1,int iItem2);
	void	SwapItemsNolParam(HWND hListView,int iItem1,int iItem2);
	void	HandleInsertionMark(HWND hListView,int iItemFocus,POINT *ppt);
}

#endif