#include "stdafx.h"
#include "../Helper/ContextMenuManager.h"
#include "../Helper/Helper.h"
#include "../Helper/iDataObject.h"
#include "../Helper/ListViewHelper.h"
#include "../Helper/Macros.h"
#include "++Explorer.h"
#include "MassRenameDialog.h"
#include "SetFileAttributesDialog.h"


LRESULT CALLBACK	ListViewSubclassProcStub(HWND ListView,UINT msg,WPARAM wParam,LPARAM lParam);
LRESULT CALLBACK	ListViewEditProcStub(HWND hwnd,UINT uMsg,WPARAM wParam,LPARAM lParam,UINT_PTR uIdSubclass,DWORD_PTR dwRefData);

LRESULT	(CALLBACK *DefaultListViewProc)(HWND,UINT,WPARAM,LPARAM);

HWND Explorerplusplus::CreateListView(HWND hParent,DWORD Style)
{
	HWND hListView=CreateWindow(WC_LISTVIEW,EMPTY_STRING,Style,0,0,0,0,hParent,NULL,
															GetModuleHandle(0),NULL);
	// Set the extended hListView styles. These styles can't be set properly with CreateWindowEx()
	SendMessage(hListView,LVM_SETEXTENDEDLISTVIEWSTYLE,0,LVS_EX_INFOTIP|LVS_EX_DOUBLEBUFFER);
	
	IImageList *pImageList;
	SHGetImageList(SHIL_SMALL,IID_IImageList,(void **)&pImageList);
	ListView_SetImageList(hListView,(HIMAGELIST)pImageList,LVSIL_SMALL);
	pImageList->Release();

	SetWindowTheme(hListView,L"Explorer",NULL);
	return hListView;
}

LRESULT CALLBACK ListViewSubclassProcStub(HWND ListView,UINT msg,WPARAM wParam,LPARAM lParam)
{
	ListViewInfo_t	*plvi = NULL;
	Explorerplusplus		*pContainer = NULL;

	plvi = (ListViewInfo_t *)GetWindowLongPtr(ListView,GWLP_USERDATA);

	pContainer = (Explorerplusplus *)plvi->pContainer;

	/* Jump across to the member window function (will handle all requests). */
	return pContainer->ListViewSubclassProc(ListView,msg,wParam,lParam);
}

LRESULT CALLBACK Explorerplusplus::ListViewSubclassProc(HWND ListView,UINT msg,WPARAM wParam,LPARAM lParam)
{
	switch(msg)
	{
		case WM_MENUSELECT:
			SendMessage(m_hContainer,WM_MENUSELECT,wParam,lParam);
			break;

		case WM_SETFOCUS:
			m_hLastActiveWindow = ListView;
			HandleToolbarItemStates();
			break;

		case WM_LBUTTONDOWN:
			return OnListViewLButtonDown(wParam,lParam);
			break;

		case WM_RBUTTONDOWN:
			if((wParam & MK_RBUTTON) && !(wParam & MK_LBUTTON)
				&& !(wParam & MK_MBUTTON))
			{
				LV_HITTESTINFO lvhti;

				lvhti.pt.x	= LOWORD(lParam);
				lvhti.pt.y	= HIWORD(lParam);

				/* Test to see if the mouse click was
				on an item or not. */
				ListView_HitTest(m_hActiveListView,&lvhti);

				HDC hdc;
				TCHAR szText[MAX_PATH];
				RECT rc;
				SIZE sz;
				UINT uViewMode;
				m_pShellBrowser[m_iCurrTabId]->GetCurrentViewMode(&uViewMode);
				if(uViewMode == VM_LIST)
				{
					if(!(lvhti.flags & LVHT_NOWHERE) && lvhti.iItem != -1)
					{
						ListView_GetItemRect(m_hActiveListView,lvhti.iItem,&rc,LVIR_LABEL);
						ListView_GetItemText(m_hActiveListView,lvhti.iItem,0,szText,MAX_PATH);

						hdc = GetDC(m_hActiveListView);
						GetTextExtentPoint32(hdc,szText,lstrlen(szText),&sz);
						ReleaseDC(m_hActiveListView,hdc);

						rc.right = rc.left + sz.cx;

						if(!PtInRect(&rc,lvhti.pt))
						{
							m_bBlockNext = TRUE;
						}
					}
				}

				if(!(lvhti.flags & LVHT_NOWHERE))
				{
					m_bDragAllowed = TRUE;
				}
			}
			break;

		case WM_RBUTTONUP:
			m_bDragCancelled = FALSE;
			m_bDragAllowed = FALSE;

			m_bBlockNext = FALSE;
			break;

		case WM_MBUTTONDOWN:
			OnListViewMButtonDown(wParam,lParam);
			break;

		case WM_MBUTTONUP:
			OnListViewMButtonUp(wParam,lParam);
			break;

		/* If no item is currently been dragged, and the last drag
		has not just finished (i.e. item was dragged, but was cancelled
		with escape, but mouse button is still down), and when the right
		mouse button was clicked, it was over an item, start dragging. */
		case WM_MOUSEMOVE:
			{
				m_bBlockNext = FALSE;
				if(!m_bDragging && !m_bDragCancelled && m_bDragAllowed)
				{
					if((wParam & MK_RBUTTON) && !(wParam & MK_LBUTTON)
						&& !(wParam & MK_MBUTTON))
					{
						NMLISTVIEW nmlv;
						POINT pt;
						DWORD dwPos;
						HRESULT hr;

						dwPos = GetMessagePos();
						pt.x = GET_X_LPARAM(dwPos);
						pt.y = GET_Y_LPARAM(dwPos);
						MapWindowPoints(HWND_DESKTOP,m_hActiveListView,&pt,1);

						LV_HITTESTINFO lvhti;

						lvhti.pt = pt;

						/* Test to see if the mouse click was
						on an item or not. */
						ListView_HitTest(m_hActiveListView,&lvhti);

						if(!(lvhti.flags & LVHT_NOWHERE) && ListView_GetSelectedCount(m_hActiveListView) > 0)
						{
							nmlv.iItem = 0;
							nmlv.ptAction = pt;

							hr = OnListViewBeginDrag((LPARAM)&nmlv,DRAG_TYPE_RIGHTCLICK);

							if(hr == DRAGDROP_S_CANCEL)
							{
								m_bDragCancelled = TRUE;
							}
						}
					}
				}
			}
			break;

		case WM_MOUSEWHEEL:
			if(OnMouseWheel(MOUSEWHEEL_SOURCE_LISTVIEW,wParam,lParam))
			{
				return 0;
			}
			break;

		case WM_NOTIFY:
			switch(((LPNMHDR)lParam)->code)
			{
			case HDN_BEGINDRAG:
				return false;
				break;

			case HDN_ENDDRAG:
				{
					NMHEADER *pnmHeader=(NMHEADER*)lParam;

					if (pnmHeader->iItem!=pnmHeader->pitem->iOrder)
					{
						std::list<Column_t> ActiveColumnList;
						m_pActiveShellBrowser->ExportCurrentColumns(ActiveColumnList);

						std::list<Column_t>::iterator itrStartCol=GetColumnFromLVPosition(ActiveColumnList,pnmHeader->iItem);
						if (itrStartCol!=ActiveColumnList.end())
						{
							Column_t movedColumn=*itrStartCol;
							ActiveColumnList.erase(itrStartCol);

							std::list<Column_t>::iterator itrEndCol=GetColumnFromLVPosition(ActiveColumnList,pnmHeader->pitem->iOrder);
							ActiveColumnList.insert(itrEndCol,movedColumn);
							m_pActiveShellBrowser->ImportColumns(ActiveColumnList,true);
							RefreshCurrentTab();
							return true;
						}
					}
				}
				break;
			}
			break;
	}

	return CallWindowProc(DefaultListViewProc,ListView,msg,wParam,lParam);
}

