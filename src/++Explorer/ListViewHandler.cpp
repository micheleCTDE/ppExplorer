#include "stdafx.h"
#include "../Helper/ContextMenuManager.h"
#include "../Helper/Helper.h"
#include "../Helper/iDataObject.h"
#include "../Helper/ListViewHelper.h"
#include "../Helper/Macros.h"
#include "../Helper/ShellFileOperations.h"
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
	ListViewInfo_t *plvi=(ListViewInfo_t *)GetWindowLongPtr(ListView,GWLP_USERDATA);
	Explorerplusplus *pContainer=(Explorerplusplus *)plvi->pContainer;
  return pContainer->ListViewSubclassProc(ListView,msg,wParam,lParam);
}

LRESULT CALLBACK Explorerplusplus::ListViewSubclassProc(HWND ListView,UINT msg,WPARAM wParam,LPARAM lParam)
{
	switch (msg)
	{
		case WM_MENUSELECT:
			SendMessage(m_hContainer,WM_MENUSELECT,wParam,lParam);
		break;

		case WM_SETFOCUS:
			m_hLastActiveWindow=ListView;
			UpdateMainTBButtonStates();
		break;

		case WM_LBUTTONDOWN:
			return OnListViewLButtonDown(wParam,lParam);
		break;

		case WM_RBUTTONDOWN:
			if ((wParam & MK_RBUTTON) && !(wParam & MK_LBUTTON)	&& !(wParam & MK_MBUTTON))
			{
				LV_HITTESTINFO lvhti;
				lvhti.pt.x=LOWORD(lParam);
				lvhti.pt.y=HIWORD(lParam);
				ListView_HitTest(m_hActiveListView,&lvhti);
				if (!(lvhti.flags & LVHT_NOWHERE))
					m_bDragAllowed=TRUE;
			}
		break;

		case WM_RBUTTONUP:
			m_bDragAllowed=FALSE;
		break;

		case WM_MBUTTONDOWN:
			OnListViewMButtonDown(wParam,lParam);
		break;

		case WM_MBUTTONUP:
			OnListViewMButtonUp(wParam,lParam);
		break;

		case WM_MOUSEMOVE:
		{
			if (!m_bDragging && m_bDragAllowed)
			{
				if ((wParam & MK_RBUTTON) && !(wParam & MK_LBUTTON) && !(wParam & MK_MBUTTON))
				{
					NMLISTVIEW nmlv;
					POINT pt;
					DWORD dwPos=GetMessagePos();
					pt.x=GET_X_LPARAM(dwPos);
					pt.y=GET_Y_LPARAM(dwPos);
					MapWindowPoints(HWND_DESKTOP,m_hActiveListView,&pt,1);

					LV_HITTESTINFO lvhti;
					lvhti.pt=pt;
					ListView_HitTest(m_hActiveListView,&lvhti);
					if (!(lvhti.flags & LVHT_NOWHERE) && ListView_GetSelectedCount(m_hActiveListView)>0)
					{
						nmlv.iItem=0;
						nmlv.ptAction=pt;
						OnListViewBeginDrag((LPARAM)&nmlv,DRAG_TYPE_RIGHTCLICK);
					}
				}
			}
		}
		break;

		case WM_MOUSEWHEEL:
			if (OnMouseWheel(MOUSEWHEEL_SOURCE_LISTVIEW,wParam,lParam))
				return 0;
		break;
	}
	return CallWindowProc(DefaultListViewProc,ListView,msg,wParam,lParam);
}

LRESULT Explorerplusplus::OnListViewLButtonDown(WPARAM wParam,LPARAM lParam)
{
	LV_HITTESTINFO HitTestInfo;
	HitTestInfo.pt.x=LOWORD(lParam);
	HitTestInfo.pt.y=HIWORD(lParam);
	ListView_HitTest(m_hActiveListView,&HitTestInfo);
	if (HitTestInfo.flags==LVHT_NOWHERE)
	{
		m_bSelectionFromNowhere=TRUE;
		if (!(wParam & MK_CONTROL) && m_nSelected>1)
			m_bSelectingItems=true;
	}
	else
		m_bSelectionFromNowhere=FALSE;

	LRESULT res=CallWindowProc(DefaultListViewProc,m_hActiveListView,WM_LBUTTONDOWN,wParam,lParam);
	if (m_bSelectingItems)
	{
		m_bSelectingItems=false;
		UpdateWindowStates();
		SetFocus(m_hActiveListView);
	}
	return res;
}

void Explorerplusplus::OnListViewMButtonDown(WPARAM wParam,LPARAM lParam)
{
	LV_HITTESTINFO ht;
	ht.pt.x=LOWORD(lParam);
	ht.pt.y=HIWORD(lParam);
	ListView_HitTest(m_hActiveListView,&ht);
	if (ht.flags!=LVHT_NOWHERE && ht.iItem!=-1)
	{
		m_ListViewMButtonItem=ht.iItem;
		ListView_SetItemState(m_hActiveListView,ht.iItem,LVIS_FOCUSED,LVIS_FOCUSED);
	}
	else
		m_ListViewMButtonItem=-1;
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
		if (ht.iItem==m_ListViewMButtonItem && m_pActiveShellBrowser->IsLocationFolder())
		{
			std::shared_ptr<HistoryEntry_t> pChild=m_pActiveShellBrowser->QueryChildPlace(ht.iItem);
			if (pChild)
				BrowsePlace(*pChild,SBSP_ABSOLUTE,true,CtrlIsPressed()? true : false);
		}
		else if (ht.iItem==m_ListViewMButtonItem)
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
							// Folder, no zip file. The item is browsed by its PIDL, so a path the shell cannot parse back still opens.
							LPITEMIDLIST pidlFolder=ILCombine(pidl,ridl);
							bool bSwitch=CtrlIsPressed()? true : false;
							BrowseFolder(pidlFolder,SBSP_ABSOLUTE,true,bSwitch);
							CoTaskMemFree(pidlFolder);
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
									if (CtrlIsPressed())
										OpenItem(szTargetPath,true);	// Open in new tab 
									else
										OpenItem(szTargetPath,false);	// Open in current tab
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
		if (AltIsPressed())
			m_pMyTreeView->ToggleSelectedNode();
	}
}

LRESULT Explorerplusplus::OnListViewKeyDown(LPARAM lParam)
{
	LV_KEYDOWN *lv_key=lv_key=(LV_KEYDOWN *)lParam;

	switch (lv_key->wVKey)
	{
		case VK_RETURN:
			OpenAllSelectedItems();
		break;

		case VK_DELETE:
			OnListViewFileDelete();
		break;

		case VK_BACK:
			if (CtrlIsPressed() && !ShiftIsPressed() && !AltIsPressed())
				NavigateToTreeRoot();
			else
				NavigateUp();
		break;

		case 'X':
			if (CtrlIsPressed() && !ShiftIsPressed() && !AltIsPressed())
				OnListViewCopy(false);
		break;

		case 'C':
			if (CtrlIsPressed() && !ShiftIsPressed() && !AltIsPressed())
				OnListViewCopy(true);
		break;

		case 'V':
			if (CtrlIsPressed() && !ShiftIsPressed() && !AltIsPressed())
				OnListViewPaste();
		break;
	}
	return 0;
}

