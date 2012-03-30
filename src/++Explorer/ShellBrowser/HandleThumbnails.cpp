#include "stdafx.h"
#include <list>
#include "ShellBrowser.h"
#include "../Helper/Helper.h"
#include "../Helper/FileOperations.h"


bool RemoveFromThumbnailsFinderQueue(FolderListViewInfo_t *pListViewInfo,HANDLE hStopEvent);

std::list<FolderListViewInfo_t>	g_ThumbnailQueue;
CRITICAL_SECTION g_csThumbnails;
BOOL g_bcsThumbnailInitialized=FALSE;

int g_nThumbnailAPCsQueued=0;
int g_nThumbnailAPCsRun=0;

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
	ListView_SetIconSpacing(m_hListView,THUMBNAIL_ITEM_HORIZONTAL_SPACING+THUMBNAIL_ITEM_WIDTH,THUMBNAIL_ITEM_VERTICAL_SPACING+THUMBNAIL_ITEM_HEIGHT);
	int nItems=ListView_GetItemCount(m_hListView);
	HIMAGELIST himl=ImageList_Create(THUMBNAIL_ITEM_WIDTH,THUMBNAIL_ITEM_HEIGHT,ILC_COLOR32,nItems,nItems+100);
	ListView_SetImageList(m_hListView,himl,LVSIL_NORMAL);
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

void CShellBrowser::EmptyThumbnailsQueue(void)
{
	EnterCriticalSection(&g_csThumbnails);
	g_ThumbnailQueue.clear();
	LeaveCriticalSection(&g_csThumbnails);
}

void CShellBrowser::AddToThumbnailFinderQueue(LPARAM lParam)
{
	EnterCriticalSection(&g_csThumbnails);
	FolderListViewInfo_t lvil;
	lvil.hListView=m_hListView;
	lvil.iItem=(int)lParam;
	lvil.pidlFull=ILCombine(m_pidlDirectory,m_pExtraItemInfo[(int)lParam].pridl);
	lvil.m_pExtraItemInfo=&m_pExtraItemInfo[(int)lParam];
	lvil.hEvent=m_hIconEvent;
	g_ThumbnailQueue.push_back(lvil);
	if (g_nThumbnailAPCsRun==g_nThumbnailAPCsQueued)
	{
		g_nThumbnailAPCsQueued++;
		QueueUserAPC(FindThumbnailAPC,m_hThread,(ULONG_PTR)this);
	}
	LeaveCriticalSection(&g_csThumbnails);
}

bool RemoveFromThumbnailsFinderQueue(FolderListViewInfo_t *pListViewInfo,HANDLE hStopEvent)
{
	bool bQueueNotEmpty;
	EnterCriticalSection(&g_csThumbnails);
	if (g_ThumbnailQueue.empty()==TRUE)
	{
		bQueueNotEmpty=false;
		g_nThumbnailAPCsRun++;
	}
	else
	{
		std::list<FolderListViewInfo_t>::iterator itr;
		itr=g_ThumbnailQueue.end();
		itr--;
		*pListViewInfo=*itr;
		g_ThumbnailQueue.erase(itr);
		bQueueNotEmpty=true;
	}
	LeaveCriticalSection(&g_csThumbnails);
	return bQueueNotEmpty;
}

