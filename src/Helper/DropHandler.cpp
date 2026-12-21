#include "stdafx.h"
#include "DropHandler.h"
#include "ShellFileOperations.h"
#include "ContextMenuManager.h"
#include "Macros.h"


#define WM_APP_COPYOPERATIONFINISHED	(WM_APP+1)
#define SUBCLASS_ID	10000

/* See: http://msdn.microsoft.com/en-us/library/bb776902(v=VS.85).aspx#CFSTR_SHELLIDLIST */
#define HIDA_GetPIDLFolder(pida) (LPCITEMIDLIST)(((LPBYTE)pida)+(pida)->aoffset[0])
#define HIDA_GetPIDLItem(pida, i) (LPCITEMIDLIST)(((LPBYTE)pida)+(pida)->aoffset[i+1])


struct HANDLETOMAPPINGS
{
	UINT			uNumberOfMappings;
	LPSHNAMEMAPPING	lpSHNameMapping;
};

struct PastedFilesInfo_t
{
	CReferenceCount			*pReferenceCount;

	HWND					hwnd;
	std::list<std::wstring>	FullFilenameList;
	std::wstring			strDestDirectory;
	BOOL					bCopy;
	BOOL					bRenameOnCollision;

	IDataObjectAsyncCapability			*pao;

	IDropFilesCallback		*pDropFilesCallback;
	POINT					pt;
};

struct AsyncOperationInfo_t
{
	IDataObjectAsyncCapability	*pao;
	HRESULT			hr;
	DWORD			dwEffect;
};

DWORD WINAPI CopyDroppedFilesInternalAsyncStub(LPVOID lpParameter);
BOOL CopyDroppedFilesInternalAsync(PastedFilesInfo_t *ppfi);
LRESULT CALLBACK DropWindowSubclass(HWND hwnd,UINT uMsg,WPARAM wParam,LPARAM lParam,UINT_PTR uIdSubclass,DWORD_PTR dwRefData);


CDropSource::CDropSource(DragTypes_t DragType)
{
	m_lRefCount=1;
	m_DragType=DragType;
}

CDropSource::~CDropSource()
{

}

/* IUnknown interface members. */
HRESULT __stdcall CDropSource::QueryInterface(REFIID iid, void **ppvObject)
{
	*ppvObject=NULL;

	if (iid==IID_IDropSource || iid==IID_IUnknown)
	{
		*ppvObject=this;
	}

	if (*ppvObject)
	{
		AddRef();
		return S_OK;
	}

	return E_NOINTERFACE;
}

ULONG __stdcall CDropSource::AddRef(void)
{
	return InterlockedIncrement(&m_lRefCount);
}

ULONG __stdcall CDropSource::Release(void)
{
	LONG lCount=InterlockedDecrement(&m_lRefCount);

	if (lCount==0)
	{
		delete this;
		return 0;
	}

	return lCount;
}


HRESULT _stdcall CDropSource::QueryContinueDrag(BOOL fEscapePressed,DWORD grfKeyState)
{
	DWORD dwStopButton=0;

	if (m_DragType==DRAG_TYPE_LEFTCLICK)
	{
		if ((grfKeyState & MK_LBUTTON)==0)
			return DRAGDROP_S_DROP;

		dwStopButton=MK_RBUTTON;
	}
	else if (m_DragType==DRAG_TYPE_RIGHTCLICK)
	{
		if ((grfKeyState & MK_RBUTTON)==0)
			return DRAGDROP_S_DROP;

		dwStopButton=MK_LBUTTON;
	}

	if (fEscapePressed==TRUE || grfKeyState & dwStopButton)
		return DRAGDROP_S_CANCEL;

	return S_OK;
}

HRESULT _stdcall CDropSource::GiveFeedback(DWORD dwEffect)
{
	return DRAGDROP_S_USEDEFAULTCURSORS;
}

/* Drop formats supported. */
FORMATETC	CDropHandler::m_ftcHDrop={CF_HDROP,NULL,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};
FORMATETC	CDropHandler::m_ftcFileDescriptorA={(CLIPFORMAT)RegisterClipboardFormat(CFSTR_FILEDESCRIPTORA),NULL,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};
FORMATETC	CDropHandler::m_ftcFileDescriptorW={(CLIPFORMAT)RegisterClipboardFormat(CFSTR_FILEDESCRIPTORW),NULL,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};
FORMATETC	CDropHandler::m_ftcShellIDList={(CLIPFORMAT)RegisterClipboardFormat(CFSTR_SHELLIDLIST),NULL,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};
FORMATETC	CDropHandler::m_ftcText={CF_TEXT,NULL,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};
FORMATETC	CDropHandler::m_ftcUnicodeText={CF_UNICODETEXT,NULL,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};
FORMATETC	CDropHandler::m_ftcDIBV5={CF_DIBV5,NULL,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};

CDropHandler::CDropHandler()
{
	m_bFromDragDrop=FALSE;
}

CDropHandler::~CDropHandler()
{
}

CDropHandler *CDropHandler::CreateNew()
{
	return new CDropHandler();
}

HRESULT CDropHandler::GetDropFormats(std::list<FORMATETC> &ftcList)
{
	ftcList.push_back(m_ftcHDrop);
	ftcList.push_back(m_ftcFileDescriptorA);
	ftcList.push_back(m_ftcFileDescriptorW);
	ftcList.push_back(m_ftcShellIDList);
	ftcList.push_back(m_ftcText);
	ftcList.push_back(m_ftcUnicodeText);
	ftcList.push_back(m_ftcDIBV5);
	return S_OK;
}

