#include "stdafx.h"
#include "MyTreeView.h"
#include "../Helper/Helper.h"
#include "../Helper/DropHandler.h"
#include "../Helper/ShellFileOperations.h"
#include "../Helper/ShellHelper.h"
#include "../Helper/Macros.h"


#define MIN_X_POS		10
#define MIN_Y_POS		10
#define DRAGEXPAND_TIMER_ID				1
#define DRAGEXPAND_TIMER_ELAPSE	800


void CALLBACK DragExpandTimerProc(HWND hwnd, UINT uMsg, UINT_PTR idEvent, DWORD dwTime);

/* Gets the folder that the dropped items come from, and the dropped items that are folders. Only possible if the source offers the
shell ID list format. The caller frees the pidls. */
static void GetShellDropSource(IDataObject *pDataObject,LPITEMIDLIST *ppidlParent,std::list<LPITEMIDLIST> &FolderList)
{
	*ppidlParent=NULL;
	FORMATETC ftc={(CLIPFORMAT)RegisterClipboardFormat(CFSTR_SHELLIDLIST),NULL,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};
	STGMEDIUM stg;

	if (pDataObject->GetData(&ftc,&stg)!=S_OK)
		return;

	CIDA *pida=(CIDA *)GlobalLock(stg.hGlobal);

	if (pida)
	{
		LPCITEMIDLIST pidlParent=(LPCITEMIDLIST)(((LPBYTE)pida)+pida->aoffset[0]);
		*ppidlParent=ILClone(pidlParent);

		for (UINT i=0; i<pida->cidl; i++)
		{
			LPCITEMIDLIST pidlItem=(LPCITEMIDLIST)(((LPBYTE)pida)+pida->aoffset[i+1]);
			LPITEMIDLIST pidlFull=ILCombine(pidlParent,pidlItem);
			SFGAOF attributes=SFGAO_FOLDER|SFGAO_STREAM;

			if (pidlFull && SUCCEEDED(GetItemAttributes(pidlFull,&attributes)) && (attributes & SFGAO_FOLDER) && !(attributes & SFGAO_STREAM))
				FolderList.push_back(pidlFull);
			else
				CoTaskMemFree(pidlFull);
		}

		GlobalUnlock(stg.hGlobal);
	}

	ReleaseStgMedium(&stg);
}


HRESULT _stdcall CMyTreeView::DragEnter(IDataObject *pDataObject,DWORD grfKeyState,POINTL pt,DWORD *pdwEffect)
{
	m_pDataObject=pDataObject;
	m_bDragging=TRUE;

	std::list<FORMATETC> ftcList;
	CDropHandler::GetDropFormats(ftcList);

	BOOL bDataAccept=FALSE;

	/* Check whether the drop source has the type of data
	that is needed for this drag operation. */
	for each(auto ftc in ftcList)
	{
		if (pDataObject->QueryGetData(&ftc)==S_OK)
		{
			bDataAccept=TRUE;
			break;
		}
	}

	if (bDataAccept)
	{
		m_bDataAccept=TRUE;

		GetCurrentDragEffect(grfKeyState,*pdwEffect,&pt);
	}
	else
	{
		/* The clipboard contains data that we cannot copy/move. */
		m_bDataAccept=FALSE;
		*pdwEffect=DROPEFFECT_NONE;
	}

	m_hDragOverItem=NULL;

	if (grfKeyState & MK_LBUTTON)
		m_DragType=DRAG_TYPE_LEFTCLICK;
	else if (grfKeyState & MK_RBUTTON)
		m_DragType=DRAG_TYPE_RIGHTCLICK;

	/* Notify the drop target helper that an object has been dragged into
	the window. */
	m_pDropTargetHelper->DragEnter(m_hTreeView,pDataObject,(POINT *)&pt,*pdwEffect);

	return S_OK;
}