void Explorerplusplus::OnListViewItemChanged(LPARAM lParam)
{
	int iObjectIndex=-1;
	NMLISTVIEW *ItemChanged=(NM_LISTVIEW FAR*)lParam;
	ListViewInfo_t *plvi=(ListViewInfo_t*)GetWindowLongPtr(ItemChanged->hdr.hwndFrom,GWLP_USERDATA);
	if (plvi->iObjectIndex<MAX_TABS && m_bTabsMap[plvi->iObjectIndex])
		iObjectIndex=plvi->iObjectIndex;
	if (iObjectIndex==-1)
		return;
	if (m_pShellBrowser[iObjectIndex]->m_bPerformingDrag)
		return;

	if (ItemChanged->uChanged==LVIF_STATE && (LVIS_STATEIMAGEMASK & ItemChanged->uNewState) && (LVIS_STATEIMAGEMASK & ItemChanged->uOldState))
	{
		if (ListView_GetCheckState(m_hListView[iObjectIndex],ItemChanged->iItem))
			NListView::SelectItem(m_hListView[iObjectIndex],ItemChanged->iItem,true);
		else
			NListView::SelectItem(m_hListView[iObjectIndex],ItemChanged->iItem,false);
		return;
	}

	// Only proceed if an item was selected or deselected
	if ((ItemChanged->uNewState & LVIS_SELECTED) && !(ItemChanged->uOldState & LVIS_SELECTED))
	{
		// Item selected
		if (ListView_GetCheckState(m_hListView[iObjectIndex],ItemChanged->iItem)==0)
			ListView_SetCheckState(m_hListView[iObjectIndex],ItemChanged->iItem,TRUE);
		if (iObjectIndex==m_iCurrTabId)
			m_nSelected++;
		m_pShellBrowser[iObjectIndex]->UpdateFileSelectionInfo((int)ItemChanged->lParam,true);
	}
	else if (!(ItemChanged->uNewState & LVIS_SELECTED) && (ItemChanged->uOldState & LVIS_SELECTED))
	{
		// Item deselected
		if (!m_pShellBrowser[iObjectIndex]->m_bRemovingItem && ListView_GetCheckState(m_hListView[iObjectIndex],ItemChanged->iItem)!=0)
			ListView_SetCheckState(m_hListView[iObjectIndex],ItemChanged->iItem,FALSE);
		if (iObjectIndex==m_iCurrTabId)
			m_nSelected--;
		m_pShellBrowser[iObjectIndex]->UpdateFileSelectionInfo((int)ItemChanged->lParam,false);
	}
	else
		return;

	if (m_bSelectingItems)
		return;

	HandleStatusText();
	UpdateMainTBButtonStates();
}

LRESULT CALLBACK ListViewEditProcStub(HWND hwnd,UINT uMsg,WPARAM wParam,LPARAM lParam,UINT_PTR uIdSubclass,DWORD_PTR dwRefData)
{
	Explorerplusplus *pContainer=(Explorerplusplus*)dwRefData;
	return pContainer->ListViewEditProc(hwnd,uMsg,wParam,lParam);
}

LRESULT CALLBACK Explorerplusplus::ListViewEditProc(HWND hwnd,UINT Msg,WPARAM wParam,LPARAM lParam)
{
	switch (Msg)
	{
	// Can't pick up tab and return keys properly (blocked by edit control using WM_GETDLGMESSAGE). So, send custom message instead.
	case WM_USER_KEYDOWN:
		m_bRenamingBeginRename=FALSE;
		switch (wParam)
		{
			case VK_F2:
			{
				/* Using F2 cycles between:
				   1) file name only
				   2) file name+extension 
				   3) file extension only */

				TCHAR szFileName[MAX_PATH];
				SendMessage(hwnd,WM_GETTEXT,(WPARAM)SIZEOF_ARRAY(szFileName),(LPARAM)szFileName);
				bool bExtensionFound=false;
				int i;
				for (i=lstrlen(szFileName)-1; i>=0; i--)
				{
					if (szFileName[i]=='.')
					{
						bExtensionFound=true;
						break;
					}
				}
				if (bExtensionFound)
				{
					if (m_RenamingEditingStage==LISTVIEW_RENAME_FILENAME)
					{
						m_RenamingEditingStage=LISTVIEW_RENAME_ENTIRE;
						SendMessage(hwnd,EM_SETSEL,0,-1);
					}
					else if (m_RenamingEditingStage==LISTVIEW_RENAME_EXTENSION)
					{
						m_RenamingEditingStage=LISTVIEW_RENAME_FILENAME;
						SendMessage(hwnd,EM_SETSEL,0,i);
					}
					else if (m_RenamingEditingStage==LISTVIEW_RENAME_ENTIRE)
					{
						m_RenamingEditingStage=LISTVIEW_RENAME_EXTENSION;
						SendMessage(hwnd,EM_SETSEL,i+1,lstrlen(szFileName));
					}
				}
			}
			break;

			case VK_TAB:
			{
				int iNewSel;
				int iSel=ListView_GetNextItem(GetParent(hwnd),-1,LVNI_ALL|LVNI_SELECTED);
				NListView::SelectItem(GetParent(hwnd),iSel,false);
				int nItems=ListView_GetItemCount(GetParent(hwnd));
				if (lParam==0)
				{
					// Tab -> move to next file
					if (iSel==nItems-1)
						iNewSel=0;
					else
						iNewSel=iSel+1;
				}
				else
				{
					// Shift+Tab -> move to previous file
					if (iSel==0) 
						iNewSel=nItems-1;
					else
						iNewSel=iSel-1;
				}
				HWND hListView=GetParent(hwnd);
				ListView_CancelEditLabel(hListView);
				SetFocus(hListView);
				ListView_EditLabel(hListView,iNewSel);
				return 0;
			}
			break;
		}
		break;

		case EM_SETSEL:
		{
			if (m_bRenamingBeginRename)
			{
				TCHAR	szFileName[MAX_PATH];
				SendMessage(hwnd,WM_GETTEXT,(WPARAM)SIZEOF_ARRAY(szFileName),(LPARAM)szFileName);
				int i;
				bool	bExtensionFound=false;
				for (i=lstrlen(szFileName)-1; i>=0; i--)
				{
					if (szFileName[i]==_T('.'))
					{
						bExtensionFound=true;
						break;
					}
				}
				m_RenamingEditingStage=LISTVIEW_RENAME_FILENAME;
				// wParam is the lower bound, lParam the upper bound. Modify them so that the text is selected, except for any extension
				if (bExtensionFound)
				{
					wParam=0;
					lParam=i;
				}
			}
		}
		break;
	}
	return DefSubclassProc(hwnd,Msg,wParam,lParam);
}