void CDropHandler::Drop(IDataObject *pDataObject,DWORD grfKeyState,POINTL ptl,DWORD *pdwEffect,
						HWND hwndDrop,DragTypes_t DragType,TCHAR *szDestDirectory,
						IDropFilesCallback *pDropFilesCallback)
{
	m_bFromDragDrop=TRUE;
	m_pDataObject=pDataObject;
	m_grfKeyState=grfKeyState;
	m_ptl=ptl;
	m_dwEffect=*pdwEffect;
	m_hwndDrop=hwndDrop;
	m_DragType=DragType;
	m_szDestDirectory=szDestDirectory;
	m_pDropFilesCallback=pDropFilesCallback;

	switch (m_DragType)
	{
	case DRAG_TYPE_LEFTCLICK:
		HandleLeftClickDrop(m_pDataObject,&m_ptl);
		break;

	case DRAG_TYPE_RIGHTCLICK:
		HandleRightClickDrop();
		break;
	}
}

void CDropHandler::CopyClipboardData(IDataObject *pDataObject,HWND hwndDrop,
						TCHAR *szDestDirectory,IDropFilesCallback *pDropFilesCallback)
{
	m_bFromDragDrop=FALSE;
	m_pDataObject=pDataObject;
	m_dwEffect=DROPEFFECT_COPY;
	m_hwndDrop=hwndDrop;
	m_szDestDirectory=szDestDirectory;
	m_pDropFilesCallback= pDropFilesCallback;

	POINTL ptl={0,0};

	HandleLeftClickDrop(m_pDataObject,&ptl);
}

void CDropHandler::HandleLeftClickDrop(IDataObject *pDataObject,POINTL *pptl)
{
	FORMATETC ftc;
	STGMEDIUM stg;
	DWORD *pdwEffect=NULL;
	DWORD dwEffect=DROPEFFECT_NONE;
	BOOL bPrefferedEffect=FALSE;
	POINT pt;

	pt.x=pptl->x;
	pt.y=pptl->y;

	SetFORMATETC(&ftc,(CLIPFORMAT)RegisterClipboardFormat(CFSTR_PREFERREDDROPEFFECT),
		NULL,DVASPECT_CONTENT,-1,TYMED_HGLOBAL);

	/* Check if the data has a preferred drop effect
	(i.e. copy or move). */
	HRESULT hr=pDataObject->GetData(&ftc,&stg);

	if (hr==S_OK)
	{
		pdwEffect=(DWORD *)GlobalLock(stg.hGlobal);

		if (pdwEffect)
		{
			if (*pdwEffect!=DROPEFFECT_NONE)
			{
				dwEffect=*pdwEffect;
				bPrefferedEffect=TRUE;

				GlobalUnlock(stg.hGlobal);
			}
		}

		ReleaseStgMedium(&stg);
	}

	HRESULT hrCopy=E_FAIL;
	std::list<std::wstring> PastedFileList;

	if (CheckDropFormatSupported(pDataObject,&m_ftcHDrop))
	{
		hrCopy=CopyHDropData(pDataObject,bPrefferedEffect,dwEffect,
			PastedFileList);
	}
	else if (CheckDropFormatSupported(pDataObject,&m_ftcShellIDList))
	{
		/* A preferred drop effect is only used for a paste (cut or copy on the clipboard). A drag and drop is decided by the effect of
		the drop, so that it behaves the same wherever it is dropped. */
		hrCopy=CopyShellIDListData(pDataObject,PastedFileList,(bPrefferedEffect && !m_bFromDragDrop) ? DROPEFFECT_NONE : m_dwEffect);
	}
	else if (CheckDropFormatSupported(pDataObject,&m_ftcFileDescriptorW))
	{
		hrCopy=CopyUnicodeFileDescriptorData(pDataObject,PastedFileList);
	}
	else if (CheckDropFormatSupported(pDataObject,&m_ftcFileDescriptorA))
	{
		hrCopy=CopyAnsiFileDescriptorData(pDataObject,PastedFileList);
	}
	else if (CheckDropFormatSupported(pDataObject,&m_ftcUnicodeText))
	{
		hrCopy=CopyUnicodeTextData(pDataObject,PastedFileList);
	}
	else if (CheckDropFormatSupported(pDataObject,&m_ftcText))
	{
		hrCopy=CopyAnsiTextData(pDataObject,PastedFileList);
	}
	else if (CheckDropFormatSupported(pDataObject,&m_ftcDIBV5))
	{
		hrCopy=CopyDIBV5Data(pDataObject,PastedFileList);
	}

	if (hrCopy==S_OK &&
		PastedFileList.size()>0)
	{
		/* The data was copied successfully, so notify
		the caller via the specified callback interface. */
		if (m_pDropFilesCallback)
		{
			m_pDropFilesCallback->OnDropFile(PastedFileList,&pt);
		}
	}
}

/* Some applications (e.g. Thunderbird) may indicate via
QueryGetData() that they support a particular drop format,
even though a corresponding call to GetData() fails.
Therefore, we'll actually attempt to query the data using
GetData(). */
BOOL CDropHandler::CheckDropFormatSupported(IDataObject *pDataObject,FORMATETC *pftc)
{
	HRESULT hr;

	/* When using QueryGetData(), the line index
	must be -1. This may not be the case when calling
	GetData(). */
	LONG lindex=pftc->lindex;
	pftc->lindex=-1;
	
	hr=pDataObject->QueryGetData(pftc);

	pftc->lindex=lindex;

	if (hr!=S_OK)
	{
		return FALSE;
	}

	STGMEDIUM stg;
	hr=pDataObject->GetData(pftc,&stg);

	if (hr!=S_OK)
	{
		return FALSE;
	}

	ReleaseStgMedium(&stg);

	return TRUE;
}