DWORD CMyTreeView::GetCurrentDragEffect(DWORD grfKeyState,DWORD dwCurrentEffect,POINTL *ptl)
{
	DWORD dwEffect;
	BOOL bOnSameDrive;
	TVHITTESTINFO tvht=GetHitItem();
	std::wstring strDevicePath;
	/* Nothing can be dropped on a folder of a device driver. */
	if (tvht.hItem && !GetDevicePath(tvht.hItem,strDevicePath))
	{
		bOnSameDrive=CheckItemLocations(m_pDataObject, tvht.hItem, 0);
		dwEffect=DetermineCurrentDragEffect(grfKeyState, dwCurrentEffect, m_bDataAccept, bOnSameDrive);
	}
	else
		dwEffect=DROPEFFECT_NONE;
	return dwEffect;
}

void CALLBACK DragExpandTimerProc(HWND hwnd,UINT uMsg,UINT_PTR idEvent,DWORD dwTime)
{
	KillTimer(hwnd,DRAGEXPAND_TIMER_ID);

	auto itr=g_Trees.find(hwnd);
	CMyTreeView *pTreeView=itr->second;
	if (pTreeView)
	{
		pTreeView->ToggleNode(pTreeView->m_hDragOverItem);
	}
}

HRESULT _stdcall CMyTreeView::DragOver(DWORD grfKeyState,POINTL pt,DWORD *pdwEffect)
{
	*pdwEffect=GetCurrentDragEffect(grfKeyState,*pdwEffect,&pt);

	/* Notify the drop helper of the current operation. */
	m_pDropTargetHelper->DragOver((LPPOINT)&pt,*pdwEffect);
	ScreenToClient(m_hTreeView,(LPPOINT)&pt);

	// Scroll if necessary
	RECT rc;
	GetClientRect(m_hTreeView,&rc);

	if (pt.x<MIN_X_POS)
		SendMessage(m_hTreeView,WM_HSCROLL,SB_LINELEFT,NULL);
	else if (pt.x>(rc.right-MIN_X_POS))
		SendMessage(m_hTreeView,WM_HSCROLL,SB_LINERIGHT,NULL);

	if (pt.y<MIN_Y_POS)
		SendMessage(m_hTreeView,WM_VSCROLL,SB_LINEUP,NULL);
	else if (pt.y>(rc.bottom-MIN_Y_POS))
		SendMessage(m_hTreeView,WM_VSCROLL,SB_LINEDOWN,NULL);

	TVHITTESTINFO tvht=GetHitItem();
	if (tvht.hItem)
	{
		/* The mouse is over an item, so select that item. */
		TreeView_Select(m_hTreeView, tvht.hItem, TVGN_DROPHILITE);
		if (m_hDragOverItem!=tvht.hItem)
		{
			m_hDragOverItem=tvht.hItem;
			SetTimer(m_hTreeView,DRAGEXPAND_TIMER_ID,DRAGEXPAND_TIMER_ELAPSE,DragExpandTimerProc);
		}
	}

	return S_OK;
}