BOOL Explorerplusplus::OnListViewBeginLabelEdit(LPARAM lParam)
{
	if (!IsRenamePossible())
		return TRUE;
	NMLVDISPINFO *pnmdi=(NMLVDISPINFO*)lParam;
	HWND hEdit=ListView_GetEditControl(m_hActiveListView);
	/* Subclass the edit window. The only reason this is done is so that when the listview item is put into
	edit mode, any extension the file has will not be selected along with the rest of the text. Selection in the edit box must be set explicitly. */
	SetWindowSubclass(hEdit,ListViewEditProcStub,0,(DWORD_PTR)this);
	m_iItemEditing=pnmdi->item.iItem;
	m_bListViewRenaming=TRUE;
	m_bRenamingBeginRename=TRUE;
	return FALSE;
}

bool Explorerplusplus::OnListViewEndLabelEdit(LPARAM lParam)
{
	m_bListViewRenaming=FALSE;
	NMLVDISPINFO *pdi=(NMLVDISPINFO*)lParam;
	LVITEM *pItem=&pdi->item;
	if (!pItem->pszText)  // User cancel the editing
		return false;
	if (lstrcmp(pItem->pszText,EMPTY_STRING)==0)
		return false;
	// Deny file names ending with one or more dots, as they are just synonyms for the same file without any dot(s).
	if (pItem->pszText[lstrlen(pItem->pszText)-1]=='.')
	{
		MessageBox(m_hContainer,_T("A filename cannot end with one or more dots"),_T("Invalid filename"),MB_ICONERROR);
		return false;
	}
	// The following characters are NOT allowed within a file name: \/:*?"<>|
	if (StrChr(pItem->pszText,'\\') || StrChr(pItem->pszText,'/') || StrChr(pItem->pszText,':') ||
	  	StrChr(pItem->pszText,'*')  || StrChr(pItem->pszText,'?') || StrChr(pItem->pszText,'"') ||
		  StrChr(pItem->pszText,'<')  || StrChr(pItem->pszText,'>') || StrChr(pItem->pszText,'|'))
	{
		MessageBox(m_hContainer,_T("A filename cannot contain the following characters:\\n \\t \\/:*? \" < > |"),_T("Invalid filename"),MB_ICONERROR);
		return false;
	}

	/* Items inside a device have no file system path, so they are renamed through their shell folder. */
	if (!m_pActiveShellBrowser->HasFileSystemPath(pItem->iItem))
	{
		std::wstring strNewName=pItem->pszText;
		TrimString(strNewName,_T(" "));

		LPITEMIDLIST pidlDirectory=m_pActiveShellBrowser->QueryCurrentDirectoryIdl();
		LPITEMIDLIST pidlRelative=m_pActiveShellBrowser->QueryItemRelativeIdl(pItem->iItem);
		LPITEMIDLIST pidlItem=ILCombine(pidlDirectory,pidlRelative);
		bool bFolder=((m_pActiveShellBrowser->QueryFileAttributes(pItem->iItem) & FILE_ATTRIBUTE_DIRECTORY)!=0);
		HRESULT hr=NShellFileOperations::RenameItem(pidlItem,strNewName);

		if (SUCCEEDED(hr) && bFolder)
		{
			/* A device does not report renamed folders, so the tree is told of the new name here. */
			LPITEMIDLIST pidlNewRelative=NULL;

			if (NShellFileOperations::FindChild(pidlDirectory,strNewName,&pidlNewRelative)==S_OK)
			{
				LPITEMIDLIST pidlNew=ILCombine(pidlDirectory,pidlNewRelative);
				m_pMyTreeView->RenameItemByPidl(pidlItem,pidlNew);
				CoTaskMemFree(pidlNew);
				CoTaskMemFree(pidlNewRelative);
			}
		}

		CoTaskMemFree(pidlItem);
		CoTaskMemFree(pidlRelative);
		CoTaskMemFree(pidlDirectory);

		if (FAILED(hr))
			MessageBox(m_hContainer,_T("The specified file could not be renamed"),PPE_PROGRAM_NAME,MB_ICONWARNING|MB_OK);
		else
			PostMessage(m_hContainer,WM_USER_REFRESHTAB,m_iCurrTabId,0);

		return SUCCEEDED(hr);
	}

	TCHAR	CurrentDirectory[MAX_PATH];
	m_pActiveShellBrowser->QueryCurrentDirectory(MAX_PATH,CurrentDirectory);
	TCHAR OldName[MAX_PATH];
	m_pActiveShellBrowser->QueryDisplayName(pItem->iItem,SIZEOF_ARRAY(OldName),OldName);
	CFileActionHandler::RenamedItem_t RenamedItem;
	RenamedItem.strOldFilename=std::wstring(CurrentDirectory)+_T("\\")+OldName;
	// Remove leading and trailing spaces in new filename
	std::wstring wText=pItem->pszText;
	TrimString(wText,_T(" "));
	RenamedItem.strNewFilename+=std::wstring(CurrentDirectory)+_T("\\")+wText;
	std::list<CFileActionHandler::RenamedItem_t> RenamedItemList;
	RenamedItemList.push_back(RenamedItem);
	bool bRet=m_FileActionHandler.RenameFiles(RenamedItemList);
	if (!bRet)
		MessageBox(m_hContainer,_T("The specified file could not be renamed"),PPE_PROGRAM_NAME,MB_ICONWARNING|MB_OK);
	return bRet;
}

void Explorerplusplus::OnListViewGetDisplayInfo(LPARAM lParam)
{
	NMLVDISPINFO	*pnmv=NULL;
	LVITEM			*plvItem=NULL;
	NMHDR			*nmhdr=NULL;
	int				iIndex=0;
	TCITEM			tcItem;
	int				nTabsProcessed=0;
	int				nTabs;

	pnmv=(NMLVDISPINFO *)lParam;

	plvItem=&pnmv->item;
	nmhdr=&pnmv->hdr;

	nTabs=TabCtrl_GetItemCount(m_hTabCtrl);

	// Find the tab associated with this call
	while ((nmhdr->hwndFrom!=m_hListView[iIndex])  && nTabsProcessed<nTabs)
	{
		tcItem.mask=TCIF_PARAM;
		TabCtrl_GetItem(m_hTabCtrl,nTabsProcessed,&tcItem);

		iIndex=(int)tcItem.lParam;

		nTabsProcessed++;
	}

	m_pShellBrowser[iIndex]->OnListViewGetDisplayInfo(lParam);

	return;
}