HRESULT CDropHandler::CopyHDropData(IDataObject *pDataObject,BOOL bPrefferedEffect,DWORD dwEffect,std::list<std::wstring> &PastedFileList)
{
	STGMEDIUM stg;
	HRESULT hr=pDataObject->GetData(&m_ftcHDrop,&stg);

	if (hr==S_OK)
	{
		HDROP hd=reinterpret_cast<HDROP>(GlobalLock(stg.hGlobal));

		if (hd)
		{
			CopyDroppedFiles(hd,bPrefferedEffect,dwEffect);
			GlobalUnlock(stg.hGlobal);
		}

		ReleaseStgMedium(&stg);
	}

	return hr;
}

HRESULT CDropHandler::CopyShellIDListData(IDataObject *pDataObject,std::list<std::wstring> &PastedFileList,DWORD dwDropEffect)
{
	/* The items may have no file system path (for example, when they are inside a phone), so they are copied through IFileOperation. */
	LPITEMIDLIST pidlDestination=NULL;
	HRESULT hr=GetIdlFromParsingName(m_szDestDirectory,&pidlDestination);

	if (FAILED(hr))
		return hr;

	std::list<std::wstring> ItemNames;
	hr=NShellFileOperations::TransferDataObject(m_hwndDrop,pDataObject,pidlDestination,&ItemNames,dwDropEffect);
	CoTaskMemFree(pidlDestination);

	if (SUCCEEDED(hr))
	{
		std::wstring strDestination=m_szDestDirectory;

		if (!strDestination.empty() && strDestination.back()!='\\')
			strDestination+=_T("\\");

		for each (auto strName in ItemNames)
			PastedFileList.push_back(strDestination+strName);
	}

	return hr;
}

HRESULT CDropHandler::CopyAnsiFileDescriptorData(IDataObject *pDataObject,std::list<std::wstring> &PastedFileList)
{
	STGMEDIUM stg;
	HRESULT hr;

	hr=pDataObject->GetData(&m_ftcFileDescriptorA,&stg);

	if (hr==S_OK)
	{
		FILEGROUPDESCRIPTORA *pfgd=(FILEGROUPDESCRIPTORA *)GlobalLock(stg.hGlobal);

		if (pfgd)
		{
			FILEGROUPDESCRIPTORW *pfgdw=(FILEGROUPDESCRIPTORW *)malloc(sizeof(FILEGROUPDESCRIPTORW)+((pfgd->cItems-1)*sizeof(FILEDESCRIPTORW)));
			pfgdw->cItems=pfgd->cItems;

			for (UINT i=0; i<pfgd->cItems; i++)
			{
				pfgdw->fgd[i].dwFlags=pfgd->fgd[i].dwFlags;
				pfgdw->fgd[i].clsid=pfgd->fgd[i].clsid;
				pfgdw->fgd[i].sizel=pfgd->fgd[i].sizel;
				pfgdw->fgd[i].pointl=pfgd->fgd[i].pointl;
				pfgdw->fgd[i].dwFileAttributes=pfgd->fgd[i].dwFileAttributes;
				pfgdw->fgd[i].ftCreationTime=pfgd->fgd[i].ftCreationTime;
				pfgdw->fgd[i].ftLastAccessTime=pfgd->fgd[i].ftLastAccessTime;
				pfgdw->fgd[i].ftLastWriteTime=pfgd->fgd[i].ftLastWriteTime;
				pfgdw->fgd[i].nFileSizeHigh=pfgd->fgd[i].nFileSizeHigh;
				pfgdw->fgd[i].nFileSizeLow=pfgd->fgd[i].nFileSizeLow;
				MultiByteToWideChar(CP_ACP,0,pfgd->fgd[i].cFileName,-1,pfgdw->fgd[i].cFileName,SIZEOF_ARRAY(pfgdw->fgd[i].cFileName));
			}

			CopyFileDescriptorData(pDataObject,pfgdw,PastedFileList);

			free(pfgdw);

			GlobalUnlock(stg.hGlobal);
		}

		ReleaseStgMedium(&stg);
	}

	return hr;
}

HRESULT CDropHandler::CopyUnicodeFileDescriptorData(IDataObject *pDataObject,std::list<std::wstring> &PastedFileList)
{
	STGMEDIUM stg;
	HRESULT hr;

	hr=pDataObject->GetData(&m_ftcFileDescriptorW,&stg);

	if (hr==S_OK)
	{
		FILEGROUPDESCRIPTORW *pfgd=(FILEGROUPDESCRIPTORW *)GlobalLock(stg.hGlobal);

		if (pfgd)
		{
			CopyFileDescriptorData(pDataObject,pfgd,PastedFileList);
			GlobalUnlock(stg.hGlobal);
		}

		ReleaseStgMedium(&stg);
	}

	return hr;
}