/* Determines the drop effect based on the
location of the source and destination
directories.
Note that the first dropped file is taken
as representative of the rest (meaning that
if the files come from different drives,
whether this operation is classed as a copy
or move is only based on the location of the
first file). */
BOOL CMyTreeView::CheckItemLocations(IDataObject *pDataObject,HTREEITEM hItem,int iDroppedItem)
{
	FORMATETC	ftc;
	STGMEDIUM	stg;
	DROPFILES	*pdf=NULL;
	LPITEMIDLIST	pidlDest=NULL;
	TCHAR		szDestDirectory[MAX_PATH];
	TCHAR		szFullFileName[MAX_PATH];
	HRESULT		hr;
	BOOL		bOnSameDrive=FALSE;
	int			nDroppedFiles;

	ftc.cfFormat=CF_HDROP;
	ftc.ptd=NULL;
	ftc.dwAspect=DVASPECT_CONTENT;
	ftc.lindex=-1;
	ftc.tymed=TYMED_HGLOBAL;

	hr=pDataObject->GetData(&ftc,&stg);

	if (hr!=S_OK)
	{
		/* Items inside a device have no paths. Dragging them inside the same device is a move by default. */
		LPITEMIDLIST pidlSourceParent=NULL;
		std::list<LPITEMIDLIST> FolderList;
		GetShellDropSource(pDataObject,&pidlSourceParent,FolderList);
		pidlDest=BuildPath(hItem);

		if (pidlSourceParent && pidlDest && !SHGetPathFromIDList(pidlSourceParent,szDestDirectory))
		{
			/* The items come from a device. They are moved by default, both inside the device and out of it, as they are when
			moved into a device. */
			bOnSameDrive=TRUE;
		}

		for each (auto pidlFolder in FolderList)
			CoTaskMemFree(pidlFolder);

		CoTaskMemFree(pidlSourceParent);
		CoTaskMemFree(pidlDest);
		return bOnSameDrive;
	}

	if (hr==S_OK)
	{
		pdf=(DROPFILES *)GlobalLock(stg.hGlobal);

		if (pdf)
		{
			/* Request a count of the number of files that have been dropped. */
			nDroppedFiles=DragQueryFile((HDROP)pdf,0xFFFFFFFF,NULL,NULL);

			if (iDroppedItem<nDroppedFiles)
			{
				pidlDest=BuildPath(hItem);

				if (pidlDest)
				{
					/* Determine the name of the first dropped file. */
					DragQueryFile((HDROP)pdf,iDroppedItem,szFullFileName,
						SIZEOF_ARRAY(szFullFileName));

					if (SHGetPathFromIDList(pidlDest,szDestDirectory))

					bOnSameDrive=PathIsSameRoot(szDestDirectory,szFullFileName);

					CoTaskMemFree(pidlDest);
				}
			}

			GlobalUnlock(stg.hGlobal);
		}
	}

	return bOnSameDrive;
}

HRESULT _stdcall CMyTreeView::DragLeave(void)
{
	RestoreState();
	KillTimer(m_hTreeView,DRAGEXPAND_TIMER_ID);
	m_pDropTargetHelper->DragLeave();
	return S_OK;
}

