#include "stdafx.h"
#include <list>
#include <process.h>
#include "ShellBrowser.h"
#include "../Helper/Helper.h"
#include "../Helper/FileOperations.h"
#include "../Storage/Hold.h"

#define THUMBNAIL_ITEM_SPACING	 20

/* Thumbnails are extracted on threads of their own, apart from the thread that gets icons and column text, since extracting one
can take seconds. Items without a file system path (for example on a phone) have a thread to themselves, so that a slow device
does not hold up the thumbnails of other folders. The threads only extract the bitmaps. They are added to the list on the main
thread (see OnThumbnailReady()). */
struct ThumbnailRequest_t
{
	HWND hListView;
	HWND hOwner;
	int iTabId;
	unsigned int uGeneration;
	int iItemInternal;
	int iThumbnailSize;
	LPITEMIDLIST pidlFull; // NULL for a file of a device driver, which has the two below instead
	std::shared_ptr<NStorage::IStorageProvider> pProvider;
	std::wstring strPath;
};

struct ThumbnailLane_t
{
	std::list<ThumbnailRequest_t> Queue;
	HANDLE hThread;
	int nAPCsQueued;
	int nAPCsRun;
};

enum
{
	THUMBNAIL_LANE_FILES,
	THUMBNAIL_LANE_DEVICES,
	THUMBNAIL_LANE_COUNT
};

/* Guarded by g_csThumbnails. */
static ThumbnailLane_t g_ThumbnailLanes[THUMBNAIL_LANE_COUNT];

CRITICAL_SECTION g_csThumbnails;
BOOL g_bcsThumbnailInitialized=FALSE;

/* Only used on the main thread. */
static unsigned int g_uThumbnailGeneration=0;

void CShellBrowser::SetupThumbnailsView(void)
{
	/* Need to get the normal (32x32) image list for thumbnails, so that the regular size icon is shown for items with a thumbnail 
	that hasn't been found yet (and not the large or extra large icon). */
	IImageList *pImageList=NULL;
	SHGetImageList(SHIL_LARGE,IID_IImageList,(void **)&pImageList);
	ListView_SetImageList(m_hListView,(HIMAGELIST)pImageList,LVSIL_NORMAL);
	pImageList->Release();
	m_hListViewImageList=ListView_GetImageList(m_hListView,LVSIL_NORMAL);
	ListView_SetExtendedListViewStyleEx(m_hListView,LVS_EX_BORDERSELECT,LVS_EX_BORDERSELECT);
	ListView_SetIconSpacing(m_hListView,THUMBNAIL_ITEM_SPACING+m_ThumbnailSize,THUMBNAIL_ITEM_SPACING+m_ThumbnailSize);
	int nItems=ListView_GetItemCount(m_hListView);
	HIMAGELIST himl=ImageList_Create(m_ThumbnailSize,m_ThumbnailSize,ILC_COLOR32,nItems,nItems+100);
	ListView_SetImageList(m_hListView,himl,LVSIL_NORMAL);
	for (int i=0; i<nItems; i++)
	{
		LVITEM lvItem;
		lvItem.mask=LVIF_IMAGE;
		lvItem.iItem=i;
		lvItem.iSubItem=0;
		lvItem.iImage=I_IMAGECALLBACK;
		ListView_SetItem(m_hListView,&lvItem);
	}
	m_bThumbnailsSetup=TRUE;
}

void CShellBrowser::RemoveThumbnailsView(void)
{
	ListView_SetExtendedListViewStyleEx(m_hListView,LVS_EX_BORDERSELECT,0);
	ListView_SetIconSpacing(m_hListView,-1,-1);
	EmptyThumbnailsQueue();
	int nItems=ListView_GetItemCount(m_hListView);
	for (int i=0; i<nItems; i++)
	{
		LVITEM lvItem;
		lvItem.mask=LVIF_IMAGE;
		lvItem.iItem=i;
		lvItem.iSubItem=0;
		lvItem.iImage=I_IMAGECALLBACK;
		ListView_SetItem(m_hListView,&lvItem);
	}
	// Destroy the thumbnails imagelist
	HIMAGELIST himl=ListView_GetImageList(m_hListView,LVSIL_NORMAL);
	ImageList_Destroy(himl);
	m_bThumbnailsSetup=FALSE;
}