HRESULT CDropHandler::CopyFileDescriptorData(IDataObject *pDataObject,FILEGROUPDESCRIPTORW *pfgd,std::list<std::wstring> &PastedFileList)
{
			FILETIME *pftCreationTime=NULL;
			FILETIME *pftLastAccessTime=NULL;
			FILETIME *pftLastWriteTime=NULL;
			DWORD dwFileAttributes=FILE_ATTRIBUTE_NORMAL;
			DWORD nBytesToWrite=0;

	HRESULT hr=E_FAIL;

	for (unsigned int i=0; i<pfgd->cItems; i++)
	{
		if (pfgd->fgd[i].dwFlags & FD_ATTRIBUTES)
		{
			dwFileAttributes=pfgd->fgd[i].dwFileAttributes;
		}

		if (pfgd->fgd[i].dwFlags & FD_FILESIZE)
		{
			nBytesToWrite=pfgd->fgd[i].nFileSizeLow;
		}

		if (pfgd->fgd[i].dwFlags & FD_LINKUI)
		{
			/* TODO: Complete. */
		}

		if (pfgd->fgd[i].dwFlags & FD_CREATETIME)
		{
			pftCreationTime=&pfgd->fgd[i].ftCreationTime;
		}

		if (pfgd->fgd[i].dwFlags & FD_ACCESSTIME)
		{
			pftLastAccessTime=&pfgd->fgd[i].ftLastAccessTime;
		}

		if (pfgd->fgd[i].dwFlags & FD_WRITESTIME)
		{
			pftLastWriteTime=&pfgd->fgd[i].ftLastWriteTime;
		}

		/*if (pfgd->fgd[i].dwFlags & FD_UNICODE)
		{
		}*/

		FORMATETC ftcfchg;
		FORMATETC ftcfcis;
		FORMATETC ftcfcstg;
		STGMEDIUM stgFileContents={0};
		BOOL bDataCopied=FALSE;
		BOOL bDataRetrieved=FALSE;
		LPBYTE pBuffer=NULL;

		SetFORMATETC(&ftcfchg,(CLIPFORMAT)RegisterClipboardFormat(CFSTR_FILECONTENTS),
			NULL,DVASPECT_CONTENT,i,TYMED_HGLOBAL);
		SetFORMATETC(&ftcfcis,(CLIPFORMAT)RegisterClipboardFormat(CFSTR_FILECONTENTS),
			NULL,DVASPECT_CONTENT,i,TYMED_ISTREAM);
		SetFORMATETC(&ftcfcstg,(CLIPFORMAT)RegisterClipboardFormat(CFSTR_FILECONTENTS),
			NULL,DVASPECT_CONTENT,i,TYMED_ISTORAGE);

		BOOL bDataExtracted=FALSE;

		if (CheckDropFormatSupported(pDataObject,&ftcfchg))
		{
			hr=pDataObject->GetData(&ftcfchg,&stgFileContents);

			if (hr==S_OK)
			{
				bDataExtracted=TRUE;
			}
		}
		else if (CheckDropFormatSupported(pDataObject,&ftcfcis))
		{
			hr=pDataObject->GetData(&ftcfcis,&stgFileContents);

			if (hr==S_OK)
			{
				bDataExtracted=TRUE;
			}
		}
		else if (CheckDropFormatSupported(pDataObject,&ftcfcstg))
		{
			hr=pDataObject->GetData(&ftcfcstg,&stgFileContents);

			if (hr==S_OK)
			{
				bDataExtracted=TRUE;
			}
		}

		if (bDataExtracted)
		{
			/* Some applications (e.g. Thunderbird) may return data
			in a different format than the one requested. So, take
			action based on what they return, rather than what
			was requested. */
			switch (stgFileContents.tymed)
			{
			case TYMED_HGLOBAL:
				{
					pBuffer=(LPBYTE)malloc(GlobalSize(stgFileContents.hGlobal)*sizeof(BYTE));

					if (pBuffer)
					{
						if (!(pfgd->fgd[i].dwFlags & FD_FILESIZE))
							nBytesToWrite=(DWORD)GlobalSize(stgFileContents.hGlobal);

						LPBYTE pTemp=(LPBYTE)GlobalLock(stgFileContents.hGlobal);

						if (pTemp)
						{
							memcpy(pBuffer,pTemp,GlobalSize(stgFileContents.hGlobal));

							GlobalUnlock(stgFileContents.hGlobal);

							bDataRetrieved=TRUE;
						}
					}
				}
				break;

			case TYMED_ISTREAM:
				{
					STATSTG sstg;
					ULONG cbRead;

					hr=stgFileContents.pstm->Stat(&sstg,STATFLAG_NONAME);

					if (hr==S_OK)
					{
						pBuffer=(LPBYTE)malloc(sstg.cbSize.LowPart*sizeof(BYTE));

						if (pBuffer)
						{
							/* If the file size isn't explicitly given,
							use the size of the stream. */
							if (!(pfgd->fgd[i].dwFlags & FD_FILESIZE))
								nBytesToWrite=sstg.cbSize.LowPart;

							stgFileContents.pstm->Read(pBuffer,sstg.cbSize.LowPart,&cbRead);

							bDataRetrieved=TRUE;
						}
					}
				}
				break;

			case TYMED_ISTORAGE:
				{
					TCHAR szFullFileName[MAX_PATH];
					StringCchCopy(szFullFileName,SIZEOF_ARRAY(szFullFileName),m_szDestDirectory);
					PathAppend(szFullFileName,pfgd->fgd[i].cFileName);

					IStorage *pStorage=NULL;
					hr=StgCreateStorageEx(szFullFileName,STGM_READWRITE|STGM_TRANSACTED|STGM_CREATE,STGFMT_STORAGE,
						0,NULL,NULL,IID_IStorage,reinterpret_cast<void **>(&pStorage));

					if (hr==S_OK)
					{
						hr=stgFileContents.pstg->CopyTo(0,NULL,NULL,pStorage);

						if (hr==S_OK)
						{
							hr=pStorage->Commit(STGC_DEFAULT);

							if (hr==S_OK)
							{
								PastedFileList.push_back(pfgd->fgd[i].cFileName);

								bDataCopied=TRUE;
							}
						}

						pStorage->Release();
					}
				}
				break;
			}

			ReleaseStgMedium(&stgFileContents);
		}

		if (bDataRetrieved &&
			!bDataCopied)
		{
			TCHAR szFullFileName[MAX_PATH];

			StringCchCopy(szFullFileName,SIZEOF_ARRAY(szFullFileName),m_szDestDirectory);
			PathAppend(szFullFileName,pfgd->fgd[i].cFileName);

			HANDLE hFile=CreateFile(szFullFileName,GENERIC_WRITE,0,NULL,
				CREATE_ALWAYS,dwFileAttributes,NULL);

			if (hFile!=INVALID_HANDLE_VALUE)
			{
				DWORD nBytesWritten;

				SetFileTime(hFile,pftCreationTime,pftLastAccessTime,pftLastWriteTime);

				WriteFile(hFile,pBuffer,nBytesToWrite,&nBytesWritten,NULL);

				CloseHandle(hFile);

				TCHAR szFileName[MAX_PATH];
				StringCchCopy(szFileName,SIZEOF_ARRAY(szFileName),szFullFileName);
				PathStripPath(szFileName);

				PastedFileList.push_back(szFileName);
			}

			HGLOBAL hglb=NULL;
			DWORD *pdwCopyEffect=NULL;
			FORMATETC ftc;
			STGMEDIUM stg1;

			ftc.cfFormat=(CLIPFORMAT)RegisterClipboardFormat(CFSTR_PERFORMEDDROPEFFECT);
			ftc.ptd=NULL;
			ftc.dwAspect=DVASPECT_CONTENT;
			ftc.lindex=-1;
			ftc.tymed=TYMED_HGLOBAL;

			hglb=GlobalAlloc(GMEM_MOVEABLE,sizeof(DWORD));

			pdwCopyEffect=(DWORD *)GlobalLock(hglb);

			*pdwCopyEffect=DROPEFFECT_COPY;

			GlobalUnlock(hglb);

			stg1.tymed=TYMED_HGLOBAL;
			stg1.pUnkForRelease=0;
			stg1.hGlobal=hglb;

			pDataObject->SetData(&ftc,&stg1,FALSE);
		}

		if (pBuffer)
		{
			free(pBuffer);
		}
	}

	return hr;
}

