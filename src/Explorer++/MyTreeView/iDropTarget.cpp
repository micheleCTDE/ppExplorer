/******************************************************************
 *
 * Project: MyTreeView
 * File: iDropTarget.cpp
 * License: GPL - See COPYING in the top level directory
 *
 * Provides support for acting as a drop target.
 *
 * Written by David Erceg
 * www.explorerplusplus.com
 *
 *****************************************************************/

#include "stdafx.h"
#include "MyTreeView.h"
#include "MyTreeViewInternal.h"
#include "../Helper/Helper.h"
#include "../Helper/DropHandler.h"
#include "../Helper/ShellHelper.h"
#include "../Helper/Macros.h"


#define MIN_X_POS	10
#define MIN_Y_POS	10


void CALLBACK DragExpandTimerProc(HWND hwnd, UINT uMsg, UINT_PTR idEvent, DWORD dwTime);


HRESULT _stdcall CMyTreeView::DragEnter(IDataObject *pDataObject,
DWORD grfKeyState,POINTL pt,DWORD *pdwEffect)
{
	m_pDataObject = pDataObject;
	m_bDragging = TRUE;

	std::list<FORMATETC> ftcList;
	CDropHandler::GetDropFormats(ftcList);

	BOOL bDataAccept = FALSE;

	/* Check whether the drop source has the type of data
	that is needed for this drag operation. */
	for each(auto ftc in ftcList)
	{
		if(pDataObject->QueryGetData(&ftc) == S_OK)
		{
			bDataAccept = TRUE;
			break;
		}
	}

	if(bDataAccept)
	{
		m_bDataAccept = TRUE;

		GetCurrentDragEffect(grfKeyState,*pdwEffect,&pt);
	}
	else
	{
		/* The clipboard contains data that we cannot copy/move. */
		m_bDataAccept	= FALSE;
		*pdwEffect		= DROPEFFECT_NONE;
	}

	m_hDragOverItem=NULL;

	if(grfKeyState & MK_LBUTTON)
		m_DragType = DRAG_TYPE_LEFTCLICK;
	else if(grfKeyState & MK_RBUTTON)
		m_DragType = DRAG_TYPE_RIGHTCLICK;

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
	if (tvht.hItem)
	{
		bOnSameDrive=CheckItemLocations(m_pDataObject, tvht.hItem, 0);
		dwEffect = DetermineCurrentDragEffect(grfKeyState, dwCurrentEffect,
											  m_bDataAccept, bOnSameDrive);
	}
	else
	{
		dwEffect=DROPEFFECT_NONE;
	}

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
	*pdwEffect = GetCurrentDragEffect(grfKeyState,*pdwEffect,&pt);

	/* Notify the drop helper of the current operation. */
	m_pDropTargetHelper->DragOver((LPPOINT)&pt,*pdwEffect);
	ScreenToClient(m_hTreeView,(LPPOINT)&pt);

	// Scroll if necessary
	RECT rc;
	GetClientRect(m_hTreeView,&rc);

	if(pt.x < MIN_X_POS)
		SendMessage(m_hTreeView,WM_HSCROLL,SB_LINELEFT,NULL);
	else if(pt.x > (rc.right - MIN_X_POS))
		SendMessage(m_hTreeView,WM_HSCROLL,SB_LINERIGHT,NULL);

	if(pt.y < MIN_Y_POS)
		SendMessage(m_hTreeView,WM_VSCROLL,SB_LINEUP,NULL);
	else if(pt.y > (rc.bottom - MIN_Y_POS))
		SendMessage(m_hTreeView,WM_VSCROLL,SB_LINEDOWN,NULL);

	TVHITTESTINFO tvht=GetHitItem();
	if (tvht.hItem)
	{
		/* The mouse is over an item, so select that item. */
		TreeView_Select(m_hTreeView, tvht.hItem, TVGN_DROPHILITE);

		if (m_hDragOverItem != tvht.hItem)
		{
			m_hDragOverItem = tvht.hItem;
			SetTimer(m_hTreeView,DRAGEXPAND_TIMER_ID,DRAGEXPAND_TIMER_ELAPSE,
				DragExpandTimerProc);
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
BOOL CMyTreeView::CheckItemLocations(IDataObject *pDataObject,HTREEITEM hItem,
int iDroppedItem)
{
	FORMATETC	ftc;
	STGMEDIUM	stg;
	DROPFILES	*pdf = NULL;
	LPITEMIDLIST	pidlDest = NULL;
	TCHAR		szDestDirectory[MAX_PATH];
	TCHAR		szFullFileName[MAX_PATH];
	HRESULT		hr;
	BOOL		bOnSameDrive = FALSE;
	int			nDroppedFiles;

	ftc.cfFormat	= CF_HDROP;
	ftc.ptd			= NULL;
	ftc.dwAspect	= DVASPECT_CONTENT;
	ftc.lindex		= -1;
	ftc.tymed		= TYMED_HGLOBAL;

	hr = pDataObject->GetData(&ftc,&stg);

	if(hr == S_OK)
	{
		pdf = (DROPFILES *)GlobalLock(stg.hGlobal);

		if(pdf != NULL)
		{
			/* Request a count of the number of files that have been dropped. */
			nDroppedFiles = DragQueryFile((HDROP)pdf,0xFFFFFFFF,NULL,NULL);

			if(iDroppedItem < nDroppedFiles)
			{
				pidlDest = BuildPath(hItem);

				if(pidlDest != NULL)
				{
					/* Determine the name of the first dropped file. */
					DragQueryFile((HDROP)pdf,iDroppedItem,szFullFileName,
						SIZEOF_ARRAY(szFullFileName));

					GetDisplayName(pidlDest,szDestDirectory,SHGDN_FORPARSING);

					bOnSameDrive = PathIsSameRoot(szDestDirectory,szFullFileName);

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

HRESULT _stdcall CMyTreeView::Drop(IDataObject *pDataObject,DWORD grfKeyState,
POINTL pt,DWORD *pdwEffect)
{
	KillTimer(m_hTreeView,DRAGEXPAND_TIMER_ID);

	TVHITTESTINFO tvht=GetHitItem();
	if (tvht.hItem && m_bDataAccept)
	{
		LPITEMIDLIST pidlDirectory=BuildPath(tvht.hItem);

		TCHAR szDestDirectory[MAX_PATH + 1];
		GetDisplayName(pidlDirectory,szDestDirectory,SHGDN_FORPARSING);

		CDropHandler *pDropHandler = CDropHandler::CreateNew();
		pDropHandler->Drop(pDataObject, grfKeyState, pt, pdwEffect, m_hTreeView,
						   m_DragType, szDestDirectory, NULL, FALSE);
		pDropHandler->Release();

		CoTaskMemFree(pidlDirectory);
	}

	RestoreState();
	m_pDropTargetHelper->Drop(pDataObject,(POINT *)&pt,*pdwEffect);

	return S_OK;
}

void CMyTreeView::RestoreState(void)
{
	TreeView_Select(m_hTreeView,NULL,TVGN_DROPHILITE);
	m_bDragging = FALSE;
}