LRESULT Explorerplusplus::OnListViewLButtonDown(WPARAM wParam,LPARAM lParam)
{
	LV_HITTESTINFO HitTestInfo;

	HitTestInfo.pt.x	= LOWORD(lParam);
	HitTestInfo.pt.y	= HIWORD(lParam);

	/* Test to see if the mouse click was
	on an item or not. */
	ListView_HitTest(m_hActiveListView,&HitTestInfo);

	/* If the mouse click was not on an item,
	then assume we are counting down the number
	of items selected. */
	if(HitTestInfo.flags == LVHT_NOWHERE)
	{
		m_bSelectionFromNowhere = TRUE;

		if(!(wParam & MK_CONTROL) && m_nSelected > 1)
			m_bCountingDown = TRUE;
	}
	else
	{
		m_bSelectionFromNowhere = FALSE;
	}

	return CallWindowProc(DefaultListViewProc,m_hActiveListView,WM_LBUTTONDOWN,wParam,lParam);
}

void Explorerplusplus::OnListViewMButtonDown(WPARAM wParam,LPARAM lParam)
{
	LV_HITTESTINFO ht;

	ht.pt.x = LOWORD(lParam);
	ht.pt.y = HIWORD(lParam);

	ListView_HitTest(m_hActiveListView,&ht);

	if(ht.flags != LVHT_NOWHERE && ht.iItem != -1)
	{
		m_ListViewMButtonItem = ht.iItem;

		ListView_SetItemState(m_hActiveListView,ht.iItem,LVIS_FOCUSED,LVIS_FOCUSED);
	}
	else
	{
		m_ListViewMButtonItem = -1;
	}
}

void Explorerplusplus::OnListViewMButtonUp(WPARAM wParam,LPARAM lParam)
{
	LV_HITTESTINFO	ht;
	ht.pt.x=LOWORD(lParam);
	ht.pt.y=HIWORD(lParam);
	ListView_HitTest(m_hActiveListView,&ht);

	if (ht.flags!=LVHT_NOWHERE && ht.iItem!=-1)
	{
		/* Only open an item if it was the one on which the middle mouse button was
		initially clicked on. */
		if (ht.iItem==m_ListViewMButtonItem)
		{
			IShellFolder *pDesktopFolder;
			HRESULT hr=SHGetDesktopFolder(&pDesktopFolder);
			if (SUCCEEDED(hr))
			{
				LPITEMIDLIST pidl=m_pActiveShellBrowser->QueryCurrentDirectoryIdl();
				IShellFolder *pShellFolder;
				hr=pDesktopFolder->BindToObject(pidl,NULL,IID_IShellFolder,(LPVOID *)&pShellFolder);
				if (!SUCCEEDED(hr))
					hr=SHGetDesktopFolder(&pShellFolder);

				if (SUCCEEDED(hr))
				{
					LPITEMIDLIST ridl=m_pActiveShellBrowser->QueryItemRelativeIdl(ht.iItem);
					SFGAOF uAttributes=SFGAO_FOLDER|SFGAO_STREAM|SFGAO_LINK;
					hr=pShellFolder->GetAttributesOf(1,(LPCITEMIDLIST *)&ridl,&uAttributes);
					if (SUCCEEDED(hr))
					{
						if ((uAttributes & SFGAO_FOLDER) && !(uAttributes & SFGAO_STREAM))
						{
							// Folder, no zip file
							STRRET str;
							TCHAR szParsingPath[MAX_PATH];
							pShellFolder->GetDisplayNameOf(ridl,SHGDN_FORPARSING,&str);
							StrRetToBuf(&str,ridl,szParsingPath,MAX_PATH);
							bool bSwitch=(GetKeyState(VK_CONTROL) & 0x80)? true : false;
							BrowseFolder(szParsingPath,SBSP_ABSOLUTE,TRUE,bSwitch,FALSE);
						}
						else if (uAttributes & SFGAO_LINK)
						{
							/* This item is a shortcut. */
							TCHAR	szItemPath[MAX_PATH];
							TCHAR	szTargetPath[MAX_PATH];
							LPITEMIDLIST pidlComplete=ILCombine(pidl,ridl);
							GetDisplayName(pidlComplete,szItemPath,SHGDN_FORPARSING);

							hr=NFileOperations::ResolveLink(m_hContainer,0,szItemPath,szTargetPath,SIZEOF_ARRAY(szTargetPath));
							if (hr==S_OK)
							{
								// Link resolved. Now try to open the parent folder of the destination
								if (PathRemoveFileSpec(szTargetPath))
								{
									if (GetKeyState(VK_CONTROL) & 0x80)
									{
										// Open in new tab 
										OpenItem(szTargetPath,TRUE,FALSE);
									}
									else if (GetKeyState(VK_SHIFT) & 0x80)
									{
										// Open in new window
										OpenItem(szTargetPath,FALSE,TRUE);
									}
									else
									{
										// Open in current tab
										OpenItem(szTargetPath,FALSE,FALSE);
									}
								}
							}
							CoTaskMemFree(pidlComplete);
						}
					}
					CoTaskMemFree(ridl);
					pShellFolder->Release();
				}
				CoTaskMemFree(pidl);
				pDesktopFolder->Release();
			}
		}
	}
	else
	{
		if (GetKeyState(VK_MENU) & 0x80)
			m_pMyTreeView->ToggleSelectedNode();
	}
}