HRESULT CDropHandler::CopyUnicodeTextData(IDataObject *pDataObject,std::list<std::wstring> &PastedFileList)
{
	STGMEDIUM stg;
	HRESULT hr;

	hr=pDataObject->GetData(&m_ftcUnicodeText,&stg);

	if (hr==S_OK)
	{
		WCHAR *pText=static_cast<WCHAR *>(GlobalLock(stg.hGlobal));

		if (pText)
		{
			TCHAR szFullFileName[MAX_PATH];

			hr=CopyTextToFile(m_szDestDirectory,pText,szFullFileName);

			if (hr==S_OK)
			{
				TCHAR szFileName[MAX_PATH];
				StringCchCopy(szFileName,SIZEOF_ARRAY(szFileName),szFullFileName);
				PathStripPath(szFileName);

				PastedFileList.push_back(szFileName);
			}

			GlobalUnlock(stg.hGlobal);
		}

		ReleaseStgMedium(&stg);
	}

	return hr;
}

HRESULT CDropHandler::CopyAnsiTextData(IDataObject *pDataObject,std::list<std::wstring> &PastedFileList)
{
	STGMEDIUM stg;
	HRESULT hr;

	hr=pDataObject->GetData(&m_ftcText,&stg);

	if (hr==S_OK)
	{
		char *pText=static_cast<char *>(GlobalLock(stg.hGlobal));

		if (pText)
		{
			WCHAR *pszUnicodeText=new WCHAR[strlen(pText)+1];

			MultiByteToWideChar(CP_ACP,0,pText,-1,pszUnicodeText,(int)(strlen(pText)+1));

			TCHAR szFullFileName[MAX_PATH];

			hr=CopyTextToFile(m_szDestDirectory,pszUnicodeText,szFullFileName);

			if (hr==S_OK)
			{
				TCHAR szFileName[MAX_PATH];
				StringCchCopy(szFileName,SIZEOF_ARRAY(szFileName),szFullFileName);
				PathStripPath(szFileName);

				PastedFileList.push_back(szFileName);
			}

			delete[] pszUnicodeText;

			GlobalUnlock(stg.hGlobal);
		}

		ReleaseStgMedium(&stg);
	}

	return hr;
}

HRESULT CDropHandler::CopyDIBV5Data(IDataObject *pDataObject,std::list<std::wstring> &PastedFileList)
{
	STGMEDIUM stg;
	HRESULT hr;

	hr=pDataObject->GetData(&m_ftcDIBV5,&stg);

	if (hr==S_OK)
	{
		BITMAPINFO *pbmp=static_cast<BITMAPINFO *>(GlobalLock(stg.hGlobal));

		if (pbmp)
		{
			SYSTEMTIME st;
			FILETIME ft;
			FILETIME lft;
			TCHAR szTime[512];

			GetLocalTime(&st);
			SystemTimeToFileTime(&st,&ft);
			LocalFileTimeToFileTime(&ft,&lft);
			CreateFileTimeString(&lft,szTime,SIZEOF_ARRAY(szTime));

			for (int i=0; i<lstrlen(szTime); i++)
			{
				if (szTime[i]=='/')
				{
					szTime[i]='-';
				}
				else if (szTime[i]==':')
				{
					szTime[i]='.';
				}
			}

			TCHAR szFullFileName[MAX_PATH];
			TCHAR szFileName[MAX_PATH];

			/* TODO: Move text into string table. */
			StringCchPrintf(szFileName,SIZEOF_ARRAY(szFileName),
				_T("Clipboard Image (%s).bmp"),szTime);

			PathCombine(szFullFileName,m_szDestDirectory,
				szFileName);

			HANDLE hFile=CreateFile(szFullFileName,
				GENERIC_WRITE,0,NULL,CREATE_NEW,
				FILE_ATTRIBUTE_NORMAL,NULL);

			if (hFile!=INVALID_HANDLE_VALUE)
			{
				DWORD dwSize=static_cast<DWORD>(sizeof(BITMAPFILEHEADER)+sizeof(BITMAPINFOHEADER)+(GlobalSize(stg.hGlobal)-sizeof(BITMAPINFOHEADER)));

				LPBYTE pData=new BYTE[dwSize];

				BITMAPFILEHEADER *pbfh=(BITMAPFILEHEADER *)pData;

				/* 'BM'. */
				pbfh->bfType=0x4D42;

				pbfh->bfSize=pbmp->bmiHeader.biSize;
				pbfh->bfReserved1=0;
				pbfh->bfReserved2=0;
				pbfh->bfOffBits=sizeof(BITMAPFILEHEADER);

				BITMAPINFOHEADER *pb5h=(BITMAPINFOHEADER *)(pData+sizeof(BITMAPFILEHEADER));

				memcpy(pb5h,&pbmp->bmiHeader,sizeof(BITMAPINFOHEADER));

				RGBQUAD *prgb=(RGBQUAD *)(pData+sizeof(BITMAPFILEHEADER)+sizeof(BITMAPINFOHEADER));

				memcpy(prgb,pbmp->bmiColors,GlobalSize(stg.hGlobal)-sizeof(BITMAPINFOHEADER));

				DWORD nBytesWritten;

				WriteFile(hFile,(LPCVOID)pData,
					dwSize,
					&nBytesWritten,NULL);

				CloseHandle(hFile);

				delete[] pData;

				TCHAR szPastedFileName[MAX_PATH];
				StringCchCopy(szPastedFileName,SIZEOF_ARRAY(szPastedFileName),szFullFileName);
				PathStripPath(szPastedFileName);
				PastedFileList.push_back(szPastedFileName);
			}

			GlobalUnlock(stg.hGlobal);
		}

		/* Must release the storage medium. */
		ReleaseStgMedium(&stg);
	}

	return hr;
}