/* Drops the requests of this browser. A thumbnail that is being extracted is discarded when it arrives, as the generation has
changed. */
void CShellBrowser::EmptyThumbnailsQueue(void)
{
	EnterCriticalSection(&g_csThumbnails);
	for (auto &Lane : g_ThumbnailLanes)
	{
		for (auto itr=Lane.Queue.begin(); itr!=Lane.Queue.end(); )
		{
			if (itr->hListView==m_hListView)
			{
				CoTaskMemFree(itr->pidlFull);
				itr=Lane.Queue.erase(itr);
			}
			else
				++itr;
		}
	}
	LeaveCriticalSection(&g_csThumbnails);
	m_uThumbnailGeneration=++g_uThumbnailGeneration;
}

/* Takes the newest request of a lane. */
static bool RemoveFromThumbnailsFinderQueue(ThumbnailLane_t *pLane,ThumbnailRequest_t *pRequest)
{
	bool bQueueNotEmpty;
	EnterCriticalSection(&g_csThumbnails);
	if (pLane->Queue.empty())
	{
		bQueueNotEmpty=false;
		pLane->nAPCsRun++;
	}
	else
	{
		*pRequest=pLane->Queue.back();
		pLane->Queue.pop_back();
		bQueueNotEmpty=true;
	}
	LeaveCriticalSection(&g_csThumbnails);
	return bQueueNotEmpty;
}

static HBITMAP ExtractThumbnail(LPCITEMIDLIST pidlFull,int iThumbnailSize)
{
	HBITMAP hThumbnailBitmap=NULL;
	IShellFolder *pShellFolder;
	LPCITEMIDLIST pidlRelative;
	if (SUCCEEDED(SHBindToParent(pidlFull,IID_IShellFolder,(void **)&pShellFolder,&pidlRelative)))
	{
		IExtractImage *pExtractImage;
		if (SUCCEEDED(pShellFolder->GetUIObjectOf(NULL,1,&pidlRelative,IID_IExtractImage,NULL,(void **)&pExtractImage)))
		{
			DWORD dwFlags=IEIFLAG_OFFLINE|IEIFLAG_QUALITY;
			SIZE size={iThumbnailSize,iThumbnailSize};
			TCHAR szImage[MAX_PATH];
			DWORD dwPriority;
			pExtractImage->GetLocation(szImage,MAX_PATH,&dwPriority,&size,32,&dwFlags);
			if (FAILED(pExtractImage->Extract(&hThumbnailBitmap)))
				hThumbnailBitmap=NULL;
			pExtractImage->Release();
		}
		pShellFolder->Release();
	}
	return hThumbnailBitmap;
}

static void CALLBACK FindThumbnailAPC(ULONG_PTR dwParam)
{
	ThumbnailLane_t *pLane=reinterpret_cast<ThumbnailLane_t *>(dwParam);
	ThumbnailRequest_t Request;
	while (RemoveFromThumbnailsFinderQueue(pLane,&Request))
	{
		HBITMAP hThumbnailBitmap=NULL;

		if (!Request.pProvider)
			hThumbnailBitmap=ExtractThumbnail(Request.pidlFull,Request.iThumbnailSize);
		else if (FAILED(Request.pProvider->GetThumbnail(Request.strPath.c_str(),Request.iThumbnailSize,&hThumbnailBitmap)))
			hThumbnailBitmap=NULL;

		CoTaskMemFree(Request.pidlFull);
		Request.pProvider.reset();
		if (hThumbnailBitmap)
		{
			ThumbnailResult_t *pResult=new ThumbnailResult_t;
			pResult->uGeneration=Request.uGeneration;
			pResult->iItemInternal=Request.iItemInternal;
			pResult->hBitmap=hThumbnailBitmap;
			if (!PostMessage(Request.hOwner,WM_USER_THUMBNAILREADY,Request.iTabId,(LPARAM)pResult))
				CShellBrowser::DiscardThumbnail(pResult);
		}
	}
}