LRESULT Explorerplusplus::OnListViewKeyDown(LPARAM lParam)
{
	LV_KEYDOWN *lv_key=lv_key=(LV_KEYDOWN *)lParam;

	switch(lv_key->wVKey)
	{
		case VK_RETURN:
			OpenAllSelectedItems();
			break;

		case VK_DELETE:
			OnListViewFileDelete();
			break;

		case VK_BACK:
			if ((GetKeyState(VK_CONTROL) & 0x80) && !(GetKeyState(VK_SHIFT) & 0x80) &&
					!(GetKeyState(VK_MENU) & 0x80))
			{
				LPITEMIDLIST pidl = NULL;
				TCHAR szRoot[MAX_PATH];

				pidl = m_pActiveShellBrowser->QueryCurrentDirectoryIdl();

				GetDisplayName(pidl,szRoot,SHGDN_FORPARSING);
				PathStripToRoot(szRoot);

				/* Go to the root of this directory. */
				BrowseFolder(szRoot,
					SBSP_ABSOLUTE|SBSP_SAMEBROWSER);

				CoTaskMemFree(pidl);
			}
			else
			{
				OnNavigateUp();
			}
			break;

		case 'A':
			if((GetKeyState(VK_CONTROL) & 0x80) &&
			!(GetKeyState(VK_SHIFT) & 0x80) &&
			!(GetKeyState(VK_MENU) & 0x80))
			{
				m_bCountingUp = TRUE;
				NListView::SelectAllItems(m_hActiveListView,true);
				SetFocus(m_hActiveListView);
			}
			break;

		case 'C':
			if((GetKeyState(VK_CONTROL) & 0x80) &&
			!(GetKeyState(VK_SHIFT) & 0x80) &&
			!(GetKeyState(VK_MENU) & 0x80))
				OnListViewCopy(TRUE);
			break;

		case 'I':
			if((GetKeyState(VK_CONTROL) & 0x80) &&
			!(GetKeyState(VK_SHIFT) & 0x80) &&
			!(GetKeyState(VK_MENU) & 0x80))
			{
				m_bInverted = TRUE;
				m_nSelectedOnInvert = m_nSelected;
				NListView::InvertSelection(m_hActiveListView);
				SetFocus(m_hActiveListView);
			}
			break;

		case 'V':
			if((GetKeyState(VK_CONTROL) & 0x80) &&
			!(GetKeyState(VK_SHIFT) & 0x80) &&
			!(GetKeyState(VK_MENU) & 0x80))
				OnListViewPaste();
			break;

		case 'X':
			if((GetKeyState(VK_CONTROL) & 0x80) &&
			!(GetKeyState(VK_SHIFT) & 0x80) &&
			!(GetKeyState(VK_MENU) & 0x80))
				OnListViewCopy(FALSE);
			break;
	}

	return 0;
}

void Explorerplusplus::OnListViewItemChanged(LPARAM lParam)
{
	NMLISTVIEW	*ItemChanged = NULL;
	int			iObjectIndex;
	BOOL		Selected;

	ItemChanged = (NM_LISTVIEW FAR *)lParam;

	iObjectIndex = DetermineListViewObjectIndex(ItemChanged->hdr.hwndFrom);

	if(iObjectIndex == -1)
		return;

	if(m_pShellBrowser[iObjectIndex]->QueryDragging())
		return;

	if(ItemChanged->uChanged == LVIF_STATE &&
		((LVIS_STATEIMAGEMASK & ItemChanged->uNewState) >> 12) != 0 &&
		((LVIS_STATEIMAGEMASK & ItemChanged->uOldState) >> 12) != 0)
	{
		if(ListView_GetCheckState(m_hListView[iObjectIndex],ItemChanged->iItem))
		{
			NListView::SelectItem(m_hListView[iObjectIndex],ItemChanged->iItem,TRUE);
		}
		else
		{
			NListView::SelectItem(m_hListView[iObjectIndex],ItemChanged->iItem,FALSE);
		}

		return;
	}

	if((ItemChanged->uNewState & LVIS_SELECTED) &&
	(ItemChanged->uOldState & LVIS_SELECTED))
		return;

	/* Only proceed if an item was selected or deselected. */
	if(ItemChanged->uNewState & LVIS_SELECTED)
		Selected = TRUE;
	else if(ItemChanged->uOldState & LVIS_SELECTED)
		Selected  = FALSE;
	else
		return;

	if(Selected)
	{
		if(ListView_GetCheckState(m_hListView[iObjectIndex],ItemChanged->iItem) == 0)
			ListView_SetCheckState(m_hListView[iObjectIndex],ItemChanged->iItem,TRUE);
	}
	else
	{
		if(ListView_GetCheckState(m_hListView[iObjectIndex],ItemChanged->iItem) != 0)
			ListView_SetCheckState(m_hListView[iObjectIndex],ItemChanged->iItem,FALSE);
	}

	/* Only update internal selection info
	if the listview that sent the change
	notification is active. */
	if(iObjectIndex == m_iCurrTabId)
	{
		if(Selected)
		{
			m_nSelected++;

			if(m_nSelected == ListView_GetItemCount(m_hActiveListView))
				m_bCountingUp = FALSE;
		}
		else
		{
			m_nSelected--;

			if(m_nSelected <= 1)
				m_bCountingDown = FALSE;
		}
	}

	m_pShellBrowser[iObjectIndex]->UpdateFileSelectionInfo(
	(int)ItemChanged->lParam,Selected);

	if((ListView_GetItemCount(m_hActiveListView) - m_nSelected) == m_nSelectedOnInvert)
		m_bInverted = FALSE;

	if(m_bCountingUp || m_bCountingDown || m_bInverted)
		return;

	HandleStatusText();
	HandleToolbarItemStates();
}

int Explorerplusplus::DetermineListViewObjectIndex(HWND hListView)
{
	ListViewInfo_t *plvi=(ListViewInfo_t*)GetWindowLongPtr(hListView,GWLP_USERDATA);
	if (plvi->iObjectIndex<MAX_TABS && m_bTabsMap[plvi->iObjectIndex])
		return plvi->iObjectIndex;
	return -1;
}

LRESULT CALLBACK ListViewEditProcStub(HWND hwnd,UINT uMsg,
WPARAM wParam,LPARAM lParam,UINT_PTR uIdSubclass,DWORD_PTR dwRefData)
{
	Explorerplusplus *pContainer = (Explorerplusplus *)dwRefData;

	return pContainer->ListViewEditProc(hwnd,uMsg,wParam,lParam);
}