void CDropHandler::HandleRightClickDrop(void)
{
	LPITEMIDLIST pidlDirectory;
	if (SUCCEEDED(GetIdlFromParsingName(m_szDestDirectory,&pidlDirectory)))
	{
		IShellFolder *pDesktop;
		if (SUCCEEDED(SHGetDesktopFolder(&pDesktop)))
		{
			IShellFolder *pShellFolder=NULL, *pShellDroppedOnFolder=NULL;
			if (IsDesktop(m_szDestDirectory))
				pShellDroppedOnFolder=pDesktop;
			else
			{
				if (SUCCEEDED(pDesktop->BindToObject(pidlDirectory,0,IID_IShellFolder,(void **)&pShellFolder)))
					pShellDroppedOnFolder=pShellFolder;
			}
			if (pShellDroppedOnFolder)
			{
				DWORD dwe=m_dwEffect;
				IDropTarget *pDrop;
				if (SUCCEEDED(pShellDroppedOnFolder->CreateViewObject(m_hwndDrop,IID_IDropTarget,(void **)&pDrop)))
				{
					pDrop->DragEnter(m_pDataObject,MK_RBUTTON,m_ptl,&dwe);
					dwe=m_dwEffect;
					pDrop->Drop(m_pDataObject,m_grfKeyState,m_ptl,&dwe);
					pDrop->DragLeave();
					pDrop->Release();
				}
			}
			if (pShellFolder)
				pShellFolder->Release();
			pDesktop->Release();
		}
		CoTaskMemFree(pidlDirectory);
	}
}

/* Drops onto a folder that has no file system path (for example, a folder inside a phone). The shell's own drop target for that
folder handles the data, so every format it accepts is copied, and the file dates are kept. */
HRESULT CDropHandler::DropOnShellFolder(HWND hwndDrop,IDataObject *pDataObject,DWORD grfKeyState,POINTL ptl,DWORD *pdwEffect,LPCITEMIDLIST pidlDestination)
{
	IShellFolder *pDesktop=NULL;
	HRESULT hr=SHGetDesktopFolder(&pDesktop);
	if (FAILED(hr))
		return hr;

	IShellFolder *pShellFolder=NULL;
	hr=pDesktop->BindToObject(pidlDestination,NULL,IID_IShellFolder,(void **)&pShellFolder);
	pDesktop->Release();
	if (FAILED(hr))
		return hr;

	IDropTarget *pDropTarget=NULL;
	hr=pShellFolder->CreateViewObject(hwndDrop,IID_IDropTarget,(void **)&pDropTarget);
	pShellFolder->Release();
	if (FAILED(hr))
		return hr;

	hr=pDropTarget->DragEnter(pDataObject,grfKeyState,ptl,pdwEffect);
	if (SUCCEEDED(hr))
		hr=pDropTarget->Drop(pDataObject,grfKeyState,ptl,pdwEffect);
	else
		pDropTarget->DragLeave();

	pDropTarget->Release();
	return hr;
}

void CDropHandler::CopyDroppedFiles(const HDROP &hd,BOOL bPreferredEffect,DWORD dwPreferredEffect)
{
	std::list<std::wstring> CopyFilenameList;
	std::list<std::wstring> MoveFilenameList;
	bool bRenameOnCollision=false;

	int nDroppedFiles=DragQueryFile(hd,0xFFFFFFFF,NULL,NULL);
	for (int i=0; i<nDroppedFiles; i++)
	{
		TCHAR szFullFileName[MAX_PATH];
		DragQueryFile(hd,i,szFullFileName,SIZEOF_ARRAY(szFullFileName));
		TCHAR szSourceDirectory[MAX_PATH];
		StringCchCopy(szSourceDirectory,SIZEOF_ARRAY(szSourceDirectory),szFullFileName);
		PathRemoveFileSpec(szSourceDirectory);
		// Force files to be renamed when they are copied and pasted in the same directory
		if (lstrcmpi(m_szDestDirectory,szSourceDirectory)==0)
			bRenameOnCollision=true;

		DWORD dwEffect;
		if (bPreferredEffect)
			dwEffect=dwPreferredEffect;
		else
		{
			BOOL bOnSameDrive;
			// If no preferred drop effect is specified, decide whether to copy/move files based on their location
			bOnSameDrive=CheckItemLocations(i);
			dwEffect=DetermineCurrentDragEffect(m_grfKeyState,m_dwEffect,TRUE,bOnSameDrive);
		}
		TCHAR szFileName[MAX_PATH];
		StringCchCopy(szFileName,SIZEOF_ARRAY(szFileName),szFullFileName);
		PathStripPath(szFileName);

		if (dwEffect & DROPEFFECT_MOVE)
			MoveFilenameList.push_back(szFullFileName);
		else if (dwEffect & DROPEFFECT_COPY)
			CopyFilenameList.push_back(szFullFileName);
		else if (dwEffect & DROPEFFECT_LINK)
			CreateShortcutToDroppedFile(szFullFileName);
	}
	CopyDroppedFilesInternal(CopyFilenameList,TRUE,bRenameOnCollision);
	CopyDroppedFilesInternal(MoveFilenameList,FALSE,bRenameOnCollision);
}

