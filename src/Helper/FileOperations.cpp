#include "stdafx.h"
#include <commctrl.h>
#include <sstream>
#include "FileOperations.h"
#include "Helper.h"
#include "iDataObject.h"
#include "Macros.h"
#include "ShellHelper.h"


BOOL NFileOperations::RenameFile(const std::wstring &strOldFilename,const std::wstring &strNewFilename)
{
	TCHAR *pszOldFilename=new TCHAR[strOldFilename.size()+2];
	TCHAR *pszNewFilename=new TCHAR[strNewFilename.size()+2];

	StringCchCopy(pszOldFilename,strOldFilename.size()+2,strOldFilename.c_str());
	pszOldFilename[lstrlen(pszOldFilename)+1]='\0';
	StringCchCopy(pszNewFilename,strNewFilename.size()+2,strNewFilename.c_str());
	pszNewFilename[lstrlen(pszNewFilename)+1]='\0';

	SHFILEOPSTRUCT shfo;
	shfo.hwnd=NULL;
	shfo.wFunc=FO_RENAME;
	shfo.pFrom=pszOldFilename;
	shfo.pTo=pszNewFilename;
	shfo.fFlags=FOF_ALLOWUNDO;
	BOOL bRes=(!SHFileOperation(&shfo) && !shfo.fAnyOperationsAborted);

	delete[] pszOldFilename;
	delete[] pszNewFilename;

	return bRes;
}

/* Subst drives (for example E: mapped to Z:\dsk_e) are not known to the Recycle Bin,
so a delete through the subst path is performed permanently. Map such paths back
to the real path, which the Recycle Bin can resolve. */
static std::wstring ResolveSubstitutedPath(const std::wstring &strPath)
{
	if (strPath.size()<3 || strPath[1]!=':' || strPath[2]!='\\')
		return strPath;

	TCHAR szDrive[3]={strPath[0],':','\0'};
	TCHAR szTarget[MAX_PATH*2];
	if (QueryDosDevice(szDrive,szTarget,SIZEOF_ARRAY(szTarget))==0)
		return strPath;

	/* Subst drives report their target as \??\<path>. Physical drives report a device path. */
	std::wstring strTarget=szTarget;
	const std::wstring strSubstPrefix=_T("\\??\\");
	if (strTarget.compare(0,strSubstPrefix.size(),strSubstPrefix)!=0)
		return strPath;

	return strTarget.substr(strSubstPrefix.size())+strPath.substr(2);
}

static BOOL ConfirmDeleteFiles(HWND hwnd,BOOL bPermanent,int iNumItems)
{
	TCHAR szMainInstruction[256];
	TCHAR szContent[256];
	if (bPermanent)
	{
		StringCchPrintf(szMainInstruction,SIZEOF_ARRAY(szMainInstruction),_T("Permanently delete %d item(s)?"),iNumItems);
		StringCchCopy(szContent,SIZEOF_ARRAY(szContent),_T("These items will be deleted permanently and cannot be restored."));
	}
	else
	{
		StringCchPrintf(szMainInstruction,SIZEOF_ARRAY(szMainInstruction),_T("Move %d item(s) to the Recycle Bin?"),iNumItems);
		StringCchCopy(szContent,SIZEOF_ARRAY(szContent),_T("You can restore them from the Recycle Bin."));
	}

	TASKDIALOGCONFIG tdc;
	ZeroMemory(&tdc,sizeof(tdc));
	tdc.cbSize=sizeof(tdc);
	tdc.hwndParent=hwnd;
	tdc.dwFlags=TDF_ALLOW_DIALOG_CANCELLATION;
	tdc.dwCommonButtons=TDCBF_YES_BUTTON|TDCBF_CANCEL_BUTTON;
	tdc.pszWindowTitle=bPermanent ? _T("Delete Permanently") : _T("Move to Recycle Bin");
	tdc.pszMainIcon=TD_WARNING_ICON;
	tdc.pszMainInstruction=szMainInstruction;
	tdc.pszContent=szContent;

	int nButton=IDCANCEL;
	if (FAILED(TaskDialogIndirect(&tdc,&nButton,NULL,NULL)))
		return FALSE;
	return (nButton==IDYES);
}
BOOL NFileOperations::DeleteFiles(HWND hwnd,const std::list<std::wstring> &FullFilenameList,BOOL bPermanent)
{
	if (!ConfirmDeleteFiles(hwnd,bPermanent,(int)FullFilenameList.size()))
		return FALSE;

	std::list<std::wstring> ResolvedFilenameList;
	for each(auto Filename in FullFilenameList)
		ResolvedFilenameList.push_back(ResolveSubstitutedPath(Filename));

	TCHAR *pszFullFilenames=NFileOperations::BuildFilenameList(ResolvedFilenameList);

	SHFILEOPSTRUCT shfo;
	shfo.hwnd=hwnd;
	shfo.wFunc=FO_DELETE;
	shfo.pFrom=pszFullFilenames;
	shfo.pTo=NULL;
	shfo.fFlags=(FILEOP_FLAGS)(bPermanent ? FOF_NOCONFIRMATION : (FOF_ALLOWUNDO|FOF_NOCONFIRMATION|FOF_WANTNUKEWARNING));
	shfo.fAnyOperationsAborted=NULL;
	shfo.hNameMappings=NULL;
	shfo.lpszProgressTitle=NULL;
	BOOL bRes=(!SHFileOperation(&shfo) && !shfo.fAnyOperationsAborted);
	
	free(pszFullFilenames);
	return bRes;
}