LRESULT CALLBACK Explorerplusplus::ListViewEditProc(HWND hwnd,UINT Msg,WPARAM wParam,LPARAM lParam)
{
	switch(Msg)
	{
	/* Can't pick up tab and return keys properly
	(blocked by edit control using WM_GETDLGMESSAGE).
	So, send custom message instead. */
	case WM_USER_KEYDOWN:
		m_bRenamingBeginRename = FALSE;
		switch(wParam)
		{
		case VK_F2:
			{
				/* Using F2 cycles between:
				   1) file name only
				   2) file name + extension 
				   3) file extension only */

				TCHAR szFileName[MAX_PATH];
				BOOL bExtensionFound = FALSE;
				int i;

				SendMessage(hwnd,WM_GETTEXT,
					(WPARAM)SIZEOF_ARRAY(szFileName),
					(LPARAM)szFileName);

				for(i = lstrlen(szFileName) - 1;i >= 0;i--)
				{
					if(szFileName[i] == '.')
					{
						bExtensionFound = TRUE;
						break;
					}
				}

				if(bExtensionFound)
				{
					if(m_RenamingEditingStage == LISTVIEW_RENAME_FILENAME)
					{
						m_RenamingEditingStage = LISTVIEW_RENAME_ENTIRE;
						SendMessage(hwnd,EM_SETSEL,0,-1);
					}
					else if(m_RenamingEditingStage == LISTVIEW_RENAME_EXTENSION)
					{
						m_RenamingEditingStage = LISTVIEW_RENAME_FILENAME;
						SendMessage(hwnd,EM_SETSEL,0,i);
					}
					else if(m_RenamingEditingStage == LISTVIEW_RENAME_ENTIRE)
					{
						m_RenamingEditingStage = LISTVIEW_RENAME_EXTENSION;
						SendMessage(hwnd,EM_SETSEL,i + 1,lstrlen(szFileName));
					}
				}
			}
			break;

		case VK_TAB:
			{
				int iSel;
				int iNewSel;
				int nItems;

				iSel = ListView_GetNextItem(GetParent(hwnd),-1,LVNI_ALL|LVNI_SELECTED);
				NListView::SelectItem(GetParent(hwnd),iSel,FALSE);

				nItems = ListView_GetItemCount(GetParent(hwnd));

				if (lParam == 0)
				{
					// Tab -> move to next file
					if(iSel == (nItems - 1))
						iNewSel = 0;
					else
						iNewSel = iSel + 1;
				}
				else
				{
					// Shift+Tab -> move to previous file
					if(iSel == 0) 
						iNewSel = nItems - 1;
					else
						iNewSel = iSel - 1;
				}

				ListView_EditLabel(GetParent(hwnd),iNewSel);

				return 0;
			}
			break;
		}
		break;

	case EM_SETSEL:
		{
			if(m_bRenamingBeginRename)
			{
				TCHAR	szFileName[MAX_PATH];
				BOOL	bExtensionFound = FALSE;
				int		i;

				SendMessage(hwnd,WM_GETTEXT,
					(WPARAM)SIZEOF_ARRAY(szFileName),
					(LPARAM)szFileName);

				for(i = lstrlen(szFileName) - 1;i >= 0;i--)
				{
					if(szFileName[i] == '.')
					{
						bExtensionFound = TRUE;
						break;
					}
				}

				/* (wParam represents the lower bound; lParam
				    the upper bound. Modify them so that all the
				    items text is selected, except for any extension) */
				m_RenamingEditingStage = LISTVIEW_RENAME_FILENAME;
	
				if(bExtensionFound)
				{
					wParam = 0;
					lParam = i;
				}
			}
		}
		break;
	}

	return DefSubclassProc(hwnd,Msg,wParam,lParam);
}

BOOL Explorerplusplus::OnListViewBeginLabelEdit(LPARAM lParam)
{
	HWND			hEdit;
	NMLVDISPINFO	*pnmdi = NULL;

	if(!IsRenamePossible())
		return TRUE;

	pnmdi = (NMLVDISPINFO *)lParam;

	hEdit = ListView_GetEditControl(m_hActiveListView);

	/* Subclass the edit window. The only reason this is
	done is so that when the listview item is put into
	edit mode, any extension the file has will not be
	selected along with the rest of the text. Although
	selection works directly from here in Windows Vista,
	it does not work in Windows XP. */
	SetWindowSubclass(hEdit,ListViewEditProcStub,0,(DWORD_PTR)this);

	m_iItemEditing = pnmdi->item.iItem;

	m_bListViewRenaming = TRUE;
	m_bRenamingBeginRename = TRUE;

	return FALSE;
}

bool Explorerplusplus::OnListViewEndLabelEdit(LPARAM lParam)
{
	NMLVDISPINFO	*pdi = NULL;
	LVITEM			*pItem = NULL;
	TCHAR			NewFileName[MAX_PATH + 1];
	TCHAR			OldFileName[MAX_PATH + 1];
	TCHAR			CurrentDirectory[MAX_PATH];
	TCHAR			OldName[MAX_PATH];
	TCHAR			szTemp[128];
	TCHAR			szError[256];
	TCHAR			szTitle[256];
	DWORD			dwAttributes;
	bool			bRet;

	pdi = (NMLVDISPINFO *) lParam;
	pItem = &pdi->item;

	m_bListViewRenaming = FALSE;

	/* Did the user cancel the editing? */
	if(pItem->pszText == NULL)
		return FALSE;

	/* Handle drive label rename. Do not need to check for invalid characters 
	and can also accept empty strings */
	if (m_bRenamingDrive)
	{
		m_pActiveShellBrowser->QueryDisplayName(pItem->iItem,SIZEOF_ARRAY(OldName),OldName);

		PathRemoveBlanks(pItem->pszText);
		
		bRet=false;
		if (lstrlen(OldName) >= 4)
		{
			TCHAR szDrive[10];
	
			/* Get the drive letter in the form of D:
			"OldName" format is "label (D:)" where D is the drive letter */
			StringCchCopy(szDrive,3,&OldName[lstrlen(OldName)-3]);
			PathAddBackslash(szDrive);
		
			/* The new label may contain the drive letter at the end 
			(i.e. "newlabel (D:)". To avoid duplicates, remove the drive letter
			part if needed (i.e. the last 4 characters of OldName and pItem->iItem
			are identicals)*/
			if (lstrlen(pItem->pszText) >= 4 &&
			    wcsncmp(&OldName[lstrlen(OldName)-4],
						&pItem->pszText[lstrlen(pItem->pszText)-4],4) == 0)
			{
				pItem->pszText[lstrlen(pItem->pszText)-4]=L'\0';
				PathRemoveBlanks(pItem->pszText);
			}

			bRet=(SetVolumeLabel(szDrive,pItem->pszText)==TRUE);
		}

		/* If the file was not renamed, show an error message. */
		if (!bRet)
		{
			LoadString(g_hLanguageModule,IDS_FILERENAMEERROR,szTemp,
			SIZEOF_ARRAY(szTemp));

			MessageBox(m_hContainer,szTemp,NExplorerplusplus::WINDOW_NAME,
				MB_ICONWARNING|MB_OK);
		}
		return bRet;
	}

	/* Is the new filename empty? */
	if(lstrcmp(pItem->pszText,EMPTY_STRING) == 0)
		return FALSE;

	/*
	Deny file names ending with a dot, as they are just
	synonyms for the same file without any dot(s).
	For example:
	C:\Hello.txt
	C:\Hello.txt....
	refer to exactly the same file.
	
	Taken from the web site referenced below:
	"Do not end a file or directory name with a trailing
	space or a period. Although the underlying file system
	may support such names, the operating system does not.
	However, it is acceptable to start a name with a period."	
	*/
	if(pItem->pszText[lstrlen(pItem->pszText) - 1] == '.')
		return FALSE;

	/*
	The following characters are NOT allowed
	within a file name:
	\/:*?"<>|

	See: http://msdn.microsoft.com/en-us/library/aa365247.aspx
	*/
	if(StrChr(pItem->pszText,'\\') != NULL ||
		StrChr(pItem->pszText,'/') != NULL ||
		StrChr(pItem->pszText,':') != NULL ||
		StrChr(pItem->pszText,'*') != NULL ||
		StrChr(pItem->pszText,'?') != NULL ||
		StrChr(pItem->pszText,'"') != NULL ||
		StrChr(pItem->pszText,'<') != NULL ||
		StrChr(pItem->pszText,'>') != NULL ||
		StrChr(pItem->pszText,'|') != NULL)
	{
		LoadString(g_hLanguageModule,IDS_ERR_FILENAMEINVALID,
			szError,SIZEOF_ARRAY(szError));
		LoadString(g_hLanguageModule,IDS_ERR_FILENAMEINVALID_MSGTITLE,
			szTitle,SIZEOF_ARRAY(szTitle));

		MessageBox(m_hContainer,szError,szTitle,MB_ICONERROR);

		return 0;
	}

	m_pActiveShellBrowser->QueryCurrentDirectory(MAX_PATH,CurrentDirectory);
	StringCchCopy(NewFileName,SIZEOF_ARRAY(NewFileName),CurrentDirectory);
	StringCchCopy(OldFileName,SIZEOF_ARRAY(OldFileName),CurrentDirectory);

	m_pActiveShellBrowser->QueryDisplayName(pItem->iItem,SIZEOF_ARRAY(OldName),OldName);
	PathAppend(OldFileName,OldName);

	// Remove leading and trailing spaces in new filename
	std::wstring wText = pItem->pszText;
	TrimString(wText,_T(" "));

	BOOL bRes=PathAppend(NewFileName,wText.c_str());
	if (!bRes)
		return 0;

	dwAttributes = m_pActiveShellBrowser->QueryFileAttributes(pItem->iItem);

	CFileActionHandler::RenamedItem_t RenamedItem;
	RenamedItem.strOldFilename = OldFileName;
	RenamedItem.strNewFilename = NewFileName;

	std::list<CFileActionHandler::RenamedItem_t> RenamedItemList;
	RenamedItemList.push_back(RenamedItem);
	bRet=m_FileActionHandler.RenameFiles(RenamedItemList);

	/* If the file was not renamed, show an error message. */
	if (!bRet)
	{
		LoadString(g_hLanguageModule,IDS_FILERENAMEERROR,szTemp,
		SIZEOF_ARRAY(szTemp));

		MessageBox(m_hContainer,szTemp,NExplorerplusplus::WINDOW_NAME,
			MB_ICONWARNING|MB_OK);
	}

	return bRet;
}

