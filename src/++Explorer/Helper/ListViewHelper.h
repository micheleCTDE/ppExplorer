#ifndef LISTVIEWHELPER_INCLUDED
#define LISTVIEWHELPER_INCLUDED

namespace NListView
{
	void	ActivateOneClickSelect(HWND hListView,BOOL bActivate,UINT uHoverTime);
	void	HandleInsertionMark(HWND hListView,int iItemFocus,POINT *ppt);
	int		InvertSelection(HWND hListView);
	void	SetAutoArrange(HWND hListView,BOOL bAutoArrange);
	void	SetBackgroundImage(HWND hListView,UINT uImage);
	void	SwapItems(HWND hListView,int iItem1,int iItem2);
	void	SwapItemsNolParam(HWND hListView,int iItem1,int iItem2);

	// Inline functions
	void	FocusItem(HWND hListView,int iItem,bool bFocus);
	bool	IsItemSelected(HWND hListView,int iItem);
	void	SelectAllItems(HWND hListView,bool bSelect);
	void	SelectItem(HWND hListView,int iItem,bool bSelect);
}


// ----- Inline functions definition -----
inline void NListView::FocusItem(HWND hListView,int iItem,bool bFocus)
{
	ListView_SetItemState(hListView,iItem,(bFocus ? LVIS_FOCUSED : 0),LVIS_FOCUSED);
}

inline bool	NListView::IsItemSelected(HWND hListView,int iItem)
{
	return (ListView_GetItemState(hListView,iItem,LVIS_SELECTED)==LVIS_SELECTED);
}

inline void NListView::SelectItem(HWND hListView,int iItem,bool bSelect)
{
	ListView_SetItemState(hListView,iItem,(bSelect ? LVIS_SELECTED : 0),LVIS_SELECTED);
}

inline void NListView::SelectAllItems(HWND hListView,bool bSelect)
{
	SendMessage(hListView,WM_SETREDRAW,FALSE,0);
	ListView_SetItemState(hListView,-1,(bSelect ? LVIS_SELECTED : 0),LVIS_SELECTED);
	SendMessage(hListView,WM_SETREDRAW,TRUE,0);
}

#endif