void Explorerplusplus::OnListViewColumnClick(LPARAM lParam)
{
	NMLISTVIEW *pnmlv=(NMLISTVIEW *)lParam;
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

	if (ShiftIsPressed() && !CtrlIsPressed() && !AltIsPressed())
	{
		LVHITTESTINFO lvhti;

		lvhti.pt=*pCursorPos;
		ScreenToClient(m_hActiveListView,&lvhti.pt);
		ListView_HitTest(m_hActiveListView,&lvhti);

		if (!(lvhti.flags & LVHT_NOWHERE) && lvhti.iItem!=-1)
		{
			if (!NListView::IsItemSelected(m_hActiveListView,lvhti.iItem))
			{
				NListView::SelectAllItems(m_hActiveListView,false);
				NListView::SelectItem(m_hActiveListView,lvhti.iItem,true);
			}
		}
	}

	if (ListView_GetSelectedCount(m_hActiveListView)==0)
		OnListViewBackgroundRClick(pCursorPos);
	else
		OnListViewItemRClick(pCursorPos);
}

/* The shell's "New" menu is about to create an item. The shell has no view of its own to put it into edit mode, so the list view does it
once the new item shows in the list. */
void Explorerplusplus::NewMenuInvokedCallback(void *pData)
{
	static_cast<Explorerplusplus *>(pData)->OnNewMenuInvoked();
}

void Explorerplusplus::OnNewMenuInvoked()
{
	m_pActiveShellBrowser->ExpectNewItem();
}

void Explorerplusplus::OnListViewBackgroundRClick(POINT *pCursorPos)
{
	/* The menu is built from the shell folder, which a folder of a device driver does not have. */
	if (m_pActiveShellBrowser->IsLocationFolder())
		return;

	HMENU hMenu=GetSubMenu(LoadMenu(g_hLanguageModule,MAKEINTRESOURCE(IDR_MAINMENU_RCLICK)),0);

	/* On a disk folder, the shell's "New" menu provides this entry. A folder inside a device (such as a phone) does not load shell
	extensions, so the entry is offered here instead, but only when the device allows items to be created in the folder. */
	if (!(m_pActiveShellBrowser->m_bVirtualFolder && m_pActiveShellBrowser->CanCreate()))
		DeleteMenu(hMenu,IDM_ACTIONS_NEWFOLDER,MF_BYCOMMAND);

	LPITEMIDLIST pidlDirectory=m_pActiveShellBrowser->QueryCurrentDirectoryIdl();
	LPITEMIDLIST pidlParent=ILClone(pidlDirectory);
	ILRemoveLastID(pidlParent);
	LPCITEMIDLIST pidlChildFolder=ILFindLastID(pidlDirectory);
	IShellFolder *pShellFolder;
	HRESULT hr;
	if (IsDesktop(pidlParent))
		hr=SHGetDesktopFolder(&pShellFolder);
	else
	{
		IShellFolder *pDesktopFolder;
		SHGetDesktopFolder(&pDesktopFolder);
		hr=pDesktopFolder->BindToObject(pidlParent,NULL,IID_IShellFolder,(void**)(&pShellFolder));
		pDesktopFolder->Release();
	}
	if (SUCCEEDED(hr))
	{
		IDataObject *pDataObject;
		if (SUCCEEDED(pShellFolder->GetUIObjectOf(NULL,1,&pidlChildFolder,IID_IDataObject,NULL,(void**)(&pDataObject))))
		{
			CContextMenuManager cmm(CContextMenuManager::CONTEXT_MENU_TYPE_BACKGROUND,pidlDirectory,pDataObject,(IUnknown*)(this));
			cmm.SetNewMenuCallback(NewMenuInvokedCallback,this);
			cmm.ShowMenu(m_hContainer,hMenu,IDM_RCLICK_PROPERTIES,MIN_SHELL_MENU_ID,MAX_SHELL_MENU_ID,*pCursorPos);
			pDataObject->Release();
		}
		pShellFolder->Release();
	}
	CoTaskMemFree(pidlParent);
	CoTaskMemFree(pidlDirectory);
	DestroyMenu(hMenu);
}

void Explorerplusplus::OnListViewItemRClick(POINT *pCursorPos)
{
	int nSelected=ListView_GetSelectedCount(m_hActiveListView);
	if (nSelected>0 && !m_pActiveShellBrowser->IsLocationFolder())
	{
		CFCMIdlList idlList;
		idlList.idlParent=m_pActiveShellBrowser->QueryCurrentDirectoryIdl();
		int iItem=-1;
		while ((iItem=ListView_GetNextItem(m_hActiveListView,iItem,LVNI_SELECTED))!=-1)
			idlList.idlItems.push_back(m_pActiveShellBrowser->QueryItemRelativeIdl(iItem));
		std::list<CFCMIdlList> idlLists;
		idlLists.push_back(idlList);
		CFileContextMenuManager fcmm(m_hActiveListView,idlLists);
		DWORD dwFrom=FROM_LISTVIEW;
		fcmm.ShowMenu(this,MIN_SHELL_MENU_ID,MAX_SHELL_MENU_ID,pCursorPos,(DWORD_PTR)(&dwFrom),TRUE,ShiftIsPressed());

		CoTaskMemFree(idlList.idlParent);
		for each(auto idl in idlList.idlItems)
			CoTaskMemFree(idl);
	}
}