void Explorerplusplus::OnListViewGetDisplayInfo(LPARAM lParam)
{
	NMLVDISPINFO	*pnmv = NULL;
	LVITEM			*plvItem = NULL;
	NMHDR			*nmhdr = NULL;
	int				iIndex = 0;
	TCITEM			tcItem;
	int				nTabsProcessed = 0;
	int				nTabs;

	pnmv = (NMLVDISPINFO *)lParam;

	plvItem = &pnmv->item;
	nmhdr = &pnmv->hdr;

	nTabs = TabCtrl_GetItemCount(m_hTabCtrl);

	// Find the tab associated with this call
	while ((nmhdr->hwndFrom != m_hListView[iIndex])  && nTabsProcessed < nTabs)
	{
		tcItem.mask = TCIF_PARAM;
		TabCtrl_GetItem(m_hTabCtrl,nTabsProcessed,&tcItem);

		iIndex = (int)tcItem.lParam;

		nTabsProcessed++;
	}

	m_pShellBrowser[iIndex]->OnListViewGetDisplayInfo(lParam);

	return;
}

void Explorerplusplus::OnListViewColumnClick(LPARAM lParam)
{
	NMLISTVIEW *pnmlv = NULL;

	pnmlv = (NMLISTVIEW *)lParam;

	m_pActiveShellBrowser->ColumnClicked(pnmlv->iSubItem);

	return;
}

void Explorerplusplus::OnListViewRClick(HWND hParent,POINT *pCursorPos)
{
	/* It may be possible for the active tab/folder
	to change while the menu is been shown (e.g. if
	not handled correctly, the back/forward buttons
	on a mouse will change the directory without
	destroying the popup menu).
	If this happens, the shell browser used will not
	stay constant throughout this function, and will
	cause various problems (e.g. changing from a
	computer where new items can be created to one
	where they cannot while the popup menu is still
	active will cause the 'new' entry to stay on the
	menu incorrectly).
	Due to the possibility of unforseen problems,
	this function should NOT access the current
	shell browser once the menu has been destroyed. */

	SetForegroundWindow(m_hContainer);

	if((GetKeyState(VK_SHIFT) & 0x80) &&
		!(GetKeyState(VK_CONTROL) & 0x80) &&
		!(GetKeyState(VK_MENU) & 0x80))
	{
		LVHITTESTINFO lvhti;

		lvhti.pt = *pCursorPos;
		ScreenToClient(m_hActiveListView,&lvhti.pt);
		ListView_HitTest(m_hActiveListView,&lvhti);

		if(!(lvhti.flags & LVHT_NOWHERE) && lvhti.iItem != -1)
		{
			if(ListView_GetItemState(m_hActiveListView,lvhti.iItem,LVIS_SELECTED) !=
				LVIS_SELECTED)
			{
				NListView::SelectAllItems(m_hActiveListView,false);
				NListView::SelectItem(m_hActiveListView,lvhti.iItem,TRUE);
			}
		}
	}

	if(ListView_GetSelectedCount(m_hActiveListView) == 0)
	{
		OnListViewBackgroundRClick(pCursorPos);
	}
	else
	{
		OnListViewItemRClick(pCursorPos);
	}
}

void Explorerplusplus::OnListViewBackgroundRClick(POINT *pCursorPos)
{
	HMENU hMenu = InitializeRightClickMenu();
	LPITEMIDLIST pidlDirectory = m_pActiveShellBrowser->QueryCurrentDirectoryIdl();

	LPITEMIDLIST pidlParent = ILClone(pidlDirectory);
	ILRemoveLastID(pidlParent);

	LPCITEMIDLIST pidlChildFolder = ILFindLastID(pidlDirectory);

	IShellFolder *pShellFolder = NULL;
	HRESULT hr;

	if(IsNamespaceRoot(pidlParent))
	{
		hr = SHGetDesktopFolder(&pShellFolder);
	}
	else
	{
		IShellFolder *pDesktopFolder = NULL;
		SHGetDesktopFolder(&pDesktopFolder);
		hr = pDesktopFolder->BindToObject(pidlParent,NULL,
			IID_IShellFolder,reinterpret_cast<void **>(&pShellFolder));
		pDesktopFolder->Release();
	}

	if(SUCCEEDED(hr))
	{
		IDataObject *pDataObject = NULL;
		hr = pShellFolder->GetUIObjectOf(NULL,1,&pidlChildFolder,IID_IDataObject,
			NULL,reinterpret_cast<void **>(&pDataObject));

		if(SUCCEEDED(hr))
		{
			CContextMenuManager cmm(CContextMenuManager::CONTEXT_MENU_TYPE_BACKGROUND,pidlDirectory,
				pDataObject,reinterpret_cast<IUnknown *>(this));

			cmm.ShowMenu(m_hContainer,hMenu,IDM_RCLICK_PROPERTIES,MIN_SHELL_MENU_ID,
				MAX_SHELL_MENU_ID,*pCursorPos);

			pDataObject->Release();
		}

		pShellFolder->Release();
	}

	CoTaskMemFree(pidlParent);
	CoTaskMemFree(pidlDirectory);
	DestroyMenu(hMenu);
}