/*
This creates the thumbnail bitmap for a file, adds it to the current image list, and then sets the index of the new image as the
image for the specified file. Bitmap creation occurs as follows:
1. Thumbnail bitmap is extracted
2. A new bitmap is created with the same width and height as the thumbnail box, and has its background set to the same color as the
   listview background
3. The thumbnail bitmap is drawn on top of the new bitmap in a centered position
4. The combined bitmap is then added to the imagelist for the listview
5. The original item is found using its lParam value
6. The image index for the new item is set to be the index of the combined bitmap in the imagelist */
void CALLBACK FindThumbnailAPC(ULONG_PTR dwParam)
{
	CShellBrowser *pShellBrowser=(CShellBrowser*)(dwParam);
	// If this module is in the process of been shutdown, DO NOT load any more thumbnails
	if (pShellBrowser->m_bNotifiedOfTermination)
		return;

	FolderListViewInfo_t pListViewInfo;
	bool bQueueNotEmpty=RemoveFromThumbnailsFinderQueue(&pListViewInfo,NULL);
	while (bQueueNotEmpty)
	{	
		LPITEMIDLIST pidlParent=ILClone(pListViewInfo.pidlFull);
		ILRemoveLastID(pidlParent);
		LPITEMIDLIST pridl=ILClone(ILFindLastID(pListViewInfo.pidlFull));
		IShellFolder *pShellDesktop;
		if (SUCCEEDED(SHGetDesktopFolder(&pShellDesktop)))
		{
			IShellFolder *pShellFolder;
			if (SUCCEEDED(pShellDesktop->BindToObject(pidlParent,NULL,IID_IShellFolder,(void **)&pShellFolder)))
			{
				IExtractImage *pExtractImage;
				if (SUCCEEDED(pShellFolder->GetUIObjectOf(NULL,1,(LPCITEMIDLIST *)&pridl,IID_IExtractImage,NULL,(void **)&pExtractImage)))
				{
					DWORD dwFlags=IEIFLAG_OFFLINE|IEIFLAG_QUALITY;
					SIZE size;
					size.cx=THUMBNAIL_ITEM_WIDTH;
					size.cy=THUMBNAIL_ITEM_HEIGHT;
					TCHAR szImage[MAX_PATH];
					DWORD dwPriority;
					pExtractImage->GetLocation(szImage,MAX_PATH,&dwPriority,&size,32,&dwFlags);
					HBITMAP hThumbnailBitmap;
					if (SUCCEEDED(pExtractImage->Extract(&hThumbnailBitmap)))
					{
						int iImage=pShellBrowser->GetIconThumbnail(THUMBNAIL_TYPE_EXTRACTED,0,hThumbnailBitmap);
						LVFINDINFO lvfi;
						lvfi.flags=LVFI_PARAM;
						lvfi.lParam=pListViewInfo.iItem;
						int iItem=ListView_FindItem(pListViewInfo.hListView,-1,&lvfi);
						if (iItem!=-1)
						{
							LVITEM lvItem;
							lvItem.mask=LVIF_IMAGE;
							lvItem.iItem=iItem;
							lvItem.iSubItem=0;
							lvItem.iImage=iImage;
							ListView_SetItem(pListViewInfo.hListView,&lvItem);
						}
						DeleteObject(hThumbnailBitmap);
					}
					pExtractImage->Release();
				}
				pShellFolder->Release();
			}
			pShellDesktop->Release();
		}
		CoTaskMemFree(pidlParent);
		CoTaskMemFree(pridl);
		bQueueNotEmpty=RemoveFromThumbnailsFinderQueue(&pListViewInfo,NULL);
	}
	return;
}

int CShellBrowser::GetIconThumbnail(int iType,int iInternalIndex,HBITMAP hThumbnailBitmap)
{
	HIMAGELIST himl;
	HBRUSH hbr;
	HDC hdc=GetDC(m_hListView);
	HDC hdcBacking=CreateCompatibleDC(hdc);
	// Backing bitmap
	HBITMAP hBackingBitmap=CreateCompatibleBitmap(hdc,THUMBNAIL_ITEM_WIDTH,THUMBNAIL_ITEM_HEIGHT);
	HBITMAP hBackingBitmapOld=(HBITMAP)SelectObject(hdcBacking,hBackingBitmap);
	// Set the background of the new bitmap to be the same color as the	background in the listview
	hbr=CreateSolidBrush(ListView_GetBkColor(m_hListView));
	RECT rect={0,0,THUMBNAIL_ITEM_WIDTH,THUMBNAIL_ITEM_HEIGHT};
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
	LPITEMIDLIST pidlFull=ILCombine(m_pidlDirectory,m_pExtraItemInfo[iInternalIndex].pridl);
	SHFILEINFO shfi;
	SHGetFileInfo((LPCTSTR)pidlFull,0,&shfi,sizeof(shfi),SHGFI_PIDL|SHGFI_SYSICONINDEX);
	HICON hIcon=ImageList_GetIcon(m_hListViewImageList,shfi.iIcon,ILD_NORMAL);
	int iIconWidth,iIconHeight;
	ImageList_GetIconSize(m_hListViewImageList,&iIconWidth,&iIconHeight);
	DrawIconEx(hdcBacking,(THUMBNAIL_ITEM_WIDTH-iIconWidth)/2,(THUMBNAIL_ITEM_HEIGHT-iIconHeight)/2,hIcon,0,0,NULL,NULL,DI_NORMAL);
	DestroyIcon(hIcon);
}

void CShellBrowser::DrawThumbnailInternal(HDC hdcBacking,HBITMAP hThumbnailBitmap)
{
	HDC hdcThumbnail=CreateCompatibleDC(hdcBacking);
	HBITMAP hThumbnailBitmapOld=(HBITMAP)SelectObject(hdcThumbnail,hThumbnailBitmap);
	BITMAP bm;
	GetObject(hThumbnailBitmap,sizeof(BITMAP),&bm);
	// Now, draw the thumbnail bitmap (in its centered position) directly on top of the new bitmap
	BitBlt(hdcBacking,(THUMBNAIL_ITEM_WIDTH-bm.bmWidth)/2,(THUMBNAIL_ITEM_HEIGHT-bm.bmHeight)/2,
				 THUMBNAIL_ITEM_WIDTH,THUMBNAIL_ITEM_HEIGHT,hdcThumbnail,0,0,SRCCOPY);
	SelectObject(hdcThumbnail,hThumbnailBitmapOld);
	DeleteDC(hdcThumbnail);
}