TCHAR *NFileOperations::BuildFilenameList(const std::list<std::wstring> &FilenameList)
{
	TCHAR *pszFilenames=NULL;
	int iTotalSize=0;

	for each(auto Filename in FilenameList)
	{
		pszFilenames=reinterpret_cast<TCHAR *>(realloc(pszFilenames,
			(iTotalSize+Filename.size()+1)*sizeof(TCHAR)));
		memcpy(pszFilenames+iTotalSize,Filename.c_str(),(Filename.size()+1)*sizeof(TCHAR));
		iTotalSize+=static_cast<int>(Filename.size()+1);
	}

	/* The list of strings must end with a second
	terminating NULL character, so add it now. */
	pszFilenames=reinterpret_cast<TCHAR *>(realloc(pszFilenames,(iTotalSize+1)*sizeof(TCHAR)));
	pszFilenames[iTotalSize]='\0';

	/* Note that it is up to the caller to free this. */
	return pszFilenames;
}

HRESULT CreateNewFolder(TCHAR *Directory,TCHAR *szNewFolderName,int cchMax)
{
	if (!Directory)
		return E_INVALIDARG;

	TCHAR	FolderName[MAX_PATH*10];
	if (Directory[lstrlen(Directory)-1]=='\\')
	{
		/* DON'T add a backslash to a path that already has one. Since it is assumed that ALL paths this function
		handles may be longer than MAX_PATH, don't use any of the Path* functions. */
		StringCchPrintf(FolderName,SIZEOF_ARRAY(FolderName),_T("%sNew Folder"),Directory);
	}
	else
		StringCchPrintf(FolderName,SIZEOF_ARRAY(FolderName),_T("%s\\New Folder"),Directory);

	TCHAR	szLongPath[MAX_PATH*10];
	if (PathIsUNC(FolderName))
		StringCchPrintf(szLongPath,SIZEOF_ARRAY(szLongPath),_T("\\\\?\\UNC\\%s"),&FolderName[2]);
	else
		StringCchPrintf(szLongPath,SIZEOF_ARRAY(szLongPath),_T("\\\\?\\%s"),FolderName);

	int	i=2;
	WIN32_FIND_DATA	wfd;
	HANDLE hFirstFile;
	while ((hFirstFile=FindFirstFile(szLongPath,&wfd))!=INVALID_HANDLE_VALUE)
	{
		FindClose(hFirstFile);

		if (Directory[lstrlen(Directory)-1]=='\\')
		{
			/* DON'T add a backslash to a path that already has one. Since it is assumed that ALL paths this function
			handles may be longer than MAX_PATH, don't use any of the Path* functions. */
			StringCchPrintf(FolderName,SIZEOF_ARRAY(FolderName),_T("%sNew Folder (%d)"),Directory,i);
		}
		else
			StringCchPrintf(FolderName,SIZEOF_ARRAY(FolderName),_T("%s\\New Folder (%d)"),Directory,i);

		if (PathIsUNC(FolderName))
			StringCchPrintf(szLongPath,SIZEOF_ARRAY(szLongPath),_T("\\\\?\\UNC\\%s"),&FolderName[2]);
		else
			StringCchPrintf(szLongPath,SIZEOF_ARRAY(szLongPath),_T("\\\\?\\%s"),FolderName);

		i++;
	}

	if (!CreateDirectory(szLongPath,NULL))
		return E_FAIL;
	StringCchCopy(szNewFolderName,cchMax,FolderName);
	return S_OK;
}