HMENU Explorerplusplus::InitializeRightClickMenu(void)
{
	HMENU hMenu=GetSubMenu(LoadMenu(g_hLanguageModule,MAKEINTRESOURCE(IDR_MAINMENU_RCLICK)),0);
	MENUITEMINFO mii;

	for each(auto ViewMode in m_ViewModes)
	{
		TCHAR szTemp[64];
		LoadString(g_hLanguageModule,GetViewModeMenuStringId(ViewMode.uViewMode),
			szTemp,SIZEOF_ARRAY(szTemp));

		mii.cbSize		= sizeof(mii);
		mii.fMask		= MIIM_ID|MIIM_STRING;
		mii.wID			= GetViewModeMenuId(ViewMode.uViewMode);
		mii.dwTypeData	= szTemp;
		InsertMenuItem(hMenu,IDM_RCLICK_VIEW_PLACEHOLDER,FALSE,&mii);
	}
	DeleteMenu(hMenu,IDM_RCLICK_VIEW_PLACEHOLDER,MF_BYCOMMAND);

	mii.cbSize		= sizeof(mii);
	mii.fMask		= MIIM_SUBMENU;
	mii.hSubMenu	= m_hRClickSortBySubMenu;
	SetMenuItemInfo(hMenu,IDM_POPUP_SORTBY,FALSE,&mii);

	return hMenu;
}

void Explorerplusplus::OnListViewItemRClick(POINT *pCursorPos)
{
	int nSelected=ListView_GetSelectedCount(m_hActiveListView);
	if (nSelected>0)
	{
		std::list<LPITEMIDLIST> pidlList;
		int iItem=-1;
		while ((iItem=ListView_GetNextItem(m_hActiveListView,iItem,LVNI_SELECTED))!=-1)
			pidlList.push_back(m_pActiveShellBrowser->QueryItemRelativeIdl(iItem));

		LPITEMIDLIST pidlDirectory=m_pActiveShellBrowser->QueryCurrentDirectoryIdl();
		CFileContextMenuManager fcmm(m_hActiveListView,pidlDirectory,pidlList);
		DWORD dwFrom=FROM_LISTVIEW;
		fcmm.ShowMenu(this,MIN_SHELL_MENU_ID,MAX_SHELL_MENU_ID,pCursorPos,
									(DWORD_PTR)(&dwFrom),TRUE,GetKeyState(VK_SHIFT)&0x80);

		CoTaskMemFree(pidlDirectory);
		for each(auto pidl in pidlList)
		{
			CoTaskMemFree(pidl);
		}
	}
}

void Explorerplusplus::OnListViewHeaderRClick(POINT *pCursorPos)
{
	HMENU hMenu=CreatePopupMenu();

	std::list<Column_t> ActiveColumnList;
	m_pActiveShellBrowser->ExportCurrentColumns(ActiveColumnList);

	TCHAR szColumnText[MAX_PATH];
	MENUITEMINFO mii;
	int iItem=0;
	for each (Column_t column in ActiveColumnList)
	{
		LoadString(g_hLanguageModule,LookupColumnNameStringIndex(column.id),
					szColumnText,SIZEOF_ARRAY(szColumnText));

		if (column.bChecked)
			mii.fState=MFS_CHECKED;
		else
			mii.fState=MFS_ENABLED;

		mii.cbSize	  =sizeof(mii);
		mii.fMask	  =MIIM_STRING|MIIM_STATE|MIIM_ID;
		mii.dwTypeData=szColumnText;
		mii.wID		  =MENU_HEADER_STARTID+column.id;
		InsertMenuItem(hMenu,iItem,TRUE,&mii);
		iItem++;
	}

	TrackPopupMenu(hMenu,TPM_LEFTALIGN|TPM_RIGHTBUTTON|TPM_VERTICAL,
		pCursorPos->x,pCursorPos->y,0,m_hContainer,NULL);

	DestroyMenu(hMenu);
}

HRESULT Explorerplusplus::OnListViewBeginDrag(LPARAM lParam,DragTypes_t DragType)
{
	IDropSource			*pDropSource = NULL;
	IDragSourceHelper	*pDragSourceHelper = NULL;
	NMLISTVIEW			*pnmlv = NULL;
	POINT				pt = {0,0};
	HRESULT				hr;
	int					iDragStartObjectIndex;

	pnmlv = reinterpret_cast<NMLISTVIEW *>(lParam);

	if(ListView_GetSelectedCount(m_hActiveListView) == 0)
	{
		return E_FAIL;
	}

	LPITEMIDLIST pidlDirectory = NULL;
	std::list<LPITEMIDLIST> ItemList;
	std::list<std::wstring> FilenameList;
	int iItem = -1;

	/* Store the pidl of the current folder, as well as the relative
	pidl's of the dragged items. */
	pidlDirectory = m_pActiveShellBrowser->QueryCurrentDirectoryIdl();

	while((iItem = ListView_GetNextItem(m_hActiveListView,iItem,LVNI_SELECTED)) != -1)
	{
		ItemList.push_back(m_pActiveShellBrowser->QueryItemRelativeIdl(iItem));

		TCHAR szFullFilename[MAX_PATH];

		m_pActiveShellBrowser->QueryFullItemName(iItem,szFullFilename);

		std::wstring stringFilename(szFullFilename);

		FilenameList.push_back(stringFilename);
	}

	hr = CoCreateInstance(CLSID_DragDropHelper,NULL,CLSCTX_ALL,
		IID_IDragSourceHelper,reinterpret_cast<LPVOID *>(&pDragSourceHelper));

	if(SUCCEEDED(hr))
	{
		pDropSource=new CDropSource(DragType);

		FORMATETC ftc[2];
		STGMEDIUM stg[2];

		/* We'll export two formats:
		CF_HDROP
		CFSTR_SHELLIDLIST */
		BuildHDropList(&ftc[0],&stg[0],FilenameList);
		BuildShellIDList(&ftc[1],&stg[1],pidlDirectory,ItemList);

		IDataObject *pDataObject = NULL;
		IAsyncOperation *pAsyncOperation = NULL;
			
		hr = CreateDataObject(ftc,stg,&pDataObject,2);
		pDataObject->QueryInterface(IID_IAsyncOperation,(void **)&pAsyncOperation);

		assert(pAsyncOperation != NULL);

		/* Docs mention setting the argument to VARIANT_TRUE/VARIANT_FALSE.
		But the argument is a BOOL, so we'll go with regular TRUE/FALSE. */
		pAsyncOperation->SetAsyncMode(TRUE);

		hr = pDragSourceHelper->InitializeFromWindow(m_hActiveListView,&pt,pDataObject);

		m_pActiveShellBrowser->DragStarted(pnmlv->iItem,&pnmlv->ptAction);
		m_bDragging = TRUE;

		/* Need to remember which tab started the drag (as
		it may be different from the tab in which the drag
		finishes). */
		iDragStartObjectIndex = m_iCurrTabId;

		DWORD dwEffect;

		hr = DoDragDrop(pDataObject,pDropSource,DROPEFFECT_COPY|DROPEFFECT_MOVE|
			DROPEFFECT_LINK,&dwEffect);

		m_bDragging = FALSE;

		/* The object that starts any drag may NOT be the
		object that stops it (i.e. when a file is dragged
		between tabs). Therefore, need to tell the object
		that STARTED dragging that dragging has stopped. */
		m_pShellBrowser[iDragStartObjectIndex]->DragStopped();

		BOOL bInAsyncOp;

		hr = pAsyncOperation->InOperation(&bInAsyncOp);

		pAsyncOperation->Release();
		pDataObject->Release();
		pDropSource->Release();

		pDragSourceHelper->Release();
	}

	for each(auto pidl in ItemList)
	{
		CoTaskMemFree(pidl);
	}

	CoTaskMemFree(pidlDirectory);

	return hr;
}

