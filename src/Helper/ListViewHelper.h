#ifndef LISTVIEWHELPER_INCLUDED
#define LISTVIEWHELPER_INCLUDED

namespace NListView
{
	void	HandleInsertionMark(HWND hListView,int iItemFocus,POINT *ppt);
	int		InvertSelection(HWND hListView);
	void	SetAutoArrange(HWND hListView,BOOL bAutoArrange);
	void	SwapItems(HWND hListView,int iItem1,int iItem2);
	void	SwapItemsNolParam(HWND hListView,int iItem1,int iItem2);

	// Inline functions
	void	EditItemLabel(HWND hListView,int iItem);
	void	FocusItem(HWND hListView,int iItem,bool bFocus);
	bool	IsItemSelected(HWND hListView,int iItem);
	void	SelectAllItems(HWND hListView,bool bSelect);
	void	SelectItem(HWND hListView,int iItem,bool bSelect);
}


// ----- Inline functions definition -----
/* Puts the item into label edit mode. The item is made the only selected item first, since renaming is only allowed for the
selected item, and the list view needs the focus for the edit to start. */
inline void NListView::EditItemLabel(HWND hListView,int iItem)
{
	SetFocus(hListView);
	SelectAllItems(hListView,false);
	FocusItem(hListView,iItem,true);
	SelectItem(hListView,iItem,true);
	ListView_EnsureVisible(hListView,iItem,FALSE);
	ListView_EditLabel(hListView,iItem);
}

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