HRESULT _stdcall CMyTreeView::Drop(IDataObject *pDataObject,DWORD grfKeyState,POINTL pt,DWORD *pdwEffect)
{
	KillTimer(m_hTreeView,DRAGEXPAND_TIMER_ID);

	TVHITTESTINFO tvht=GetHitItem();
	std::wstring strDevicePath;
	if (GetDevicePath(tvht.hItem,strDevicePath))
		*pdwEffect=DROPEFFECT_NONE;
	else if (tvht.hItem && m_bDataAccept)
	{
		LPITEMIDLIST pidlDirectory=BuildPath(tvht.hItem);

		TCHAR szDestDirectory[MAX_PATH+1];

		LPITEMIDLIST pidlSourceParent=NULL;
		std::list<LPITEMIDLIST> SourceFolderList;
		GetShellDropSource(pDataObject,&pidlSourceParent,SourceFolderList);

		/* Items dragged out of a device (such as a phone) cannot be moved by the file system, even into a folder on a disk. They are
		transferred by this program, which copies them and then deletes them from the device, and which updates the tree afterwards. */
		TCHAR szSourceCheck[MAX_PATH];
		bool bSourceInDevice=(pidlSourceParent && !SHGetPathFromIDList(pidlSourceParent,szSourceCheck));

		if (!bSourceInDevice && SHGetPathFromIDList(pidlDirectory,szDestDirectory))
		{
			CDropHandler *pDropHandler=CDropHandler::CreateNew();
			pDropHandler->Drop(pDataObject, grfKeyState, pt, pdwEffect, m_hTreeView,
							   m_DragType, szDestDirectory, NULL);
			pDropHandler->Release();
		}
		else
		{
			/* The folder has no file system path (for example, a folder inside a phone), so the drop
			is handled by the shell's drop target for that folder. */
			DWORD dwEntryEffect=*pdwEffect;

			HRESULT hrDrop;
			DWORD dwTransferEffect=dwEntryEffect;
			bool bCancelled=false;

			if (m_DragType==DRAG_TYPE_RIGHTCLICK)
			{
				/* The shell's own menu for a device does its work in the background, so the tree could not be updated once it has
				finished. The choice is asked here, and the items are then transferred by this program. */
				HMENU hMenu=CreatePopupMenu();
				AppendMenu(hMenu,MF_STRING,1,_T("Copy here"));
				AppendMenu(hMenu,MF_STRING,2,_T("Move here"));
				AppendMenu(hMenu,MF_SEPARATOR,0,NULL);
				AppendMenu(hMenu,MF_STRING,3,_T("Cancel"));
				SetMenuDefaultItem(hMenu,(dwEntryEffect & DROPEFFECT_MOVE) ? 2 : 1,FALSE);

				SetForegroundWindow(m_hTreeView);
				int iCmd=TrackPopupMenu(hMenu,TPM_RETURNCMD|TPM_RIGHTBUTTON,pt.x,pt.y,0,m_hTreeView,NULL);
				DestroyMenu(hMenu);

				if (iCmd==1)
					dwTransferEffect=DROPEFFECT_COPY;
				else if (iCmd==2)
					dwTransferEffect=DROPEFFECT_MOVE;
				else
					bCancelled=true;
			}

			if (!bCancelled)
			{
				/* The shell's drop target for a device works in the background, so the tree could not be updated once it has finished.
				The items are transferred here instead, which returns when the operation has completed. */
				hrDrop=NShellFileOperations::TransferDataObject(m_hTreeView,pDataObject,pidlDirectory,NULL,dwTransferEffect);

				if (SUCCEEDED(hrDrop))
				{
					/* A move has already removed the originals, so the source must not delete them again. */
					*pdwEffect=(dwTransferEffect & DROPEFFECT_MOVE) ? DROPEFFECT_NONE : DROPEFFECT_COPY;
				}
				else
				{
					*pdwEffect=DROPEFFECT_NONE;
					MessageBox(m_hTreeView,_T("The items could not be dropped"),NULL,MB_ICONERROR|MB_OK);
				}
			}
			else
			{
				hrDrop=E_ABORT;
				*pdwEffect=DROPEFFECT_NONE;
			}

			if (SUCCEEDED(hrDrop))
			{
				/* A device does not report new or removed items, so the tree is updated here. */
				TCHAR szSourcePath[MAX_PATH];

				if ((dwTransferEffect & DROPEFFECT_MOVE) && pidlSourceParent && !SHGetPathFromIDList(pidlSourceParent,szSourcePath))
				{
					for each (auto pidlFolder in SourceFolderList)
						RemoveItemByPidl(pidlFolder);

					RefreshItemByPidl(pidlSourceParent);
				}

				/* A folder on a disk is watched, so the tree adds the new folder by itself. Refreshing it here as well would add it twice. */
				if (!SHGetPathFromIDList(pidlDirectory,szDestDirectory))
					RefreshItemByPidl(pidlDirectory);

				/* The list may show the folder that was dropped on, or the one that was moved from. */
				PostMessage(GetAncestor(m_hTreeView,GA_ROOT),WM_USER_TREEVIEW_DROPPED,0,0);
			}

		}

		for each (auto pidlFolder in SourceFolderList)
			CoTaskMemFree(pidlFolder);

		CoTaskMemFree(pidlSourceParent);
		CoTaskMemFree(pidlDirectory);
	}

	RestoreState();
	m_pDropTargetHelper->Drop(pDataObject,(POINT *)&pt,*pdwEffect);

	return S_OK;
}

void CMyTreeView::RestoreState(void)
{
	TreeView_Select(m_hTreeView,NULL,TVGN_DROPHILITE);
	m_bDragging=FALSE;
}