void Explorerplusplus::OnListViewFileDelete(void)
{
	int nSelected=ListView_GetSelectedCount(m_hActiveListView);
	if (nSelected==0)
		return;

	std::list<std::wstring> FullFilenameList;
	int iItem=-1;
	while ((iItem=ListView_GetNextItem(m_hActiveListView,iItem,LVNI_SELECTED))!=-1)
	{
		TCHAR szFullFilename[MAX_PATH];
		m_pActiveShellBrowser->QueryFullItemName(iItem,szFullFilename);
		FullFilenameList.push_back(szFullFilename);
	}
	NFileOperations::DeleteFiles(m_hContainer,FullFilenameList);
}

void Explorerplusplus::OnListViewDoubleClick(NMHDR *nmhdr)
{
	if(nmhdr->hwndFrom == m_hActiveListView)
	{
		DWORD dwPos=GetMessagePos();

		LV_HITTESTINFO	ht;
		ht.pt.x=GET_X_LPARAM(dwPos);
		ht.pt.y=GET_Y_LPARAM(dwPos);
		ScreenToClient(m_hActiveListView,&ht.pt);
		ListView_HitTest(m_hActiveListView,&ht);

		if (ht.flags!=LVHT_NOWHERE && ht.iItem!=-1)
		{
			if (GetKeyState(VK_MENU) & 0x80)
			{
				LPITEMIDLIST pidlDirectory=m_pActiveShellBrowser->QueryCurrentDirectoryIdl();
				LPITEMIDLIST pidl=m_pActiveShellBrowser->QueryItemRelativeIdl(ht.iItem);
				ShowMultipleFileProperties(pidlDirectory,(LPCITEMIDLIST *)&pidl,1);
				CoTaskMemFree(pidl);
				CoTaskMemFree(pidlDirectory);
			}
			else if(GetKeyState(VK_CONTROL) & 0x80)
			{
				/* Open the item in a new tab. */
				OpenListViewItem(ht.iItem,true,false);
			}
			else if(GetKeyState(VK_SHIFT) & 0x80)
			{
				/* Open the item in a new window. */
				OpenListViewItem(ht.iItem,false,true);
			}
			else
			{
				OpenListViewItem(ht.iItem,false,false);
			}
		}
		else if (ht.flags==LVHT_NOWHERE)
		{
			if(GetKeyState(VK_CONTROL) & 0x80)
			{	// CTRL+DBLCLK on empty area selects all items
				NListView::SelectAllItems(m_hActiveListView,true);
			}
			else
			{
				OnNavigateUp();
			}
		}
	}
}

void Explorerplusplus::OnListViewFileRename(void)
{
	BOOL bIsMyComputer=CompareVirtualFolders(m_CurrentDirectory,CSIDL_DRIVES);
	
	if (m_pActiveShellBrowser->m_bVirtualFolder && !bIsMyComputer)
		return;

	int nSelected=ListView_GetSelectedCount(m_hActiveListView);

	// Can only rename one drive at a time
	if (bIsMyComputer && nSelected>1)
		return;

	/* If there is only item selected, start editing
	it in-place. If multiple items are selected,
	show the mass rename dialog. */
	if(nSelected == 1)
	{
		int iSelected = ListView_GetNextItem(m_hActiveListView,
			-1,LVNI_SELECTED|LVNI_FOCUSED);

		if(iSelected != -1)
		{
			if (bIsMyComputer)
			{
				m_bRenamingDrive = TRUE;
			}
			else
			{
				m_bRenamingDrive = FALSE;
			}
			
			/* Start editing the label for this item. */
			ListView_EditLabel(m_hActiveListView,iSelected);
		}
	}
	else if (nSelected>1)
	{
		std::list<std::wstring>	FullFilenameList;
		TCHAR szFullFilename[MAX_PATH];
		int iIndex=-1;
		for (int i=0; i<nSelected; i++)
		{
			iIndex=ListView_GetNextItem(m_hActiveListView,iIndex,LVNI_SELECTED);
			if (iIndex!=-1)
			{
				m_pActiveShellBrowser->QueryFullItemName(iIndex,szFullFilename);
				FullFilenameList.push_back(szFullFilename);
			}
		}

		CMassRenameDialog CMassRenameDialog(g_hLanguageModule,IDD_MASSRENAME,m_hContainer,
																				FullFilenameList,&m_FileActionHandler);
		CMassRenameDialog.ShowModalDialog();
	}
}

void Explorerplusplus::OnListViewShowFileProperties(void)
{
	LPITEMIDLIST	*ppidl = NULL;
	LPITEMIDLIST	pidlDirectory = NULL;
	int				iItem;
	int				nSelected;
	int				i = 0;

	nSelected = ListView_GetSelectedCount(m_hActiveListView);

	if(nSelected == 0)
	{
		ppidl = NULL;
	}
	else
	{
		ppidl = (LPITEMIDLIST *)malloc(nSelected * sizeof(LPCITEMIDLIST));

		iItem = -1;

		while((iItem = ListView_GetNextItem(m_hActiveListView,iItem,LVNI_SELECTED)) != -1)
		{
			ppidl[i] = m_pActiveShellBrowser->QueryItemRelativeIdl(iItem);

			i++;
		}
	}

	pidlDirectory = m_pActiveShellBrowser->QueryCurrentDirectoryIdl();
	ShowMultipleFileProperties(pidlDirectory,(LPCITEMIDLIST *)ppidl,nSelected);
	CoTaskMemFree(pidlDirectory);

	for(i = 0;i < nSelected;i++)
	{
		CoTaskMemFree(ppidl[i]);
	}

	free(ppidl);
}

void Explorerplusplus::OnListViewCopyItemPath(void)
{
	if(ListView_GetSelectedCount(m_hActiveListView) == 0)
	{
		return;
	}

	std::wstring strItemPaths;
	int iItem = -1;

	while((iItem = ListView_GetNextItem(m_hActiveListView,iItem,LVNI_SELECTED)) != -1)
	{
		TCHAR szFullFilename[MAX_PATH];
		m_pActiveShellBrowser->QueryFullItemName(iItem,szFullFilename);

		strItemPaths += szFullFilename + std::wstring(_T("\r\n"));
	}

	strItemPaths = strItemPaths.substr(0,strItemPaths.size() - 2);

	CopyTextToClipboard(strItemPaths);
}