HRESULT Explorerplusplus::OnListViewBeginDrag(LPARAM lParam,DragTypes_t DragType)
{
	/* Items of a device driver cannot be copied off it yet. */
	if (ListView_GetSelectedCount(m_hActiveListView)==0 || m_pActiveShellBrowser->IsLocationFolder())
		return E_FAIL;


	NMLISTVIEW *pnmlv=(NMLISTVIEW*)(lParam);

	int iItem=-1;
	LPITEMIDLIST pidlDirectory=m_pActiveShellBrowser->QueryCurrentDirectoryIdl();
	std::list<LPITEMIDLIST> ItemList;
	std::list<std::wstring> FilenameList;
	bool bAllHaveFileSystemPath=true;
	while ((iItem=ListView_GetNextItem(m_hActiveListView,iItem,LVNI_SELECTED))!=-1)
	{
		ItemList.push_back(m_pActiveShellBrowser->QueryItemRelativeIdl(iItem));

		if (m_pActiveShellBrowser->HasFileSystemPath(iItem))
		{
			TCHAR szFullFilename[MAX_PATH];
			m_pActiveShellBrowser->QueryFullItemName(iItem,szFullFilename);
			FilenameList.push_back(szFullFilename);
		}
		else
			bAllHaveFileSystemPath=false;
	}

	IDragSourceHelper	*pDragSourceHelper;
	HRESULT hr=CoCreateInstance(CLSID_DragDropHelper,NULL,CLSCTX_ALL,IID_IDragSourceHelper,(LPVOID*)(&pDragSourceHelper));
	if (SUCCEEDED(hr))
	{
		IDropSource *pDropSource=new CDropSource(DragType);
		FORMATETC ftc[2];
		STGMEDIUM stg[2];
		int nFormats=0;
		/* CF_HDROP is only offered when every item has a file system path. Items inside a device (such as a phone) have none, and
		a drop target prefers CF_HDROP, so offering it with made-up paths would make the drop fail. Those items are only offered
		as CFSTR_SHELLIDLIST, which the drop target transfers through the shell. */
		if (bAllHaveFileSystemPath)
		{
			BuildHDropList(&ftc[nFormats],&stg[nFormats],FilenameList);
			nFormats++;
		}
		BuildShellIDList(&ftc[nFormats],&stg[nFormats],pidlDirectory,ItemList);
		nFormats++;
		IDataObject *pDataObject=NULL;
		IDataObjectAsyncCapability *pDataObjectAsyncCapability=NULL;
		hr=CreateDataObject(ftc,stg,&pDataObject,nFormats);
		pDataObject->QueryInterface(IID_IDataObjectAsyncCapability,(void **)&pDataObjectAsyncCapability);
		/* Docs mention setting the argument to VARIANT_TRUE/VARIANT_FALSE.
		But the argument is a BOOL, so we'll go with regular TRUE/FALSE. */
		if (pDataObjectAsyncCapability)
			pDataObjectAsyncCapability->SetAsyncMode(TRUE);
		POINT pt={0,0};
		hr=pDragSourceHelper->InitializeFromWindow(m_hActiveListView,&pt,pDataObject);
		m_pActiveShellBrowser->DragStarted(pnmlv->iItem,&pnmlv->ptAction);
		m_bDragging=TRUE;
		// Need to remember which tab started the drag (as it may be different from the tab in which the drag finishes)
		int iDragStartObjectIndex=m_iCurrTabId;

		/* The folders are found before the drag, since the shell cannot be asked about them once they have been moved. */
		std::list<LPITEMIDLIST> DragFolderList;

		if (!bAllHaveFileSystemPath)
		{
			for each (auto pidlRelative in ItemList)
			{
				LPITEMIDLIST pidlItem=ILCombine(pidlDirectory,pidlRelative);
				SFGAOF attributes=SFGAO_FOLDER|SFGAO_STREAM;

				if (pidlItem && SUCCEEDED(GetItemAttributes(pidlItem,&attributes)) && (attributes & SFGAO_FOLDER) && !(attributes & SFGAO_STREAM))
					DragFolderList.push_back(pidlItem);
				else
					CoTaskMemFree(pidlItem);
			}
		}

		DWORD dwEffect;
		hr=DoDragDrop(pDataObject,pDropSource,DROPEFFECT_COPY|DROPEFFECT_MOVE|DROPEFFECT_LINK,&dwEffect);
		m_bDragging=FALSE;
		/* The object that starts any drag may NOT be the	object that stops it (i.e. when a file is dragged	between tabs). 
		Therefore, need to tell the object that STARTED dragging that dragging has stopped. */
		m_pShellBrowser[iDragStartObjectIndex]->DragStopped();

		/* A device does not report that items were moved out of it, so the list and the tree are updated here. */
		if (!bAllHaveFileSystemPath && (dwEffect & DROPEFFECT_MOVE) && SUCCEEDED(hr))
		{
			for each (auto pidlFolder in DragFolderList)
				m_pMyTreeView->RemoveItemByPidl(pidlFolder);

			m_pMyTreeView->RefreshItemByPidl(pidlDirectory);
			PostMessage(m_hContainer,WM_USER_REFRESHTAB,iDragStartObjectIndex,0);
		}

		for each (auto pidlFolder in DragFolderList)
			CoTaskMemFree(pidlFolder);

		BOOL bInAsyncOp;
		hr=pDataObjectAsyncCapability->InOperation(&bInAsyncOp);
		pDataObjectAsyncCapability->Release();
		pDataObject->Release();
		pDropSource->Release();
		pDragSourceHelper->Release();
	}

	for each (auto pidl in ItemList)
		CoTaskMemFree(pidl);
	CoTaskMemFree(pidlDirectory);
	return hr;
}

/* Deletes items inside a device, which have no file system path and no Recycle Bin, so they are always deleted permanently. The
shell does not tell this program about the change, since nothing watches a device, so the list and the tree are updated here. */
void Explorerplusplus::DeleteDeviceItems(const std::list<LPITEMIDLIST> &pidlList)
{
	if (pidlList.empty() || !ConfirmDeleteFiles(m_hContainer,TRUE,(int)pidlList.size()))
		return;

	/* The folders are found before the delete, since the shell cannot be asked about them afterwards. */
	std::list<LPITEMIDLIST> pidlFolderList;

	for each (auto pidl in pidlList)
	{
		SFGAOF attributes=SFGAO_FOLDER|SFGAO_STREAM;

		if (SUCCEEDED(GetItemAttributes(pidl,&attributes)) && (attributes & SFGAO_FOLDER) && !(attributes & SFGAO_STREAM))
			pidlFolderList.push_back(ILClone(pidl));
	}

	HRESULT hr=NShellFileOperations::DeleteItems(m_hContainer,pidlList);

	if (FAILED(hr))
		MessageBox(m_hContainer,_T("The selected items could not be deleted"),PPE_PROGRAM_NAME,MB_ICONERROR|MB_OK);
	else
	{
		for each (auto pidlFolder in pidlFolderList)
			m_pMyTreeView->RemoveItemByPidl(pidlFolder);
	}

	PostMessage(m_hContainer,WM_USER_REFRESHTAB,m_iCurrTabId,0);

	for each (auto pidl in pidlFolderList)
		CoTaskMemFree(pidl);
}

void Explorerplusplus::OnListViewFileDelete(void)
{
	int nSelected=ListView_GetSelectedCount(m_hActiveListView);
	if (nSelected==0 || m_pActiveShellBrowser->IsLocationFolder())
		return;

	std::list<std::wstring> FullFilenameList;
	std::list<LPITEMIDLIST> pidlList;
	LPITEMIDLIST pidlDirectory=m_pActiveShellBrowser->QueryCurrentDirectoryIdl();
	int iItem=-1;
	while ((iItem=ListView_GetNextItem(m_hActiveListView,iItem,LVNI_SELECTED))!=-1)
	{
		if (m_pActiveShellBrowser->HasFileSystemPath(iItem))
		{
			TCHAR szFullFilename[MAX_PATH];
			m_pActiveShellBrowser->QueryFullItemName(iItem,szFullFilename);
			FullFilenameList.push_back(szFullFilename);
		}
		else
		{
			LPITEMIDLIST pidlRelative=m_pActiveShellBrowser->QueryItemRelativeIdl(iItem);
			pidlList.push_back(ILCombine(pidlDirectory,pidlRelative));
			CoTaskMemFree(pidlRelative);
		}
	}

	if (!FullFilenameList.empty())
		NFileOperations::DeleteFiles(m_hContainer,FullFilenameList,ShiftIsPressed());

	DeleteDeviceItems(pidlList);

	for each (auto pidl in pidlList)
		CoTaskMemFree(pidl);
	CoTaskMemFree(pidlDirectory);
}
void Explorerplusplus::OnListViewDoubleClick(NMHDR *nmhdr)
{
	if (nmhdr->hwndFrom==m_hActiveListView)
	{
		DWORD dwPos=GetMessagePos();

		LV_HITTESTINFO	ht;
		ht.pt.x=GET_X_LPARAM(dwPos);
		ht.pt.y=GET_Y_LPARAM(dwPos);
		ScreenToClient(m_hActiveListView,&ht.pt);
		ListView_HitTest(m_hActiveListView,&ht);

		if (ht.flags!=LVHT_NOWHERE && ht.iItem!=-1)
		{
			if (AltIsPressed() && !m_pActiveShellBrowser->IsLocationFolder())
			{
				LPITEMIDLIST pidlDirectory=m_pActiveShellBrowser->QueryCurrentDirectoryIdl();
				LPITEMIDLIST pidl=m_pActiveShellBrowser->QueryItemRelativeIdl(ht.iItem);
				ShowMultipleFileProperties(pidlDirectory,(LPCITEMIDLIST *)&pidl,1);
				CoTaskMemFree(pidl);
				CoTaskMemFree(pidlDirectory);
			}
			else if (CtrlIsPressed())
				OpenListViewItem(ht.iItem,true);	// Open the item in a new tab
			else
				OpenListViewItem(ht.iItem,false);
		}
		else if (ht.flags==LVHT_NOWHERE)
		{
			if (CtrlIsPressed())
				NavigateToTreeRoot();
			else
				NavigateUp();
		}
	}
}