static unsigned __stdcall ThumbnailThreadProc(void *pParam)
{
	UNREFERENCED_PARAMETER(pParam);
	// Apartment threaded, as the icon thread is
	CoInitializeEx(NULL,COINIT_APARTMENTTHREADED);
	for (;;)
		SleepEx(INFINITE,TRUE);
}

void CShellBrowser::AddToThumbnailFinderQueue(LPARAM lParam)
{
	/* A folder of a phone keeps its icon. */
	if (IsLocationFolder() && (!m_pDeviceProvider || (m_pwfdFiles[(int)lParam].dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)))
		return;

	ThumbnailRequest_t Request;
	Request.hListView=m_hListView;
	Request.hOwner=m_hOwner;
	Request.iTabId=m_ID;
	Request.uGeneration=m_uThumbnailGeneration;
	Request.iItemInternal=(int)lParam;
	Request.iThumbnailSize=m_ThumbnailSize;
	bool bHasPath=false;

	if (IsLocationFolder())
	{
		Request.pidlFull=NULL;
		Request.pProvider=NStorage::HoldProvider(m_pDeviceProvider);
		Request.strPath=m_Location.strPath+L"\\"+m_pwfdFiles[(int)lParam].cFileName;
	}
	else
	{
		Request.pidlFull=ILCombine(m_pidlDirectory,m_pExtraItemInfo[(int)lParam].pridl);
		bHasPath=m_pExtraItemInfo[(int)lParam].bHasPath;
	}

	EnterCriticalSection(&g_csThumbnails);
	ThumbnailLane_t &Lane=g_ThumbnailLanes[bHasPath ? THUMBNAIL_LANE_FILES : THUMBNAIL_LANE_DEVICES];
	if (!Lane.hThread)
	{
		Lane.hThread=(HANDLE)_beginthreadex(NULL,0,ThumbnailThreadProc,NULL,0,NULL);
		if (Lane.hThread)
			SetThreadPriority(Lane.hThread,THREAD_PRIORITY_BELOW_NORMAL);
	}
	if (Lane.hThread)
	{
		Lane.Queue.push_back(Request);
		if (Lane.nAPCsRun==Lane.nAPCsQueued)
		{
			Lane.nAPCsQueued++;
			QueueUserAPC(FindThumbnailAPC,Lane.hThread,(ULONG_PTR)&Lane);
		}
	}
	else
		CoTaskMemFree(Request.pidlFull);
	LeaveCriticalSection(&g_csThumbnails);
}

void CShellBrowser::DiscardThumbnail(ThumbnailResult_t *pResult)
{
	DeleteObject(pResult->hBitmap);
	delete pResult;
}