void CDropHandler::CopyDroppedFilesInternal(const std::list<std::wstring> &FullFilenameList,BOOL bCopy,BOOL bRenameOnCollision)
{
	if (!FullFilenameList.size())
		return;

	PastedFilesInfo_t *ppfi=new PastedFilesInfo_t;
	ppfi->pReferenceCount=this;
	ppfi->hwnd=m_hwndDrop;
	ppfi->FullFilenameList=FullFilenameList;
	ppfi->strDestDirectory=m_szDestDirectory;
	ppfi->bCopy=bCopy;
	ppfi->bRenameOnCollision=bRenameOnCollision;
	ppfi->pao=NULL;
	ppfi->pDropFilesCallback=m_pDropFilesCallback;
	ppfi->pt.x=m_ptl.x;
	ppfi->pt.y=m_ptl.y;

	IDataObjectAsyncCapability *pao=NULL;
	BOOL bAsyncSupported=FALSE;

	/* Does the drop source support asynchronous copy? */
	HRESULT hr=m_pDataObject->QueryInterface(IID_IDataObjectAsyncCapability,reinterpret_cast<void **>(&pao));

	if (hr==S_OK)
	{
		pao->GetAsyncMode(&bAsyncSupported);

		if (!bAsyncSupported)
		{
			pao->Release();
		}
	}

	if (bAsyncSupported)
	{
		pao->StartOperation(NULL);

		ppfi->pao=pao;

		/* The copy operation is going to occur on a background thread,
		which means that we can't release this object until the background
		thread has completed. Use reference counting to ensure this
		condition is met. */
		AddRef();

		/* The drop source needs to be notified of the status of the copy
		once it has finished. This notification however, needs to occur on
		the thread that the object was created in. */
		SetWindowSubclass(m_hwndDrop,DropWindowSubclass,SUBCLASS_ID,NULL);
		HANDLE hThread=CreateThread(NULL,0,CopyDroppedFilesInternalAsyncStub,(LPVOID)(ppfi),0,NULL);
		CloseHandle(hThread);
	}
	else
	{
		/* Copy the files within this thread. */
		CopyDroppedFilesInternalAsync(ppfi);

		delete ppfi;
	}
}

LRESULT CALLBACK DropWindowSubclass(HWND hwnd,UINT uMsg,
WPARAM wParam,LPARAM lParam,UINT_PTR uIdSubclass,DWORD_PTR dwRefData)
{
	switch (uMsg)
	{
	case WM_APP_COPYOPERATIONFINISHED:
		{
			AsyncOperationInfo_t *paoi=reinterpret_cast<AsyncOperationInfo_t *>(wParam);
			paoi->pao->EndOperation(paoi->hr,NULL,paoi->dwEffect);
			paoi->pao->Release();

			RemoveWindowSubclass(hwnd,DropWindowSubclass,SUBCLASS_ID);
			return 0;
		}
		break;

	/* TODO: The window we're subclassing may be destroyed
	while the subclass is active. This should be handled in
	some way. */
	/*case WM_NCDESTROY:
		RemoveWindowSubclass(hwnd,DropWindowSubclass,SUBCLASS_ID);
		break;*/
	}

	return DefSubclassProc(hwnd,uMsg,wParam,lParam);
}

DWORD WINAPI CopyDroppedFilesInternalAsyncStub(LPVOID lpParameter)
{
	if (!lpParameter)
		return (DWORD)(-1);

	CoInitializeEx(0,COINIT_APARTMENTTHREADED);
	PastedFilesInfo_t *ppfi=reinterpret_cast<PastedFilesInfo_t *>(lpParameter);
	BOOL bRes=CopyDroppedFilesInternalAsync(ppfi);
	CoUninitialize();

	AsyncOperationInfo_t aoi;
	aoi.pao=ppfi->pao;

	if (bRes)
	{
		aoi.hr=S_OK;
		if (ppfi->bCopy)
			aoi.dwEffect=FO_COPY;
		else
			aoi.dwEffect=FO_MOVE;
	}
	else
	{
		aoi.hr=E_FAIL;
		aoi.dwEffect=DROPEFFECT_NONE;
	}

	/* Signal back to the main thread. We can't call EndOperation()
	from here, as it needs to be called on the original thread. */
	SendMessage(ppfi->hwnd,WM_APP_COPYOPERATIONFINISHED,(WPARAM)(&aoi),NULL);
	ppfi->pReferenceCount->Release();
	delete ppfi;
	return 0;
}