void Explorerplusplus::OnListViewFileRename(void)
{
	if (m_pActiveShellBrowser->m_bVirtualFolder && !m_pActiveShellBrowser->CanCreate())
		return;

  int nItems=ListView_GetItemCount(m_hActiveListView);
  if (!nItems)
    return;
  else if (nItems==1)
  {
    NListView::SelectItem(m_hActiveListView,0,true);
    ListView_EditLabel(m_hActiveListView,0);
  }
  else 
  { // 2 or more items
  	int nSelected=ListView_GetSelectedCount(m_hActiveListView);
    if (nSelected==1)
	  {
		  int iSelected=ListView_GetNextItem(m_hActiveListView,-1,LVNI_SELECTED|LVNI_FOCUSED);
		  if (iSelected!=-1)
			  ListView_EditLabel(m_hActiveListView,iSelected);
	  }
	  else 
	  { // Mass rename
		  if (m_pActiveShellBrowser->m_bVirtualFolder)
			  return;
		  CMassRenameDialog &mrd=CMassRenameDialog::GetClassInstance();
		  if (mrd.m_hDlg)
		  {
			  ShowWindow(mrd.m_hDlg,SW_SHOW);
			  SetFocus(mrd.m_hDlg);
		  }
      else
      {
        int nToGetItems=nSelected;
        UINT uToGetflags=LVNI_SELECTED;
        if (!nSelected)
        {
          nToGetItems=nItems;
          uToGetflags=LVNI_ALL;
        }

		    std::list<std::wstring>	FullFilenameList;
		    TCHAR szFullFilename[MAX_PATH];
		    int iIndex=-1;
		    for (int i=0; i<nToGetItems; ++i)
		    {
			    iIndex=ListView_GetNextItem(m_hActiveListView, iIndex, uToGetflags);
			    if (iIndex!=-1)
			    {
				    m_pActiveShellBrowser->QueryFullItemName(iIndex,szFullFilename);
				    FullFilenameList.push_back(szFullFilename);
			    }
		    }
		    CMassRenameDialog::GetClassInstance(g_hLanguageModule, IDD_MASSRENAME, m_hContainer, FullFilenameList,
                                            &m_FileActionHandler).ShowModelessDialog();
      }
    }
	}
}

void Explorerplusplus::OnListViewShowFileProperties(void)
{
	LPITEMIDLIST	*ppidl=NULL;
	LPITEMIDLIST	pidlDirectory=NULL;
	int				iItem;
	int				nSelected;
	int				i=0;

	nSelected=ListView_GetSelectedCount(m_hActiveListView);

	if (nSelected==0 || m_pActiveShellBrowser->IsLocationFolder())
	{
		ppidl=NULL;
	}
	else
	{
		ppidl=(LPITEMIDLIST *)malloc(nSelected*sizeof(LPCITEMIDLIST));

		iItem=-1;

		while ((iItem=ListView_GetNextItem(m_hActiveListView,iItem,LVNI_SELECTED))!=-1)
		{
			ppidl[i]=m_pActiveShellBrowser->QueryItemRelativeIdl(iItem);

			i++;
		}
	}

	pidlDirectory=m_pActiveShellBrowser->QueryCurrentDirectoryIdl();
	ShowMultipleFileProperties(pidlDirectory,(LPCITEMIDLIST *)ppidl,nSelected);
	CoTaskMemFree(pidlDirectory);

	for (i=0; i<nSelected; i++)
	{
		CoTaskMemFree(ppidl[i]);
	}

	free(ppidl);
}

void Explorerplusplus::OnListViewCopyItemPath(void)
{
	if (ListView_GetSelectedCount(m_hActiveListView)==0)
	{
		return;
	}

	std::wstring strItemPaths;
	int iItem=-1;

	while ((iItem=ListView_GetNextItem(m_hActiveListView,iItem,LVNI_SELECTED))!=-1)
	{
		TCHAR szFullFilename[MAX_PATH];
		m_pActiveShellBrowser->QueryFullItemName(iItem,szFullFilename);

		strItemPaths+=szFullFilename+std::wstring(_T("\r\n"));
	}

	strItemPaths=strItemPaths.substr(0,strItemPaths.size()-2);

	CopyTextToClipboard(strItemPaths);
}

void Explorerplusplus::OnListViewCopyUniversalPaths(void)
{
	if (ListView_GetSelectedCount(m_hActiveListView)==0)
		return;

	std::wstring strUniversalPaths;
	int iItem=-1;

	while ((iItem=ListView_GetNextItem(m_hActiveListView,iItem,LVNI_SELECTED))!=-1)
	{
		TCHAR szFullFilename[MAX_PATH];
		m_pActiveShellBrowser->QueryFullItemName(iItem,szFullFilename);

		TCHAR szBuffer[1024];

		DWORD dwBufferSize=SIZEOF_ARRAY(szBuffer);
		UNIVERSAL_NAME_INFO *puni=reinterpret_cast<UNIVERSAL_NAME_INFO *>(&szBuffer);
		DWORD dwRet=WNetGetUniversalName(szFullFilename,UNIVERSAL_NAME_INFO_LEVEL,
			reinterpret_cast<LPVOID>(puni),&dwBufferSize);

		if (dwRet==NO_ERROR)
		{
			strUniversalPaths+=puni->lpUniversalName+std::wstring(_T("\r\n"));
		}
		else
		{
			strUniversalPaths+=szFullFilename+std::wstring(_T("\r\n"));
		}
	}

	strUniversalPaths=strUniversalPaths.substr(0,strUniversalPaths.size()-2);

	CopyTextToClipboard(strUniversalPaths);
}