/*
This puts the thumbnail that was extracted for a file into the image list, and sets the index of the new image as the image for
the file. Bitmap creation occurs as follows:
1. A new bitmap is created with the same width and height as the thumbnail box, and has its background set to the same color as the
   listview background
2. The thumbnail bitmap is drawn on top of the new bitmap in a centered position
3. The combined bitmap is then added to the imagelist for the listview
4. The original item is found using its lParam value
5. The image index for the new item is set to be the index of the combined bitmap in the imagelist */
void CShellBrowser::OnThumbnailReady(ThumbnailResult_t *pResult)
{
	if (pResult->uGeneration==m_uThumbnailGeneration && m_ViewMode==VM_THUMBNAILS)
	{
		LVFINDINFO lvfi;
		lvfi.flags=LVFI_PARAM;
		lvfi.lParam=pResult->iItemInternal;
		int iItem=ListView_FindItem(m_hListView,-1,&lvfi);
		if (iItem!=-1)
		{
			LVITEM lvItem;
			lvItem.mask=LVIF_IMAGE;
			lvItem.iItem=iItem;
			lvItem.iSubItem=0;
			lvItem.iImage=GetIconThumbnail(THUMBNAIL_TYPE_EXTRACTED,0,pResult->hBitmap);
			ListView_SetItem(m_hListView,&lvItem);
		}
	}
	DiscardThumbnail(pResult);
}
int CShellBrowser::GetIconThumbnail(int iType,int iInternalIndex,HBITMAP hThumbnailBitmap)
{
	HIMAGELIST himl;
	HBRUSH hbr;
	HDC hdc=GetDC(m_hListView);
	HDC hdcBacking=CreateCompatibleDC(hdc);
	// Backing bitmap
	HBITMAP hBackingBitmap=CreateCompatibleBitmap(hdc,m_ThumbnailSize,m_ThumbnailSize);
	HBITMAP hBackingBitmapOld=(HBITMAP)SelectObject(hdcBacking,hBackingBitmap);
	// Set the background of the new bitmap to be the same color as the	background in the listview
	hbr=CreateSolidBrush(ListView_GetBkColor(m_hListView));
	RECT rect={0,0,m_ThumbnailSize,m_ThumbnailSize};
	FillRect(hdcBacking,&rect,hbr);
	if (iType==THUMBNAIL_TYPE_ICON)
		DrawIconThumbnailInternal(hdcBacking,iInternalIndex);
	else if (iType==THUMBNAIL_TYPE_EXTRACTED)
		DrawThumbnailInternal(hdcBacking,hThumbnailBitmap);
	/* Clean up. Everything except the backing bitmap should be	deleted here (at the very least, the backing bitmap needs to be
	   selected out of its DC). */
	SelectObject(hdcBacking,hBackingBitmapOld);
	DeleteDC(hdcBacking);
	ReleaseDC(m_hListView,hdc);
	himl=ListView_GetImageList(m_hListView,LVSIL_NORMAL);
	int iImage=ImageList_Add(himl,hBackingBitmap,NULL);
	DeleteObject(hBackingBitmap);
	return iImage;
}

void CShellBrowser::DrawIconThumbnailInternal(HDC hdcBacking,int iInternalIndex)
{
	SHFILEINFO shfi;
	if (IsLocationFolder())
		shfi.iIcon=GetFileTypeIcon(iInternalIndex);
	else
	{
		LPITEMIDLIST pidlFull=ILCombine(m_pidlDirectory,m_pExtraItemInfo[iInternalIndex].pridl);
		SHGetFileInfo((LPCTSTR)pidlFull,0,&shfi,sizeof(shfi),SHGFI_PIDL|SHGFI_SYSICONINDEX);
		CoTaskMemFree(pidlFull);
	}
	HICON hIcon=ImageList_GetIcon(m_hListViewImageList,shfi.iIcon,ILD_NORMAL);
	int iIconWidth,iIconHeight;
	ImageList_GetIconSize(m_hListViewImageList,&iIconWidth,&iIconHeight);
	DrawIconEx(hdcBacking,(m_ThumbnailSize-iIconWidth)/2,(m_ThumbnailSize-iIconHeight)/2,hIcon,0,0,NULL,NULL,DI_NORMAL);
	DestroyIcon(hIcon);
}

void CShellBrowser::DrawThumbnailInternal(HDC hdcBacking,HBITMAP hThumbnailBitmap)
{
	HDC hdcThumbnail=CreateCompatibleDC(hdcBacking);
	HBITMAP hThumbnailBitmapOld=(HBITMAP)SelectObject(hdcThumbnail,hThumbnailBitmap);
	BITMAP bm;
	GetObject(hThumbnailBitmap,sizeof(BITMAP),&bm);
	// Now, draw the thumbnail bitmap (in its centered position) directly on top of the new bitmap
	BitBlt(hdcBacking,(m_ThumbnailSize-bm.bmWidth)/2,(m_ThumbnailSize-bm.bmHeight)/2,m_ThumbnailSize,m_ThumbnailSize,hdcThumbnail,0,0,SRCCOPY);
	SelectObject(hdcThumbnail,hThumbnailBitmapOld);
	DeleteDC(hdcThumbnail);
}