BOOL CopyDroppedFilesInternalAsync(PastedFilesInfo_t *ppfi)
{
	TCHAR *pszFullFilenames=NFileOperations::BuildFilenameList(ppfi->FullFilenameList);

	UINT wFunc=0;

	if (ppfi->bCopy)
	{
		wFunc=FO_COPY;
	}
	else
	{
		wFunc=FO_MOVE;
	}

	FILEOP_FLAGS fFlags=FOF_WANTMAPPINGHANDLE;

	if (ppfi->bRenameOnCollision)
	{
		fFlags |= FOF_RENAMEONCOLLISION;
	}

	SHFILEOPSTRUCT shfo;
	shfo.hwnd=ppfi->hwnd;
	shfo.wFunc=wFunc;
	shfo.pFrom=pszFullFilenames;
	shfo.pTo=ppfi->strDestDirectory.c_str();
	shfo.fFlags=fFlags;
	BOOL bRes=(!SHFileOperation(&shfo) && !shfo.fAnyOperationsAborted);

	free(pszFullFilenames);

	if (bRes)
	{
		std::list<std::wstring> FilenameList;

		for each(auto FullFilename in ppfi->FullFilenameList)
		{
			TCHAR szFilename[MAX_PATH];
			StringCchCopy(szFilename,SIZEOF_ARRAY(szFilename),FullFilename.c_str());
			PathStripPath(szFilename);

			FilenameList.push_back(szFilename);
		}

		if (shfo.hNameMappings)
		{
			HANDLETOMAPPINGS *phtm=reinterpret_cast<HANDLETOMAPPINGS *>(shfo.hNameMappings);

			for (int i=0; i<static_cast<int>(phtm->uNumberOfMappings); i++)
			{
				for (auto itr=FilenameList.begin(); itr!=FilenameList.end(); itr++)
				{
					TCHAR szOldFileName[MAX_PATH];
					StringCchCopy(szOldFileName,SIZEOF_ARRAY(szOldFileName),
						phtm->lpSHNameMapping[i].pszOldPath);
					PathStripPath(szOldFileName);

					if (lstrcmp(szOldFileName,itr->c_str())==0)
					{
						TCHAR szNewFileName[MAX_PATH];
						StringCchCopy(szNewFileName,SIZEOF_ARRAY(szNewFileName),
							phtm->lpSHNameMapping[i].pszNewPath);
						PathStripPath(szNewFileName);

						*itr=szNewFileName;
						break;
					}
				}
			}

			SHFreeNameMappings(shfo.hNameMappings);
		}

		if (ppfi->pDropFilesCallback)
		{
			ppfi->pDropFilesCallback->OnDropFile(FilenameList,&ppfi->pt);
		}
	}

	return bRes;
}

void CDropHandler::CreateShortcutToDroppedFile(TCHAR *szFullFileName)
{
	TCHAR	szLink[MAX_PATH];
	TCHAR	szFileName[MAX_PATH];

	StringCchCopy(szFileName,SIZEOF_ARRAY(szFileName),szFullFileName);
	PathStripPath(szFileName);
	PathRenameExtension(szFileName,_T(".lnk"));
	StringCchCopy(szLink,SIZEOF_ARRAY(szLink),m_szDestDirectory);
	PathAppend(szLink,szFileName);

	NFileOperations::CreateLinkToFile(szFullFileName,szLink,EMPTY_STRING);
}

HRESULT CDropHandler::CopyTextToFile(IN TCHAR *pszDestDirectory,IN WCHAR *pszText,OUT TCHAR *pszFullFileNameOut)
{
	SYSTEMTIME st;
	FILETIME ft;
	FILETIME lft;
	HRESULT hr=E_FAIL;
	TCHAR szTime[512];

	GetLocalTime(&st);
	SystemTimeToFileTime(&st,&ft);
	LocalFileTimeToFileTime(&ft,&lft);
	CreateFileTimeString(&lft,szTime,SIZEOF_ARRAY(szTime));

	for (int i=0; i<lstrlen(szTime); i++)
	{
		if (szTime[i]=='/')
			szTime[i]='-';
		else if (szTime[i]==':')
			szTime[i]='.';
	}

	TCHAR szFullFileName[MAX_PATH];
	TCHAR szFileName[MAX_PATH];

	StringCchPrintf(szFileName,SIZEOF_ARRAY(szFileName),_T("Clipboard Text (%s).txt"),szTime);
	PathCombine(szFullFileName,pszDestDirectory,szFileName);
	HANDLE hFile=CreateFile(szFullFileName,GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
	if (hFile!=INVALID_HANDLE_VALUE)
	{
		DWORD nBytesWritten;
		// Added BOM (UTF-16 LE)
		WriteFile(hFile,(LPCVOID)L"\xFEFF",sizeof(WCHAR),&nBytesWritten,NULL);
		WriteFile(hFile,(LPCVOID)pszText,lstrlen(pszText)*sizeof(WCHAR),&nBytesWritten,NULL);
		CloseHandle(hFile);
		StringCchCopy(pszFullFileNameOut,MAX_PATH,szFullFileName);
		hr=S_OK;
	}

	return hr;
}

BOOL CDropHandler::CheckItemLocations(int iDroppedItem)
{
	FORMATETC	ftc;
	STGMEDIUM	stg;
	DROPFILES	*pdf=NULL;
	TCHAR		szFullFileName[MAX_PATH];
	HRESULT		hr;
	BOOL		bOnSameDrive=FALSE;
	int			nDroppedFiles;

	ftc.cfFormat=CF_HDROP;
	ftc.ptd=NULL;
	ftc.dwAspect=DVASPECT_CONTENT;
	ftc.lindex=-1;
	ftc.tymed=TYMED_HGLOBAL;

	hr=m_pDataObject->GetData(&ftc,&stg);

	if (hr==S_OK)
	{
		pdf=(DROPFILES *)GlobalLock(stg.hGlobal);

		if (pdf)
		{
			/* Request a count of the number of files that have been dropped. */
			nDroppedFiles=DragQueryFile((HDROP)pdf,0xFFFFFFFF,NULL,NULL);

			if (iDroppedItem<nDroppedFiles)
			{
				/* Determine the name of the first dropped file. */
				DragQueryFile((HDROP)pdf,iDroppedItem,szFullFileName,
					SIZEOF_ARRAY(szFullFileName));

				if (PathIsSameRoot(m_szDestDirectory,szFullFileName))
					bOnSameDrive=TRUE;
				else
					bOnSameDrive=FALSE;
			}

			GlobalUnlock(stg.hGlobal);
		}

		ReleaseStgMedium(&stg);
	}

	return bOnSameDrive;
}