/* Items inside a device have no file system path, so the clipboard gets the shell data object of
the items in their folder instead. Returns false if it could not be built. */
static bool CopyShellItemsToClipboard(CShellBrowser *pShellBrowser,HWND hListView,IDataObject **ppClipboardDataObject,bool bMove=false)
{
	std::list<LPITEMIDLIST> pidlRelativeList;
	int iItem=-1;

	while ((iItem=ListView_GetNextItem(hListView,iItem,LVNI_SELECTED))!=-1)
		pidlRelativeList.push_back(pShellBrowser->QueryItemRelativeIdl(iItem));

	LPITEMIDLIST pidlDirectory=pShellBrowser->QueryCurrentDirectoryIdl();
	IDataObject *pDataObject=NULL;
	HRESULT hr=NShellFileOperations::CreateDataObjectForItems(pidlDirectory,pidlRelativeList,&pDataObject,bMove);

	if (SUCCEEDED(hr))
	{
		hr=OleSetClipboard(pDataObject);

		if (SUCCEEDED(hr))
			*ppClipboardDataObject=pDataObject;
		else
			pDataObject->Release();
	}

	for each (auto pidl in pidlRelativeList)
		CoTaskMemFree(pidl);
	CoTaskMemFree(pidlDirectory);

	return SUCCEEDED(hr);
}

/* Items can only be cut if the device allows each of them to be deleted, since a move leaves nothing behind. */
static bool CanCutShellItems(CShellBrowser *pShellBrowser,HWND hListView)
{
	LPITEMIDLIST pidlDirectory=pShellBrowser->QueryCurrentDirectoryIdl();
	bool bCanCut=(ListView_GetSelectedCount(hListView)>0);
	int iItem=-1;

	while (bCanCut && (iItem=ListView_GetNextItem(hListView,iItem,LVNI_SELECTED))!=-1)
	{
		LPITEMIDLIST pidlRelative=pShellBrowser->QueryItemRelativeIdl(iItem);
		LPITEMIDLIST pidlFull=ILCombine(pidlDirectory,pidlRelative);

		if (!NShellFileOperations::IsDeletableDeviceItem(pidlFull))
			bCanCut=false;

		CoTaskMemFree(pidlFull);
		CoTaskMemFree(pidlRelative);
	}

	CoTaskMemFree(pidlDirectory);

	return bCanCut;
}

void Explorerplusplus::ClearCutDeviceState()
{
	m_bCutFromDevice=false;
	CoTaskMemFree(m_pidlCutDeviceDirectory);
	m_pidlCutDeviceDirectory=NULL;

	for each (auto pidlFolder in m_CutDeviceFolderList)
		CoTaskMemFree(pidlFolder);

	m_CutDeviceFolderList.clear();
}

/* Returns true if the items that were cut inside a device are being pasted into the folder they were cut from, where a move
changes nothing. */
bool Explorerplusplus::IsPasteIntoCutSource(LPCITEMIDLIST pidlDestination)
{
	return (m_bCutFromDevice && m_pidlCutDeviceDirectory && CompareIdls(m_pidlCutDeviceDirectory,pidlDestination));
}

/* Called after items cut inside a device have been pasted. A device does not report that the items have gone, so the folder
they were in is refreshed, and the clipboard is emptied, as it is after a move on disk. */
void Explorerplusplus::OnDeviceCutPasted()
{
	if (!m_bCutFromDevice)
		return;

	int iSourceTab=m_iCutTabInternal;
	LPITEMIDLIST pidlSource=m_pidlCutDeviceDirectory;
	m_pidlCutDeviceDirectory=NULL;
	m_bCutFromDevice=false;
	std::list<LPITEMIDLIST> CutFolderList;
	CutFolderList.swap(m_CutDeviceFolderList);

	/* This also removes the ghosting of the cut items. */
	OleSetClipboard(NULL);

	/* The folders that were moved are taken out of the tree, as they are after a delete. The item that was shown as cut is gone. */
	m_hCutTreeViewItem=NULL;

	for each (auto pidlFolder in CutFolderList)
	{
		m_pMyTreeView->RemoveItemByPidl(pidlFolder);
		CoTaskMemFree(pidlFolder);
	}

	if (pidlSource)
	{
		m_pMyTreeView->RefreshItemByPidl(pidlSource);

		if (m_bTabsMap[iSourceTab])
		{
			LPITEMIDLIST pidlTab=m_pShellBrowser[iSourceTab]->QueryCurrentDirectoryIdl();

			if (CompareIdls(pidlTab,pidlSource))
				PostMessage(m_hContainer,WM_USER_REFRESHTAB,iSourceTab,0);

			CoTaskMemFree(pidlTab);
		}

		CoTaskMemFree(pidlSource);
	}
}

void Explorerplusplus::OnListViewCopy(bool bCopy)
{
	if (m_pActiveShellBrowser->IsLocationFolder())
		return;

	if (!AreAllSelectedFilesReal())
	{
		IDataObject *pClipboardDataObject=NULL;

		if (bCopy)
		{
			if (CopyShellItemsToClipboard(m_pActiveShellBrowser,m_hActiveListView,&pClipboardDataObject))
				m_pClipboardDataObject=pClipboardDataObject;
		}
		else if (CanCutShellItems(m_pActiveShellBrowser,m_hActiveListView) &&
			CopyShellItemsToClipboard(m_pActiveShellBrowser,m_hActiveListView,&pClipboardDataObject,true))
		{
			m_pClipboardDataObject=pClipboardDataObject;
			m_iCutTabInternal=m_iCurrTabId;
			ClearCutDeviceState();
			m_bCutFromDevice=true;
			m_pidlCutDeviceDirectory=m_pActiveShellBrowser->QueryCurrentDirectoryIdl();

			// 'Ghost' each of the cut items
			int iItem=-1;
			while ((iItem=ListView_GetNextItem(m_hActiveListView,iItem,LVNI_SELECTED))!=-1)
			{
				/* Folders are remembered, since the tree has to drop them once they have been moved. */
				LPITEMIDLIST pidlRelative=m_pActiveShellBrowser->QueryItemRelativeIdl(iItem);
				LPITEMIDLIST pidlFull=ILCombine(m_pidlCutDeviceDirectory,pidlRelative);
				SFGAOF attributes=SFGAO_FOLDER|SFGAO_STREAM;

				if (SUCCEEDED(GetItemAttributes(pidlFull,&attributes)) && (attributes & SFGAO_FOLDER) && !(attributes & SFGAO_STREAM))
					m_CutDeviceFolderList.push_back(pidlFull);
				else
					CoTaskMemFree(pidlFull);

				CoTaskMemFree(pidlRelative);

				TCHAR szFilename[MAX_PATH];
				m_pActiveShellBrowser->QueryDisplayName(iItem,SIZEOF_ARRAY(szFilename),szFilename);
				m_CutFileNameList.push_back(szFilename);
				m_pActiveShellBrowser->SetGhostStatus(iItem,true);
			}
		}

		return;
	}

	if (!CanCutOrCopySelection())
		return;

	SetCursor(LoadCursor(NULL,IDC_WAIT));
	std::list<std::wstring> FileNameList;
	BuildListViewFileSelectionList(m_hActiveListView,&FileNameList);
	IDataObject	*pClipboardDataObject;
	if (bCopy)
	{
		if (SUCCEEDED(CopyFiles(FileNameList,&pClipboardDataObject)))
			m_pClipboardDataObject=pClipboardDataObject;
	}
	else
	{
		if (SUCCEEDED(CutFiles(FileNameList,&pClipboardDataObject)))
		{
			m_pClipboardDataObject=pClipboardDataObject;
			m_iCutTabInternal=m_iCurrTabId;
			// 'Ghost' each of the cut items
			int iItem=-1;
			while ((iItem=ListView_GetNextItem(m_hActiveListView,iItem,LVNI_SELECTED))!=-1)
			{
				TCHAR szFilename[MAX_PATH];
				m_pActiveShellBrowser->QueryDisplayName(iItem,SIZEOF_ARRAY(szFilename),szFilename);
				m_CutFileNameList.push_back(szFilename);
				m_pActiveShellBrowser->SetGhostStatus(iItem,true);
			}
		}
	}
	SetCursor(LoadCursor(NULL,IDC_ARROW));
	return;
}