BOOL NFileOperations::SaveDirectoryListing(const std::wstring &strDirectory,const std::wstring &strFilename)
{
	SYSTEMTIME st;
	FILETIME ft,lft;
	GetLocalTime(&st);
	SystemTimeToFileTime(&st,&ft);
	LocalFileTimeToFileTime(&ft,&lft);

	TCHAR szTime[128];
	CreateFileTimeString(&lft,szTime,SIZEOF_ARRAY(szTime));
	std::wstring strContents=_T("Directory\r\n---------\r\n")+strDirectory+_T("\r\n\r\nDate\r\n----\r\n")+std::wstring(szTime)+_T("\r\n\r\n");
	std::wstring strSearch=strDirectory+_T("\\*");
	std::list<std::wstring> FolderList;
	std::list<std::wstring> FileList;

	ULARGE_INTEGER ulTotalSize,ulFileSize;
	ulTotalSize.QuadPart=0;
	WIN32_FIND_DATA wfd;
	HANDLE hFirstFile=FindFirstFile(strSearch.c_str(),&wfd);
	if (hFirstFile!=INVALID_HANDLE_VALUE)
	{
		bool bAllDone=false;
		while (!bAllDone)
		{
			if (lstrcmpi(wfd.cFileName,_T("."))!=0 && lstrcmpi(wfd.cFileName,_T(".."))!=0)
			{
				if (wfd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
					FolderList.push_back(wfd.cFileName);
				else
				{
					FileList.push_back(wfd.cFileName);
					ulFileSize.LowPart=wfd.nFileSizeLow;
					ulFileSize.HighPart=wfd.nFileSizeHigh;
					ulTotalSize.QuadPart+=ulFileSize.QuadPart;
				}
			}
			if (!FindNextFile(hFirstFile,&wfd))
				bAllDone=true;
		}
		FindClose(hFirstFile);
	}

	std::wstringstream ss;
	ss.imbue(std::locale(""));
	ss.precision(0);
	strContents+=_T("Statistics\r\n----------\r\n");
	ss<<std::fixed<<FolderList.size();
	strContents+=_T("Number of folders: ")+ss.str()+std::wstring(_T("\r\n"));
	ss.str(_T(""));
	ss<<std::fixed<<FileList.size();
	strContents+=_T("Number of files: ")+ss.str()+std::wstring(_T("\r\n"));
	TCHAR szTotalSize[32];
	FormatSizeString(ulTotalSize,szTotalSize,SIZEOF_ARRAY(szTotalSize));
	strContents+=_T("Total size (not including subfolders): ")+std::wstring(szTotalSize)+std::wstring(_T("\r\n"));
	strContents+=_T("\r\nFolders\r\n-------\r\n");
	for each (auto Folder in FolderList)
		strContents+=Folder+_T("\r\n");
	strContents+=_T("\r\nFiles\r\n-----\r\n");
	for each (auto File in FileList)
		strContents+=File +_T("\r\n");
	/* Remove the trailing newline. */
	strContents=strContents.substr(0,strContents.size()-2);

	HANDLE hFile=CreateFile(strFilename.c_str(),FILE_WRITE_DATA,0,NULL,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,NULL);
	if (hFile!=INVALID_HANDLE_VALUE)
	{
		DWORD nBytesWritten;
		// Write out the BOM for UTF-16 LE data
		WriteFile(hFile,(LPCVOID)("\xFF\xFE"),2,&nBytesWritten,NULL);
		WriteFile(hFile,(LPCVOID)(strContents.c_str()),(DWORD)(strContents.size()*sizeof(WCHAR)),&nBytesWritten,NULL);
		if (nBytesWritten==strContents.size())
			return TRUE;
		CloseHandle(hFile);
	}
	return FALSE;
}

HRESULT CopyFilesToClipboard(std::list<std::wstring> FileNameList,BOOL bMove,IDataObject **pClipboardDataObject)
{
	FORMATETC ftc[2];
	STGMEDIUM stg[2];
	HRESULT hr;

	BuildHDropList(&ftc[0],&stg[0],FileNameList);

	ftc[1].cfFormat=(CLIPFORMAT)RegisterClipboardFormat(CFSTR_PREFERREDDROPEFFECT);
	ftc[1].ptd=NULL;
	ftc[1].dwAspect=DVASPECT_CONTENT;
	ftc[1].lindex=-1;
	ftc[1].tymed=TYMED_HGLOBAL;
	
	HGLOBAL hglb=GlobalAlloc(GMEM_MOVEABLE,sizeof(DWORD));

	DWORD *pdwCopyEffect=static_cast<DWORD *>(GlobalLock(hglb));

	if (bMove)
		*pdwCopyEffect=DROPEFFECT_MOVE;
	else
		*pdwCopyEffect=DROPEFFECT_COPY;

	GlobalUnlock(hglb);

	stg[1].pUnkForRelease=0;

	stg[1].hGlobal=hglb;
	stg[1].tymed=TYMED_HGLOBAL;

	hr=CreateDataObject(ftc,stg,pClipboardDataObject,2);

	IDataObjectAsyncCapability *pDataObjectAsyncCapability=NULL;

	(*pClipboardDataObject)->QueryInterface(IID_IDataObjectAsyncCapability,(void **)&pDataObjectAsyncCapability);

	pDataObjectAsyncCapability->SetAsyncMode(TRUE);
	pDataObjectAsyncCapability->Release();

	if (SUCCEEDED(hr))
	{
		hr=OleSetClipboard(*pClipboardDataObject);
	}

	return hr;
}

/* TODO: Use CDropHandler. */
int PasteFilesFromClipboardSpecial(TCHAR *szDestination,UINT fPasteType)
{
	IDataObject	*ClipboardObject=NULL;
	DROPFILES	*pdf=NULL;
	FORMATETC	ftc;
	STGMEDIUM	stg;
	HRESULT		hr;
	TCHAR		szFileName[MAX_PATH];
	TCHAR		szLinkFileName[MAX_PATH];
	TCHAR		szOldFileName[MAX_PATH];
	int			nFilesCopied=-1;
	int			i=0;

	hr=OleGetClipboard(&ClipboardObject);

	if (SUCCEEDED(hr))
	{
		ftc.cfFormat=CF_HDROP;
		ftc.ptd=NULL;
		ftc.dwAspect=DVASPECT_CONTENT;
		ftc.lindex=-1;
		ftc.tymed=TYMED_HGLOBAL;

		hr=ClipboardObject->GetData(&ftc,&stg);

		if (SUCCEEDED(hr))
		{
			pdf=(DROPFILES *)GlobalLock(stg.hGlobal);

			if (pdf)
			{
				nFilesCopied=DragQueryFile((HDROP)pdf,
					0xFFFFFFFF,NULL,0);

				for (i=0; i<nFilesCopied; i++)
				{
					DragQueryFile((HDROP)pdf,i,szOldFileName,SIZEOF_ARRAY(szOldFileName));

					StringCchCopy(szLinkFileName,SIZEOF_ARRAY(szLinkFileName),szDestination);

					StringCchCopy(szFileName,SIZEOF_ARRAY(szFileName),szOldFileName);
					PathStripPath(szFileName);

					PathAppend(szLinkFileName,szFileName);

					switch (fPasteType)
					{
					case PASTE_CLIPBOARD_LINK:
						PathRenameExtension(szLinkFileName,_T(".lnk"));
						NFileOperations::CreateLinkToFile(szOldFileName,szLinkFileName,EMPTY_STRING);
						break;

					case PASTE_CLIPBOARD_HARDLINK:
						CreateHardLink(szLinkFileName,szOldFileName,NULL);
						break;
					}
				}

				GlobalUnlock(stg.hGlobal);
			}

			ReleaseStgMedium(&stg);
		}
		ClipboardObject->Release();
	}

	return nFilesCopied;
}

HRESULT NFileOperations::CreateLinkToFile(const std::wstring &strTargetFilename,
		const std::wstring &strLinkFilename,const std::wstring &strLinkDescription)
{
	IShellLink *pShellLink=NULL;
	HRESULT hr=CoCreateInstance(CLSID_ShellLink,NULL,CLSCTX_INPROC_SERVER,
		IID_IShellLink,reinterpret_cast<LPVOID *>(&pShellLink));

	if (SUCCEEDED(hr))
	{
		pShellLink->SetPath(strTargetFilename.c_str());
		pShellLink->SetDescription(strLinkDescription.c_str());

		IPersistFile *pPersistFile=NULL;
		hr=pShellLink->QueryInterface(IID_IPersistFile,reinterpret_cast<LPVOID *>(&pPersistFile));

		if (SUCCEEDED(hr))
		{
			pPersistFile->Save(strLinkFilename.c_str(),TRUE);
			pPersistFile->Release();
		}

		pShellLink->Release();
	}

	return hr;
}

HRESULT NFileOperations::ResolveLink(HWND hwnd,DWORD fFlags,TCHAR *szLinkFilename,TCHAR *szResolvedPath,int nBufferSize)
{
	SHFILEINFO shfi;
	DWORD_PTR dwRet=SHGetFileInfo(szLinkFilename,NULL,&shfi,sizeof(shfi),SHGFI_ATTRIBUTES);

	if (dwRet==0 ||
		!(shfi.dwAttributes & SFGAO_LINK))
	{
		return E_FAIL;
	}

	IShellLink *pShellLink=NULL;
	HRESULT hr=CoCreateInstance(CLSID_ShellLink,NULL,CLSCTX_INPROC_SERVER,
		IID_IShellLink,reinterpret_cast<LPVOID *>(&pShellLink));

	if (hr==S_OK)
	{
		IPersistFile *pPersistFile=NULL;
		hr=pShellLink->QueryInterface(IID_IPersistFile,reinterpret_cast<LPVOID *>(&pPersistFile));

		if (hr==S_OK)
		{
			hr=pPersistFile->Load(szLinkFilename,STGM_READ);

			if (hr==S_OK)
			{
				pShellLink->Resolve(hwnd,fFlags);

				TCHAR szResolvedPathInternal[MAX_PATH];
				pShellLink->GetPath(szResolvedPathInternal,SIZEOF_ARRAY(szResolvedPathInternal),NULL,SLGP_UNCPRIORITY);

				StringCchCopy(szResolvedPath,nBufferSize,szResolvedPathInternal);
			}

			pPersistFile->Release();
		}

		pShellLink->Release();
	}

	return hr;
}

BOOL NFileOperations::CreateBrowseDialog(HWND hOwner,const std::wstring &strTitle,std::wstring &strOutputFilename)
{
	LPITEMIDLIST pidl=NULL;
	BOOL bRes=NFileOperations::CreateBrowseDialog(hOwner,strTitle,&pidl);

	if (bRes)
	{
		TCHAR szOutputFilename[MAX_PATH];
		SHGetPathFromIDList(pidl,szOutputFilename);
		strOutputFilename=szOutputFilename;
		CoTaskMemFree(pidl);
	}

	return bRes;
}

BOOL NFileOperations::CreateBrowseDialog(HWND hOwner,const std::wstring &strTitle,LPITEMIDLIST *ppidl)
{
	CoInitializeEx(NULL,COINIT_APARTMENTTHREADED);

	TCHAR szDisplayName[MAX_PATH];

	BROWSEINFO bi;
	bi.hwndOwner=hOwner;
	bi.pidlRoot=NULL;
	bi.pszDisplayName=szDisplayName;
	bi.lpszTitle=strTitle.c_str();
	bi.ulFlags=BIF_NEWDIALOGSTYLE;
	bi.lpfn=NULL;
	*ppidl=SHBrowseForFolder(&bi);

	BOOL bSuccessful=(*ppidl!=NULL);

	CoUninitialize();

	return bSuccessful;
}

void NFileOperations::DeleteFileSecurely(const std::wstring &strFilename,int uOverwriteMethod)
{
	WIN32_FIND_DATA	wfd;
	HCRYPTPROV		hProv;
	LARGE_INTEGER	lRealFileSize;
	BYTE			Pass1Data;
	BYTE			Pass2Data;
	BYTE			Pass3Data;
	DWORD			nBytesWritten;

	HANDLE hFindFile=FindFirstFile(strFilename.c_str(),&wfd);
	if (hFindFile==INVALID_HANDLE_VALUE)
		return;
	FindClose(hFindFile);

	if (wfd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
		return; // TODO: Recurse

	GetRealFileSize(strFilename,&lRealFileSize);
	// Open the file, block any sharing mode, to stop the file been opened while it is overwritten
	HANDLE hFile=CreateFile(strFilename.c_str(),FILE_WRITE_DATA,0,NULL,OPEN_EXISTING,NULL,NULL);
	if (hFile==INVALID_HANDLE_VALUE)
		return;

	/* Extend the file out to the end of its last sector. */
	SetFilePointerEx(hFile,lRealFileSize,NULL,FILE_BEGIN);
	SetEndOfFile(hFile);

	/* Start at the beginning of the file, and
	write in the first-pass data, 0x00 over
	the length of the whole file. */
	SetFilePointer(hFile,0,NULL,FILE_BEGIN);
	Pass1Data=0x00;

	for (int i=0; i<lRealFileSize.QuadPart; i++)
		WriteFile(hFile,(LPVOID)&Pass1Data,1,&nBytesWritten,NULL);

	if (uOverwriteMethod==OVERWRITE_THREEPASS)
	{
		/* Start at the beginning of the file, and
		write in the second-pass data, 0xFF over
		the length of the whole file. */
		SetFilePointer(hFile,0,NULL,FILE_BEGIN);
		Pass2Data=0xFF;
		for (int i=0; i<lRealFileSize.QuadPart; i++)
			WriteFile(hFile,(LPVOID)&Pass2Data,1,&nBytesWritten,NULL);

		SetFilePointer(hFile,0,NULL,FILE_BEGIN);
		CryptAcquireContext(&hProv,_T("SecureDelete"),NULL,PROV_RSA_AES,CRYPT_NEWKEYSET);

		for (int i=0; i<lRealFileSize.QuadPart; i++)
		{
			CryptGenRandom(hProv,1,(LPBYTE)&Pass3Data);
			WriteFile(hFile,(LPVOID)&Pass3Data,1,&nBytesWritten,NULL);
		}
		CryptAcquireContext(&hProv,_T("SecureDelete"),NULL,PROV_RSA_AES,CRYPT_DELETEKEYSET);
	}
	FlushFileBuffers(hFile);
	CloseHandle(hFile);
	DeleteFile(strFilename.c_str());
}

TCHAR GetFirstDriveNameFromMask(const ULONG ulUnitmask, int &iBitIndex)
{
	if (!ulUnitmask)
	{
		iBitIndex=-1;
		return '\0';
	}

	iBitIndex=0;
	ULONG ulMask=ulUnitmask;
	while (!(ulMask & 0x1))
	{
		ulMask>>=1;
		iBitIndex++;
	}
	return (TCHAR)('A'+iBitIndex);
}

TCHAR GetNextDriveNameFromMask(const ULONG ulUnitmask, int &iBitIndex)
{
	if (!ulUnitmask || iBitIndex<0)
	{
		iBitIndex=-1;
		return '\0';
	}

	iBitIndex++;
	ULONG ulMask=ulUnitmask;
	for (int i=0; i<iBitIndex; i++)
		ulMask>>=1;
	if (!ulMask)
	{
		iBitIndex=-1;
		return '\0';
	}

	while (!(ulMask & 0x1))
	{
		ulMask>>=1;
		iBitIndex++;
	}
	return (TCHAR)('A'+iBitIndex);
}