void Explorerplusplus::OnListViewCopyUniversalPaths(void)
{
	if(ListView_GetSelectedCount(m_hActiveListView) == 0)
	{
		return;
	}

	std::wstring strUniversalPaths;
	int iItem = -1;

	while((iItem = ListView_GetNextItem(m_hActiveListView,iItem,LVNI_SELECTED)) != -1)
	{
		TCHAR szFullFilename[MAX_PATH];
		m_pActiveShellBrowser->QueryFullItemName(iItem,szFullFilename);

		TCHAR szBuffer[1024];

		DWORD dwBufferSize = SIZEOF_ARRAY(szBuffer);
		UNIVERSAL_NAME_INFO *puni = reinterpret_cast<UNIVERSAL_NAME_INFO *>(&szBuffer);
		DWORD dwRet = WNetGetUniversalName(szFullFilename,UNIVERSAL_NAME_INFO_LEVEL,
			reinterpret_cast<LPVOID>(puni),&dwBufferSize);

		if(dwRet == NO_ERROR)
		{
			strUniversalPaths += puni->lpUniversalName + std::wstring(_T("\r\n"));
		}
		else
		{
			strUniversalPaths += szFullFilename + std::wstring(_T("\r\n"));
		}
	}

	strUniversalPaths = strUniversalPaths.substr(0,strUniversalPaths.size() - 2);

	CopyTextToClipboard(strUniversalPaths);
}

HRESULT Explorerplusplus::OnListViewCopy(BOOL bCopy)
{
	IDataObject		*pClipboardDataObject = NULL;
	int				iItem = -1;
	HRESULT			hr;

	if (!CanCutOrCopySelection())
		return E_FAIL;

	SetCursor(LoadCursor(NULL,IDC_WAIT));

	std::list<std::wstring> FileNameList;

	BuildListViewFileSelectionList(m_hActiveListView,&FileNameList);

	if(bCopy)
	{
		hr = CopyFiles(FileNameList,&pClipboardDataObject);

		if(SUCCEEDED(hr))
		{
			m_pClipboardDataObject = pClipboardDataObject;
		}
	}
	else
	{
		hr = CutFiles(FileNameList,&pClipboardDataObject);

		if(SUCCEEDED(hr))
		{
			m_pClipboardDataObject = pClipboardDataObject;
			m_iCutTabInternal = m_iCurrTabId;

			TCHAR szFilename[MAX_PATH];

			/* 'Ghost' each of the cut items. */
			while((iItem = ListView_GetNextItem(m_hActiveListView,
				iItem,LVNI_SELECTED)) != -1)
			{
				m_pActiveShellBrowser->QueryDisplayName(iItem,SIZEOF_ARRAY(szFilename),
					szFilename);
				m_CutFileNameList.push_back(szFilename);

				m_pActiveShellBrowser->GhostItem(iItem);
			}
		}
	}

	SetCursor(LoadCursor(NULL,IDC_ARROW));

	return hr;
}

void Explorerplusplus::OnListViewSetFileAttributes(void)
{
	if(ListView_GetSelectedCount(m_hActiveListView) > 0)
	{
		int iSel = -1;

		std::list<SetFileAttributesInfo_t> sfaiList;

		while((iSel = ListView_GetNextItem(m_hActiveListView,
			iSel,LVNI_SELECTED)) != -1)
		{
			SetFileAttributesInfo_t sfai;
			m_pActiveShellBrowser->QueryFullItemName(iSel,sfai.szFullFileName);

			WIN32_FIND_DATA *pwfd = m_pActiveShellBrowser->QueryFileFindData(iSel);
			sfai.wfd = *pwfd;

			sfaiList.push_back(sfai);
		}

		CSetFileAttributesDialog SetFileAttributesDialog(g_hLanguageModule,
			IDD_SETFILEATTRIBUTES,m_hContainer,sfaiList);

		SetFileAttributesDialog.ShowModalDialog();
	}
}

void Explorerplusplus::OnListViewPaste(void)
{
	IDataObject *pClipboardObject = NULL;
	HRESULT hr;

	hr = OleGetClipboard(&pClipboardObject);

	if(hr == S_OK)
	{
		CDropHandler *pDropHandler = CDropHandler::CreateNew();

		TCHAR szDestination[MAX_PATH + 1];

		/* DO NOT use the internal current directory string.
		Files are copied asynchronously, so a change of directory
		will cause the destination directory to change in the
		middle of the copy operation. */
		StringCchCopy(szDestination,SIZEOF_ARRAY(szDestination),
			m_CurrentDirectory);

		/* Also, the string must be double NULL terminated. */
		szDestination[lstrlen(szDestination) + 1] = '\0';

		pDropHandler->CopyClipboardData(pClipboardObject,
					m_hContainer,szDestination,this);

		pDropHandler->Release();
		pClipboardObject->Release();
	}
}

void Explorerplusplus::OnDropFile(const std::list<std::wstring> &PastedFileList,POINT *ppt)
{
	if (!(m_pActiveShellBrowser->m_NumFilesSelected+m_pActiveShellBrowser->m_NumFoldersSelected))
		m_pActiveShellBrowser->SelectItems(PastedFileList);
}

void Explorerplusplus::BuildListViewFileSelectionList(HWND hListView,
	std::list<std::wstring> *pFileSelectionList)
{
	if(pFileSelectionList == NULL)
	{
		return;
	}

	std::list<std::wstring> FileSelectionList;
	int iItem = -1;

	while((iItem = ListView_GetNextItem(hListView,
		iItem,LVNI_SELECTED)) != -1)
	{
		TCHAR szFullFileName[MAX_PATH];

		m_pActiveShellBrowser->QueryFullItemName(iItem,
			szFullFileName);

		std::wstring stringFileName(szFullFileName);
		FileSelectionList.push_back(stringFileName);
	}

	pFileSelectionList->assign(FileSelectionList.begin(),
		FileSelectionList.end());
}

int Explorerplusplus::HighlightSimilarFiles(HWND ListView)
{
	int iSelected=ListView_GetNextItem(ListView,-1,LVNI_SELECTED);
	if (iSelected==-1)
		return -1;

	int	nSimilar=0;
	TCHAR	TestFile[MAX_PATH];
	HRESULT hr=m_pActiveShellBrowser->QueryFullItemName(iSelected,TestFile);
	if (SUCCEEDED(hr))
	{
		int nItems=ListView_GetItemCount(ListView);
		for (int i=0; i<nItems; i++)
		{
			TCHAR	FullFileName[MAX_PATH];
			m_pActiveShellBrowser->QueryFullItemName(i,FullFileName);

			if (CompareFileTypes(FullFileName,TestFile))
			{
				NListView::SelectItem(ListView,i,TRUE);
				nSimilar++;
			}
			else
				NListView::SelectItem(ListView,i,FALSE);
		}
	}

	return nSimilar;
}

void Explorerplusplus::OpenAllSelectedItems()
{
	// Need to store current listview and CShellBrowser items since they would change when
	// a folder is open into a new tab
	HWND hCurrListView=m_hActiveListView;
	CShellBrowser *pCurrShellBrowser=m_pActiveShellBrowser;
	bool bOpenInNewTab=true;
	if (ListView_GetSelectedCount(hCurrListView)==1)
		bOpenInNewTab=false;
	int iItem=ListView_GetNextItem(hCurrListView,-1,LVIS_SELECTED);
	while (iItem!=-1)
	{
		DWORD dwAttributes=pCurrShellBrowser->QueryFileAttributes(iItem);
		if (dwAttributes & FILE_ATTRIBUTE_DIRECTORY)
		{
			OpenListViewItem(iItem,bOpenInNewTab,false);
		}
		else
		{
			OpenListViewItem(iItem,false,false);
		}
		iItem=ListView_GetNextItem(hCurrListView,iItem,LVIS_SELECTED);
	}
}