void Explorerplusplus::OnListViewSetFileAttributes(void)
{
	if (ListView_GetSelectedCount(m_hActiveListView)>0)
	{
		std::list<SetFileAttributesInfo_t> sfaiList;
		int iSel=-1;
		while ((iSel=ListView_GetNextItem(m_hActiveListView,iSel,LVNI_SELECTED))!=-1)
		{
			SetFileAttributesInfo_t sfai;
			m_pActiveShellBrowser->QueryFullItemName(iSel,sfai.szFullFileName);
			sfai.wfd=*(m_pActiveShellBrowser->QueryFileFindData(iSel));
			sfaiList.push_back(sfai);
		}
		CSetFileAttributesDialog::GetClassInstance(g_hLanguageModule,IDD_SETFILEATTRIBUTES,m_hContainer,sfaiList).ShowModalDialog();
	}
}

void Explorerplusplus::OnListViewPaste(void)
{
	if (m_pActiveShellBrowser->IsLocationFolder())
		return;

	IDataObject *pClipboardObject=NULL;
	HRESULT hr;

	hr=OleGetClipboard(&pClipboardObject);

	if (hr==S_OK && m_pActiveShellBrowser->m_bVirtualFolder)
	{
		/* A folder inside a device has no file system path, so the items are pasted through its shell folder. */
		if (m_pActiveShellBrowser->CanCreate())
		{
			LPITEMIDLIST pidlDirectory=m_pActiveShellBrowser->QueryCurrentDirectoryIdl();

			if (IsPasteIntoCutSource(pidlDirectory))
			{
				/* Moving items into the folder they are already in changes nothing, so the cut is simply ended. */
				OleSetClipboard(NULL);
				ClearCutDeviceState();
				CoTaskMemFree(pidlDirectory);
				pClipboardObject->Release();
				return;
			}

			HRESULT hrPaste=NShellFileOperations::TransferDataObject(m_hContainer,pClipboardObject,pidlDirectory,NULL);

			/* Pasted folders are not reported by a device, so the node of the tree for this folder is refreshed. */
			m_pMyTreeView->RefreshItemByPidl(pidlDirectory);
			CoTaskMemFree(pidlDirectory);

			if (FAILED(hrPaste))
				MessageBox(m_hContainer,_T("The items could not be pasted"),PPE_PROGRAM_NAME,MB_ICONERROR|MB_OK);
			else
				OnDeviceCutPasted();

			RefreshCurrentTab();
		}

		pClipboardObject->Release();
		return;
	}

	if (hr==S_OK)
	{
		CDropHandler *pDropHandler=CDropHandler::CreateNew();

		TCHAR szDestination[MAX_PATH+1];

		/* DO NOT use the internal current directory string.
		Files are copied asynchronously, so a change of directory
		will cause the destination directory to change in the
		middle of the copy operation. */
		StringCchCopy(szDestination,SIZEOF_ARRAY(szDestination),
			m_CurrentDirectory);

		/* Also, the string must be double NULL terminated. */
		szDestination[lstrlen(szDestination)+1]='\0';

		pDropHandler->CopyClipboardData(pClipboardObject,
					m_hContainer,szDestination,this);

		/* Items cut inside a device are moved by the copy above, which leaves a stale folder behind. */
		OnDeviceCutPasted();

		pDropHandler->Release();
		pClipboardObject->Release();
	}
}

void Explorerplusplus::OnDropFile(const std::list<std::wstring> &PastedFileList,POINT *ppt)
{
	/* This can be called from the thread that performs an asynchronous copy. The selection must be changed on the
	main thread, so the list is copied and posted to the main window, which selects the items. */
	std::list<std::wstring> *pPastedFileList=new std::list<std::wstring>(PastedFileList);
	if (!PostMessage(m_hContainer,WM_USER_PASTEDFILES,0,(LPARAM)pPastedFileList))
		delete pPastedFileList;
}

void Explorerplusplus::BuildListViewFileSelectionList(HWND hListView,std::list<std::wstring> *pFileSelectionList)
{
	if (!pFileSelectionList)
		return;

	std::list<std::wstring> FileSelectionList;
	int iItem=-1;

	while ((iItem=ListView_GetNextItem(hListView,iItem,LVNI_SELECTED))!=-1)
	{
		TCHAR szFullFileName[MAX_PATH];
		m_pActiveShellBrowser->QueryFullItemName(iItem,szFullFileName);
		std::wstring stringFileName(szFullFileName);
		FileSelectionList.push_back(stringFileName);
	}
	pFileSelectionList->assign(FileSelectionList.begin(),FileSelectionList.end());
}

int Explorerplusplus::HighlightSimilarFiles(HWND ListView)
{
	int iSelected=ListView_GetNextItem(ListView,-1,LVNI_SELECTED);
	if (iSelected==-1)
		return -1;

	int	nSimilar=0;
	TCHAR	TestFile[MAX_PATH];
	if (m_pActiveShellBrowser->QueryFullItemName(iSelected,TestFile))
	{
		int nItems=ListView_GetItemCount(ListView);
		for (int i=0; i<nItems; i++)
		{
			TCHAR	FullFileName[MAX_PATH];
			m_pActiveShellBrowser->QueryFullItemName(i,FullFileName);
			if (CompareFileTypes(FullFileName,TestFile))
			{
				NListView::SelectItem(ListView,i,true);
				nSimilar++;
			}
			else
				NListView::SelectItem(ListView,i,false);
		}
	}
	return nSimilar;
}

void Explorerplusplus::OpenAllSelectedItems()
{
	// Need to store current listview and CShellBrowser items since they would change when a folder is open into a new tab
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
			OpenListViewItem(iItem,bOpenInNewTab);
		else
			OpenListViewItem(iItem,false);
		iItem=ListView_GetNextItem(hCurrListView,iItem,LVIS_SELECTED);
	}
}


