#include "stdafx.h"
#include "Helper.h"
#include "Macros.h"
#include "RegistrySettings.h"
#include "ShellHelper.h"
#include <memory>


HRESULT GetIdlFromParsingName(const TCHAR *szParsingName,LPITEMIDLIST *pidl)
{
	if (!szParsingName)
		return E_FAIL;
	/* The name is not copied into a fixed size buffer. A long path cut off there could parse to a different folder. */
	return SHParseDisplayName(szParsingName,NULL,pidl,NULL,NULL);
}

/* Finds a folder from the path shown in the address bar (for example, "This PC\Phone\Internal storage\DCIM"). The shell cannot parse
that kind of name for a folder inside a device, so the folders are searched one level at a time, starting at the desktop, and matched
by the name they show in their parent folder. */
HRESULT GetIdlFromAddressBarName(const TCHAR *szName,LPITEMIDLIST *pidl)
{
	if (!szName || !pidl)
		return E_INVALIDARG;
	*pidl=NULL;

	std::wstring strRemaining(szName);
	IShellFolder *pCurrentFolder=NULL;
	HRESULT hr=SHGetDesktopFolder(&pCurrentFolder);
	if (FAILED(hr))
		return hr;

	LPITEMIDLIST pidlCurrent=NULL;
	bool bFoundAny=false;
	hr=S_OK;

	while (SUCCEEDED(hr) && !strRemaining.empty())
	{
		size_t uSeparator=strRemaining.find(_T('\\'));
		std::wstring strPart=strRemaining.substr(0,uSeparator);
		strRemaining=(uSeparator==std::wstring::npos) ? std::wstring() : strRemaining.substr(uSeparator+1);
		if (strPart.empty())
			continue;

		hr=HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND);
		IEnumIDList *pEnum=NULL;
		if (FAILED(pCurrentFolder->EnumObjects(NULL,SHCONTF_FOLDERS|SHCONTF_INCLUDEHIDDEN,&pEnum)) || !pEnum)
			break;

		LPITEMIDLIST pidlChild=NULL;
		while (pEnum->Next(1,&pidlChild,NULL)==S_OK)
		{
			STRRET str;
			LPWSTR pszName=NULL;
			bool bMatch=false;
			if (SUCCEEDED(pCurrentFolder->GetDisplayNameOf(pidlChild,SHGDN_INFOLDER,&str)) && SUCCEEDED(StrRetToStr(&str,pidlChild,&pszName)))
			{
				bMatch=(lstrcmpi(pszName,strPart.c_str())==0);
				CoTaskMemFree(pszName);
			}

			IShellFolder *pNextFolder=NULL;
			if (bMatch && SUCCEEDED(pCurrentFolder->BindToObject(pidlChild,NULL,IID_IShellFolder,(void **)&pNextFolder)))
			{
				LPITEMIDLIST pidlNext=pidlCurrent ? ILCombine(pidlCurrent,pidlChild) : ILClone(pidlChild);
				CoTaskMemFree(pidlCurrent);
				pidlCurrent=pidlNext;
				pCurrentFolder->Release();
				pCurrentFolder=pNextFolder;
				bFoundAny=true;
				hr=S_OK;
				CoTaskMemFree(pidlChild);
				break;
			}
			CoTaskMemFree(pidlChild);
		}
		pEnum->Release();
	}

	pCurrentFolder->Release();
	if (SUCCEEDED(hr) && bFoundAny)
	{
		*pidl=pidlCurrent;
		return S_OK;
	}
	CoTaskMemFree(pidlCurrent);
	return FAILED(hr) ? hr : E_FAIL;
}

bool GetDisplayName(const TCHAR *szParsingPath,TCHAR *szDisplayName,DWORD uFlags)
{
	if (!szParsingPath || !szDisplayName)
		return false;

	LPITEMIDLIST pidl;
	HRESULT hr=GetIdlFromParsingName(szParsingPath,&pidl);
	if (SUCCEEDED(hr))
	{
		bool bRes=GetDisplayName(pidl,szDisplayName,uFlags);
		CoTaskMemFree(pidl);
		return bRes;
	}
	return false;
}

bool GetDisplayName(LPCITEMIDLIST pidlDirectory,TCHAR *szDisplayName,DWORD uFlags)
{
	if (!pidlDirectory)
		return false;

	IShellFolder *pShellFolder;
	LPITEMIDLIST pidlRelative;
	HRESULT hr=SHBindToParent(pidlDirectory,IID_IShellFolder,(void **)&pShellFolder,(LPCITEMIDLIST *)&pidlRelative);
	if (SUCCEEDED(hr))
	{
		STRRET str;
		hr=pShellFolder->GetDisplayNameOf(pidlRelative,uFlags,&str);
		if (SUCCEEDED(hr))
			StrRetToBuf(&str,pidlDirectory,szDisplayName,MAX_PATH);
		else
			szDisplayName[0]=_T('\0');
		pShellFolder->Release();
		return SUCCEEDED(hr);
	}
	return false;
}

/* Unlike the version above, the name is not limited to MAX_PATH characters. The shell allocates the string, so it is copied out and freed here. */
bool GetDisplayName(LPCITEMIDLIST pidlDirectory,std::wstring &strDisplayName,DWORD uFlags)
{
	strDisplayName.clear();
	if (!pidlDirectory)
		return false;

	IShellFolder *pShellFolder;
	LPITEMIDLIST pidlRelative;
	HRESULT hr=SHBindToParent(pidlDirectory,IID_IShellFolder,(void **)&pShellFolder,(LPCITEMIDLIST *)&pidlRelative);
	if (FAILED(hr))
		return false;

	STRRET str;
	hr=pShellFolder->GetDisplayNameOf(pidlRelative,uFlags,&str);
	if (SUCCEEDED(hr))
	{
		LPWSTR pszName=NULL;
		hr=StrRetToStr(&str,pidlRelative,&pszName);
		if (SUCCEEDED(hr))
		{
			strDisplayName=pszName;
			CoTaskMemFree(pszName);
		}
	}
	pShellFolder->Release();
	return SUCCEEDED(hr);
}

/* Returns the file system path of an item. Unlike SHGetPathFromIDList with a MAX_PATH buffer, this also works for paths longer
than MAX_PATH. Items without a file system path (virtual folders, and items on a phone) return false. */
bool GetFileSystemPath(LPCITEMIDLIST pidl,std::wstring &strPath)
{
	strPath.clear();
	if (!pidl)
		return false;

	TCHAR szPath[MAX_PATH];
	if (SHGetPathFromIDListEx(pidl,szPath,SIZEOF_ARRAY(szPath),GPFIDL_DEFAULT))
	{
		strPath=szPath;
		return true;
	}

	/* Only paths that do not fit in a MAX_PATH buffer get this far. The buffer is not zeroed, since this can run for every item in a folder. */
	const DWORD dwBufferSize=32768;
	std::unique_ptr<TCHAR[]> pszLongPath(new TCHAR[dwBufferSize]);
	if (SHGetPathFromIDListEx(pidl,pszLongPath.get(),dwBufferSize,GPFIDL_DEFAULT))
	{
		strPath=pszLongPath.get();
		return true;
	}
	return false;
}

HRESULT GetItemAttributes(TCHAR *szItemParsingPath,SFGAOF *pItemAttributes)
{
	if (!szItemParsingPath || !pItemAttributes)
		return E_FAIL;

	LPITEMIDLIST pidl;
	HRESULT hr=GetIdlFromParsingName(szItemParsingPath,&pidl);
	if (SUCCEEDED(hr))
	{
		hr=GetItemAttributes(pidl,pItemAttributes);
		CoTaskMemFree(pidl);
	}
	return hr;
}

HRESULT GetItemAttributes(LPCITEMIDLIST pidl,SFGAOF *pItemAttributes)
{
	if (!pidl || !pItemAttributes)
		return E_FAIL;

	IShellFolder *pShellFolder;
	LPITEMIDLIST pidlRelative;
	HRESULT	hr=SHBindToParent(pidl,IID_IShellFolder,(void **)&pShellFolder,(LPCITEMIDLIST *)&pidlRelative);
	if (SUCCEEDED(hr))
	{
		hr=pShellFolder->GetAttributesOf(1,(LPCITEMIDLIST *)&pidlRelative,pItemAttributes);
		pShellFolder->Release();
	}
	return hr;
}

BOOL ExecuteFileAction(HWND hwnd,TCHAR *szVerb,TCHAR *szParameters,TCHAR *szStartDirectory,LPCITEMIDLIST pidl)
{
	SHELLEXECUTEINFO ExecInfo;

	ExecInfo.cbSize=sizeof(SHELLEXECUTEINFO);
	ExecInfo.fMask=SEE_MASK_INVOKEIDLIST;
	ExecInfo.lpVerb=szVerb;
	ExecInfo.lpIDList=(LPVOID)pidl;
	ExecInfo.hwnd=hwnd;
	ExecInfo.nShow=SW_SHOW;
	ExecInfo.lpParameters=szParameters;
	ExecInfo.lpDirectory=szStartDirectory;
	ExecInfo.lpFile=NULL;
	ExecInfo.hInstApp=NULL;

	return ShellExecuteEx(&ExecInfo);
}

void GetVirtualFolderParsingPath(UINT uFolderCSIDL,TCHAR *szParsingPath)
{
	IShellFolder *pDesktopFolder=NULL;
	HRESULT hr=SHGetDesktopFolder(&pDesktopFolder);

	if (SUCCEEDED(hr))
	{
		LPITEMIDLIST pidl=NULL;
		hr=SHGetFolderLocation(NULL,uFolderCSIDL,NULL,0,&pidl);

		if (SUCCEEDED(hr))
		{
			IShellFolder *pShellFolder=NULL;
			LPITEMIDLIST pidlRelative=NULL;
			hr=SHBindToParent(pidl,IID_IShellFolder,(void **)&pShellFolder,
				  			  (LPCITEMIDLIST *)&pidlRelative);

			if (SUCCEEDED(hr))
			{
				STRRET str;
				hr=pShellFolder->GetDisplayNameOf(pidlRelative,SHGDN_FORPARSING,&str);
				if (SUCCEEDED(hr))
				{
					StrRetToBuf(&str,pidlRelative,szParsingPath,MAX_PATH);
				}

				pShellFolder->Release();
			}

			CoTaskMemFree(pidl);
		}

		pDesktopFolder->Release();
	}
}

bool CompareVirtualFolders(const TCHAR *pDir, const UINT uFolderCSIDL)
{
	TCHAR szParsingPath[MAX_PATH];
	GetVirtualFolderParsingPath(uFolderCSIDL,szParsingPath);

	if (StrCmp(pDir,szParsingPath)==0)
		return true;
	return false;
}

bool CompareVirtualFolders(const std::wstring &strDir, const UINT uFolderCSIDL)
{
	return CompareVirtualFolders(strDir.c_str(),uFolderCSIDL);
}

HRESULT GetVirtualParentPath(LPITEMIDLIST pidlDirectory,LPITEMIDLIST *pidlParent)
{
	if (IsDesktop(pidlDirectory))
		*pidlParent=NULL;
	else
	{
		ILRemoveLastID(pidlDirectory);
		*pidlParent=ILClone(pidlDirectory);
	}
	return S_OK;
}

bool IsDesktop(LPCITEMIDLIST pidl)
{
	bool bIsDesktop=false;
	LPITEMIDLIST pidlDesktop;
	if (SUCCEEDED(SHGetFolderLocation(NULL,CSIDL_DESKTOP,NULL,0,&pidlDesktop)))
	{
		bIsDesktop=CompareIdls(pidl,pidlDesktop);
		CoTaskMemFree(pidlDesktop);
	}
	return bIsDesktop;
}

bool IsDesktop(TCHAR *szPath)
{
	TCHAR szDesktop[MAX_PATH];
	SHGetFolderPath(NULL,CSIDL_DESKTOP,NULL,SHGFP_TYPE_CURRENT,szDesktop);
	return (lstrcmp(szPath,szDesktop)==0);
}

bool IsDesktopSubChild(TCHAR *szFullFileName)
{
	TCHAR szDesktop[MAX_PATH];
	SHGetFolderPath(NULL,CSIDL_DESKTOP,NULL,SHGFP_TYPE_CURRENT,szDesktop);
	return (wcsncmp(szFullFileName,szDesktop,lstrlen(szDesktop))==0);
}

/* Reads the capacity and the free space that the shell reports for an item. */
static bool GetItemSpace(LPCITEMIDLIST pidl,ULONGLONG *pullTotal,ULONGLONG *pullFree)
{
	/* System.Capacity and System.FreeSpace. They are defined here, so that the property system library does not need to be linked. */
	static const PROPERTYKEY keys[2]={
		{{0x9B174B35,0x40FF,0x11D2,{0xA2,0x7E,0x00,0xC0,0x4F,0xC3,0x08,0x71}},3},
		{{0x9B174B35,0x40FF,0x11D2,{0xA2,0x7E,0x00,0xC0,0x4F,0xC3,0x08,0x71}},2}};

	IShellFolder2 *pShellFolder2;
	LPCITEMIDLIST pidlRelative;
	if (FAILED(SHBindToParent(pidl,IID_IShellFolder2,(void **)&pShellFolder2,&pidlRelative)))
		return false;

	ULONGLONG ullValues[2];
	bool bFound=true;
	for (int i=0; i<2 && bFound; i++)
	{
		VARIANT var;
		VariantInit(&var);
		bFound=SUCCEEDED(pShellFolder2->GetDetailsEx(pidlRelative,&keys[i],&var)) && (var.vt==VT_UI8 || var.vt==VT_I8);
		if (bFound)
			ullValues[i]=var.ullVal;
		VariantClear(&var);
	}
	pShellFolder2->Release();

	if (bFound)
	{
		*pullTotal=ullValues[0];
		*pullFree=ullValues[1];
	}
	return bFound;
}

static UINT GetIdlDepth(LPCITEMIDLIST pidl)
{
	UINT uDepth=0;
	for (; pidl->mkid.cb; pidl=ILGetNext(pidl))
		uDepth++;
	return uDepth;
}

/* Returns the total and free space for a device, or for a folder inside one. A device (for example a phone) is a folder of This PC
without a file system path, and its folders are its storages. Returns false for anything else, and if the device does not say. The
device may be slow to answer. */
bool GetDeviceSpace(LPCITEMIDLIST pidl,ULONGLONG *pullTotal,ULONGLONG *pullFree)
{
	LPITEMIDLIST pidlDrives;
	if (FAILED(SHGetFolderLocation(NULL,CSIDL_DRIVES,NULL,0,&pidlDrives)))
		return false;
	bool bInThisPC=(ILIsParent(pidlDrives,pidl,FALSE) && !ILIsEqual(pidlDrives,pidl));
	UINT uDeviceDepth=GetIdlDepth(pidlDrives)+1;
	CoTaskMemFree(pidlDrives);
	if (!bInThisPC)
		return false;

	UINT uDepth=GetIdlDepth(pidl);
	LPITEMIDLIST pidlDevice=ILClone(pidl);
	for (UINT i=uDepth; i>uDeviceDepth; i--)
		ILRemoveLastID(pidlDevice);

	std::wstring strPath;
	bool bDevice=!GetFileSystemPath(pidlDevice,strPath);
	bool bFound=false;

	if (bDevice && uDepth>uDeviceDepth)
	{
		// The space is that of the storage that the folder is in
		LPITEMIDLIST pidlStorage=ILClone(pidl);
		for (UINT i=uDepth; i>uDeviceDepth+1; i--)
			ILRemoveLastID(pidlStorage);
		bFound=GetItemSpace(pidlStorage,pullTotal,pullFree);
		CoTaskMemFree(pidlStorage);
	}
	else if (bDevice)
	{
		// A device does not report space itself, so that of its storages is added up
		IShellFolder *pShellFolder;
		if (SUCCEEDED(SHBindToObject(NULL,pidlDevice,NULL,IID_PPV_ARGS(&pShellFolder))))
		{
			IEnumIDList *pEnumIDList=NULL;
			if (SUCCEEDED(pShellFolder->EnumObjects(NULL,SHCONTF_FOLDERS,&pEnumIDList)) && pEnumIDList)
			{
				ULONGLONG ullTotal=0;
				ULONGLONG ullFree=0;
				LPITEMIDLIST pidlChild;
				while (pEnumIDList->Next(1,&pidlChild,NULL)==S_OK)
				{
					LPITEMIDLIST pidlStorage=ILCombine(pidlDevice,pidlChild);
					ULONGLONG ullStorageTotal;
					ULONGLONG ullStorageFree;
					if (GetItemSpace(pidlStorage,&ullStorageTotal,&ullStorageFree))
					{
						ullTotal+=ullStorageTotal;
						ullFree+=ullStorageFree;
						bFound=true;
					}
					CoTaskMemFree(pidlStorage);
					CoTaskMemFree(pidlChild);
				}
				pEnumIDList->Release();
				if (bFound)
				{
					*pullTotal=ullTotal;
					*pullFree=ullFree;
				}
			}
			pShellFolder->Release();
		}
	}
	CoTaskMemFree(pidlDevice);
	return bFound;
}

bool CheckIdl(LPITEMIDLIST pidl)
{
	/* Items with a file system path are checked by parsing their path, as before. The path is not held in a MAX_PATH buffer, so long paths are checked too. */
	std::wstring strPath;
	if (GetFileSystemPath(pidl,strPath))
	{
		std::wstring strParsingName;
		if (!GetDisplayName(pidl,strParsingName,SHGDN_FORPARSING))
			return false;

		LPITEMIDLIST pidlCheck;
		if (FAILED(GetIdlFromParsingName(strParsingName.c_str(),&pidlCheck)))
			return false;

		CoTaskMemFree(pidlCheck);
		return true;
	}

	/* Items with no path (for example on a phone) cannot be parsed back from their names: the shell cannot parse the name of
	an item inside a device. They are checked against their parent folder instead, with no string round trip. */
	IShellFolder *pShellFolder;
	LPITEMIDLIST pidlRelative;
	if (FAILED(SHBindToParent(pidl,IID_IShellFolder,(void **)&pShellFolder,(LPCITEMIDLIST *)&pidlRelative)))
		return false;

	SFGAOF Attributes=SFGAO_FOLDER;
	HRESULT hr=pShellFolder->GetAttributesOf(1,(LPCITEMIDLIST *)&pidlRelative,&Attributes);
	pShellFolder->Release();
	return SUCCEEDED(hr);
}

bool IsIdlDirectory(LPITEMIDLIST pidl)
{
	SFGAOF Attributes=SFGAO_FOLDER;
	GetItemAttributes(pidl,&Attributes);
	return (((Attributes & SFGAO_FOLDER)==SFGAO_FOLDER));
}

HRESULT DecodeFriendlyPath(const TCHAR *szFriendlyPath,TCHAR *szParsingPath)
{
	LPITEMIDLIST pidl=NULL;
	TCHAR szName[MAX_PATH];

	SHGetFolderLocation(NULL,CSIDL_CONTROLS,NULL,0,&pidl);
	GetDisplayName(pidl,szName,SHGDN_INFOLDER);
	CoTaskMemFree(pidl);
	if (lstrcmpi(szName,szFriendlyPath)==0)
	{
		GetVirtualFolderParsingPath(CSIDL_CONTROLS,szParsingPath);
		return S_OK;
	}

	SHGetFolderLocation(NULL,CSIDL_BITBUCKET,NULL,0,&pidl);
	GetDisplayName(pidl,szName,SHGDN_INFOLDER);
	CoTaskMemFree(pidl);

	if (lstrcmpi(szName,szFriendlyPath)==0)
	{
		GetVirtualFolderParsingPath(CSIDL_BITBUCKET,szParsingPath);
		return S_OK;
	}

	SHGetFolderLocation(NULL,CSIDL_DRIVES,NULL,0,&pidl);
	GetDisplayName(pidl,szName,SHGDN_INFOLDER);
	CoTaskMemFree(pidl);

	if (lstrcmpi(szName,szFriendlyPath)==0)
	{
		GetVirtualFolderParsingPath(CSIDL_DRIVES,szParsingPath);
		return S_OK;
	}

	SHGetFolderLocation(NULL,CSIDL_NETWORK,NULL,0,&pidl);
	GetDisplayName(pidl,szName,SHGDN_INFOLDER);
	CoTaskMemFree(pidl);

	if (lstrcmpi(szName,szFriendlyPath)==0)
	{
		GetVirtualFolderParsingPath(CSIDL_NETWORK,szParsingPath);
		return S_OK;
	}

	SHGetFolderLocation(NULL,CSIDL_CONNECTIONS,NULL,0,&pidl);
	GetDisplayName(pidl,szName,SHGDN_INFOLDER);
	CoTaskMemFree(pidl);

	if (lstrcmpi(szName,szFriendlyPath)==0)
	{
		GetVirtualFolderParsingPath(CSIDL_CONNECTIONS,szParsingPath);
		return S_OK;
	}

	SHGetFolderLocation(NULL,CSIDL_PRINTERS,NULL,0,&pidl);
	GetDisplayName(pidl,szName,SHGDN_INFOLDER);
	CoTaskMemFree(pidl);

	if (lstrcmpi(szName,szFriendlyPath)==0)
	{
		GetVirtualFolderParsingPath(CSIDL_PRINTERS,szParsingPath);
		return S_OK;
	}

	SHGetFolderLocation(NULL,CSIDL_FAVORITES,NULL,0,&pidl);
	GetDisplayName(pidl,szName,SHGDN_INFOLDER);
	CoTaskMemFree(pidl);

	if (lstrcmpi(szName,szFriendlyPath)==0)
	{
		GetVirtualFolderParsingPath(CSIDL_FAVORITES,szParsingPath);
		return S_OK;
	}

	if (CompareString(LOCALE_INVARIANT,NORM_IGNORECASE,_T("Desktop"),-1,szFriendlyPath,-1)==CSTR_EQUAL)
	{
		GetVirtualFolderParsingPath(CSIDL_DESKTOP,szParsingPath);
		return S_OK;
	}

	return E_FAIL;
}

int GetDefaultIcon(int iIconType)
{
	DWORD dwFileAttributes;
	switch (iIconType)
	{
		case DEFAULT_ICON_FOLDER:
			dwFileAttributes=FILE_ATTRIBUTE_DIRECTORY|FILE_ATTRIBUTE_NORMAL;
			break;

		case DEFAULT_ICON_FILE:
			dwFileAttributes=FILE_ATTRIBUTE_NORMAL;
			break;

		default:
			dwFileAttributes=FILE_ATTRIBUTE_NORMAL;
			break;
	}
	SHFILEINFO shfi;
	SHGetFileInfo(_T("dummy"),dwFileAttributes,&shfi,sizeof(SHFILEINFO),SHGFI_SYSICONINDEX | SHGFI_USEFILEATTRIBUTES);
	return shfi.iIcon;
}

bool MyExpandEnvironmentStrings(const TCHAR *szSrc,TCHAR *szExpandedPath,DWORD nSize)
{
	bool bRet=false;
	HANDLE hProcess=OpenProcess(PROCESS_QUERY_INFORMATION,FALSE,GetCurrentProcessId());
	if (hProcess)
	{
		HANDLE hToken;
		if (OpenProcessToken(hProcess,TOKEN_IMPERSONATE|TOKEN_QUERY,&hToken))
		{
			bRet=ExpandEnvironmentStringsForUser(hToken,szSrc,szExpandedPath,nSize)==TRUE;
			CloseHandle(hToken);
		}
		CloseHandle(hProcess);
	}
	return bRet;
}

void CopyTextToClipboard(const std::wstring &str)
{
	if (!OpenClipboard(NULL))
		return;

	EmptyClipboard();
	HGLOBAL hGlobal=GlobalAlloc(GMEM_MOVEABLE,(str.size()+1)*sizeof(TCHAR));
	if (hGlobal)
	{
		LPVOID pMem=GlobalLock(hGlobal);
		memcpy(pMem,str.c_str(),(str.size()+1)*sizeof(TCHAR));
		GlobalUnlock(hGlobal);
		SetClipboardData(CF_UNICODETEXT,hGlobal);
	}
	CloseClipboard();
	return;
}

DWORD DetermineCurrentDragEffect(DWORD grfKeyState,DWORD dwCurrentEffect,BOOL bDataAccept,BOOL bOnSameDrive)
{
	DWORD dwEffect=DROPEFFECT_NONE;
	if (!bDataAccept)
		dwEffect=DROPEFFECT_NONE;
	else
	{
		if ((((grfKeyState & MK_CONTROL) && (grfKeyState & MK_SHIFT)) || (grfKeyState & MK_ALT)) && dwCurrentEffect & DROPEFFECT_LINK)
			dwEffect=DROPEFFECT_LINK;
		else if ((grfKeyState & MK_SHIFT) && dwCurrentEffect & DROPEFFECT_MOVE)
			dwEffect=DROPEFFECT_MOVE;
		else if ((grfKeyState & MK_CONTROL)==MK_CONTROL && dwCurrentEffect & DROPEFFECT_COPY)
			dwEffect=DROPEFFECT_COPY;
		else
		{
			// No modifier. A drag with the left button is always a move, wherever the source and destination are. Copy is only used if move is not allowed.
			if (dwCurrentEffect & DROPEFFECT_MOVE)
				dwEffect=DROPEFFECT_MOVE;
			else if (dwCurrentEffect & DROPEFFECT_COPY)
				dwEffect=DROPEFFECT_COPY;
			// No suitable drop type found above. Use whichever method is available
			if (dwEffect==DROPEFFECT_NONE)
			{
				if (dwCurrentEffect & DROPEFFECT_MOVE)
					dwEffect=DROPEFFECT_MOVE;
				else if (dwCurrentEffect & DROPEFFECT_COPY)
					dwEffect=DROPEFFECT_COPY;
				else if (dwCurrentEffect & DROPEFFECT_LINK)
					dwEffect=DROPEFFECT_LINK;
				else
					dwEffect=DROPEFFECT_NONE;
			}
		}
	}
	return dwEffect;
}

HRESULT BuildHDropList(OUT FORMATETC *pftc,OUT STGMEDIUM *pstg,IN std::list<std::wstring> FilenameList)
{
	if (!pftc || !pstg ||	!FilenameList.size())
		return E_FAIL;

	SetFORMATETC(pftc,CF_HDROP,NULL,DVASPECT_CONTENT,-1,TYMED_HGLOBAL);
	UINT uSize=sizeof(DROPFILES);
	for each (auto Filename in FilenameList)
		uSize+=(UINT)((Filename.length()+1)*sizeof(TCHAR));
	// The last string is double-null terminated
	uSize+=sizeof(TCHAR);

	HGLOBAL hglbHDrop=GlobalAlloc(GMEM_MOVEABLE,uSize);
	if (!hglbHDrop)
		return E_FAIL;

	LPVOID pcidaData=(LPVOID)(GlobalLock(hglbHDrop));
	DROPFILES *pdf=(DROPFILES*)(pcidaData);
	pdf->pFiles=sizeof(DROPFILES);
	pdf->fNC=FALSE;
	pdf->pt.x=0;
	pdf->pt.y=0;
	pdf->fWide=TRUE;
	LPBYTE pData;
	UINT uOffset=0;
	TCHAR chNull='\0';
	for each(auto Filename in FilenameList)
	{
		pData=(LPBYTE)(pcidaData)+sizeof(DROPFILES)+uOffset;

		memcpy(pData,Filename.c_str(),(Filename.length()+1)*sizeof(TCHAR));
		uOffset+=static_cast<UINT>((Filename.length()+1)*sizeof(TCHAR));
	}

	/* Copy the last null byte. */
	pData=static_cast<LPBYTE>(pcidaData)+sizeof(DROPFILES)+uOffset;
	memcpy(pData,&chNull,(1*sizeof(TCHAR)));

	GlobalUnlock(hglbHDrop);

	pstg->pUnkForRelease=0;
	pstg->hGlobal=hglbHDrop;
	pstg->tymed=TYMED_HGLOBAL;

	return S_OK;
}

HRESULT BuildShellIDList(FORMATETC *pftc,STGMEDIUM *pstg,LPCITEMIDLIST pidlDirectory,std::list<LPITEMIDLIST> pidlList)
{
	if (!pftc || !pstg || !pidlDirectory || !pidlList.size())
		return E_FAIL;

	SetFORMATETC(pftc,(CLIPFORMAT)RegisterClipboardFormat(CFSTR_SHELLIDLIST),NULL,DVASPECT_CONTENT,-1,TYMED_HGLOBAL);
	UINT nItems=(UINT)(pidlList.size());
	UINT uBaseSize=sizeof(CIDA)+(sizeof(UINT)*nItems);
	UINT uSize=uBaseSize;
	uSize+=ILGetSize(pidlDirectory);
	for each(auto pidl in pidlList)
		uSize+=ILGetSize(pidl);
	HGLOBAL hglbIDList=GlobalAlloc(GMEM_MOVEABLE,uSize);
	if (!hglbIDList)
		return E_FAIL;
	LPVOID pcidaData=(LPVOID)(GlobalLock(hglbIDList));
	CIDA *pcida=(CIDA*)(pcidaData);
	pcida->cidl=nItems;
	UINT *pOffsets=pcida->aoffset;
	pOffsets[0]=uBaseSize;
	LPBYTE pData;
	pData=(LPBYTE)(((LPBYTE)pcida)+pcida->aoffset[0]);
	memcpy(pData,(LPVOID)pidlDirectory,ILGetSize(pidlDirectory));
	UINT uPreviousSize=ILGetSize(pidlDirectory);
	int i=0;
	for each (auto pidl in pidlList)
	{
		pOffsets[i+1]=pOffsets[i]+uPreviousSize;
		pData=(LPBYTE)(((LPBYTE)pcida)+pcida->aoffset[i+1]);
		memcpy(pData,(LPVOID)pidl,ILGetSize(pidl));
		uPreviousSize=ILGetSize(pidl);
		i++;
	}
	GlobalUnlock(hglbIDList);
	pstg->pUnkForRelease=0;
	pstg->hGlobal=hglbIDList;
	pstg->tymed=TYMED_HGLOBAL;
	return S_OK;
}

HRESULT BindToShellFolder(LPCITEMIDLIST pidlDirectory,IShellFolder **pShellFolder)
{
	if (!pidlDirectory || !pShellFolder)
		return E_FAIL;

	*pShellFolder=NULL;
	IShellFolder *pDesktopFolder;
	HRESULT hr=SHGetDesktopFolder(&pDesktopFolder);
	if (SUCCEEDED(hr))
	{
		if (IsDesktop(pidlDirectory))
			hr=SHGetDesktopFolder(pShellFolder);
		else
			hr=pDesktopFolder->BindToObject(pidlDirectory,NULL,IID_IShellFolder,(LPVOID *)pShellFolder);
	}
	return hr;
}

bool IsPathGUID(const TCHAR *szPath)
{
	if (!szPath)
		return false;

	if (lstrlen(szPath)>2)
	{
		if (szPath[0]==':' &&	szPath[1]==':')
			return true;
	}
	return false;
}

/*
A path passed into this function may be one of the
following:
-A real path, either complete (e.g. C:\Windows), or relative (e.g. \Windows)
-A virtual Path (e.g. ::{21EC2020-3AEA-1069-A2DD-08002B30309D}-Control Panel)
-A URL (e.g. http://www.google.com.au)
-A real path that is either canonicalized (i.e. contains "." or ".."), or contains embedded environments variables (i.e. %systemroot%\system32)
*/
void DecodePath(const TCHAR *szInitialPath,const TCHAR *szCurrentDirectory,std::wstring &strParsingPath)
{
	strParsingPath.clear();

	// If the path starts with "::", then this is a GUID for a particular folder. Copy it straight to the output
	if (lstrlen(szInitialPath)>=2 && szInitialPath[0]==':' && szInitialPath[1]==':')
	{
		strParsingPath=szInitialPath;
		return;
	}

	TCHAR szVirtualParsingPath[MAX_PATH];
	if (SUCCEEDED(DecodeFriendlyPath(szInitialPath,szVirtualParsingPath)))
	{
		strParsingPath=szVirtualParsingPath;
		return;
	}

	/* From here on the path is not copied into MAX_PATH buffers, since a long path would be cut off and could then
	name a different folder. */

	// Attempt to expand the path (in the event that it contains embedded environment variables)
	const DWORD dwBufferSize=32768;
	std::wstring strExpandedPath;
	strExpandedPath.resize(dwBufferSize);
	if (MyExpandEnvironmentStrings(szInitialPath,&strExpandedPath[0],dwBufferSize))
		strExpandedPath.resize((size_t)lstrlen(strExpandedPath.c_str()));
	else
		strExpandedPath=szInitialPath;

	// Canonicalizing the path will remove any "." and ".." components. PathCanonicalize writes into a MAX_PATH buffer, so
	// only paths that fit in one are canonicalized. Longer paths are used as they are.
	std::wstring strCanonicalPath;
	if (strExpandedPath.size()<(size_t)MAX_PATH)
	{
		TCHAR szCanonicalPath[MAX_PATH];
		if (PathCanonicalize(szCanonicalPath,strExpandedPath.c_str()))
			strCanonicalPath=szCanonicalPath;
		else
			strCanonicalPath=strExpandedPath;
	}
	else
		strCanonicalPath=strExpandedPath;

	if (PathIsURL(strCanonicalPath.c_str()))
		strParsingPath=strCanonicalPath;
	else if (PathIsRelative(strCanonicalPath.c_str()))
	{
		// Join the path onto the current directory, in the same way PathAppend would
		strParsingPath=szCurrentDirectory;
		if (!strParsingPath.empty() && strParsingPath.back()!=_T('\\'))
			strParsingPath+=_T('\\');
		size_t iStart=strCanonicalPath.find_first_not_of(_T('\\'));
		if (iStart!=std::wstring::npos)
			strParsingPath+=strCanonicalPath.substr(iStart);
	}
	else
		strParsingPath=strCanonicalPath;
}

bool CompareIdls(LPCITEMIDLIST pidl1,LPCITEMIDLIST pidl2)
{
	if (!pidl1 || !pidl2)
		return false;
	bool ret=false;
	IShellFolder *pDesktopFolder;
	if (SUCCEEDED(SHGetDesktopFolder(&pDesktopFolder)))
	{
		if (short(HRESULT_CODE(pDesktopFolder->CompareIDs(0,pidl1,pidl2))==0))
			ret=true;
		pDesktopFolder->Release();
	}
	return ret;
}

void SetFORMATETC(FORMATETC *pftc,CLIPFORMAT cfFormat,DVTARGETDEVICE *ptd,DWORD dwAspect,LONG lindex,DWORD tymed)
{
	if (!pftc)
		return;
	pftc->cfFormat=cfFormat;
	pftc->tymed=tymed;
	pftc->lindex=lindex;
	pftc->dwAspect=dwAspect;
	pftc->ptd	=ptd;
}



/* Returns a list of DLL's/IUnknown interfaces. Note that is up to the caller to free both
the DLL's and objects returned (http://www.ureader.com/msg/16601280.aspx) */
void LoadContextMenuHandlers(IN const TCHAR *szRegKey,OUT std::list<ContextMenuHandler_t> *pContextMenuHandlers)
{
	HKEY hKey=NULL;
	if (RegOpenKeyEx(HKEY_CLASSES_ROOT,szRegKey,0,KEY_READ,&hKey)==ERROR_SUCCESS)
	{
		TCHAR szKeyName[512];
		int iIndex=0;
		DWORD dwLen=SIZEOF_ARRAY(szKeyName);

		while (RegEnumKeyEx(hKey,iIndex,szKeyName,&dwLen,NULL,NULL,NULL,NULL)==ERROR_SUCCESS)
		{
			HKEY hSubKey;
			TCHAR szSubKey[512];
			TCHAR szCLSID[256];

			StringCchPrintf(szSubKey,SIZEOF_ARRAY(szSubKey),_T("%s\\%s"),szRegKey,szKeyName);

			if (RegOpenKeyEx(HKEY_CLASSES_ROOT,szSubKey,0,KEY_READ,&hSubKey)==ERROR_SUCCESS)
			{
				if (NRegistrySettings::ReadString(hSubKey,NULL,szCLSID,
					SIZEOF_ARRAY(szCLSID))==ERROR_SUCCESS)
				{
					ContextMenuHandler_t ContextMenuHandler;
					if (LoadIUnknownFromCLSID(szCLSID,&ContextMenuHandler))
					{
						StringCchCopy(ContextMenuHandler.szCLSID,SIZEOF_ARRAY(ContextMenuHandler.szCLSID),szCLSID);
						pContextMenuHandlers->push_back(ContextMenuHandler);
					}
				}

				RegCloseKey(hSubKey);
			}

			dwLen=SIZEOF_ARRAY(szKeyName);
			iIndex++;
		}

		RegCloseKey(hKey);
	}
}

/* Extracts an IUnknown interface from a class object,
based on its CLSID. If the CLSID exists in
HKLM\Software\Classes\CLSID, the DLL for this object
will attempted to be loaded.
Regardless of whether or not a DLL was actually
loaded, the object will be initialized with a call
to CoCreateInstance. */
BOOL LoadIUnknownFromCLSID(IN TCHAR *szCLSID, OUT ContextMenuHandler_t *pContextMenuHandler)
{
	HKEY hCLSIDKey;
	HKEY hDllKey;
	HMODULE hDLL=NULL;
	TCHAR szCLSIDKey[512];
	LONG lRes;
	BOOL bSuccess=FALSE;

	StringCchPrintf(szCLSIDKey,SIZEOF_ARRAY(szCLSIDKey),_T("%s\\%s"),_T("Software\\Classes\\CLSID"),szCLSID);

	/* Open the CLSID key. */
	lRes=RegOpenKeyEx(HKEY_LOCAL_MACHINE,szCLSIDKey,0,KEY_READ,&hCLSIDKey);
	if (lRes==ERROR_SUCCESS)
	{
		lRes=RegOpenKeyEx(hCLSIDKey,_T("InProcServer32"),0,KEY_READ,&hDllKey);

		if (lRes==ERROR_SUCCESS)
		{
			TCHAR szDLL[MAX_PATH];

			lRes=NRegistrySettings::ReadString(hDllKey,NULL,szDLL,SIZEOF_ARRAY(szDLL));

			if (lRes==ERROR_SUCCESS)
			{
				/* Now, load the DLL it refers to. */
				hDLL=LoadLibrary(szDLL);
			}

			RegCloseKey(hDllKey);
		}

		RegCloseKey(hCLSIDKey);
	}

	CLSID clsid;

	/* Regardless of whether or not any DLL was
	loaded, attempt to create the object. */
	HRESULT hr=CLSIDFromString(szCLSID,&clsid);

	if (hr==NO_ERROR)
	{
		IUnknown *pUnknown=NULL;

		hr=CoCreateInstance(clsid,NULL,CLSCTX_INPROC_SERVER,
			IID_IUnknown,(LPVOID *)&pUnknown);

		if (hr==S_OK)
		{
			bSuccess=TRUE;

			pContextMenuHandler->hDLL=hDLL;
			pContextMenuHandler->pUnknown=pUnknown;
		}
	}

	if (!bSuccess)
	{
		if (hDLL)
		{
			FreeLibrary(hDLL);
		}
	}

	return bSuccess;
}

HRESULT GetItemInfoTip(const TCHAR *szItemPath,TCHAR *szInfoTip,int cchMax)
{
	LPITEMIDLIST pidlItem;
	HRESULT hr=GetIdlFromParsingName(szItemPath,&pidlItem);
	if (SUCCEEDED(hr))
	{
		hr=GetItemInfoTip(pidlItem,szInfoTip,cchMax);
		CoTaskMemFree(pidlItem);
	}
	return hr;
}

HRESULT GetItemInfoTip(LPITEMIDLIST pidlComplete,TCHAR *szInfoTip,int cchMax)
{
	IShellFolder	*pShellFolder=NULL;
	IQueryInfo		*pQueryInfo=NULL;
	LPITEMIDLIST	pidlRelative=NULL;
	LPCWSTR			ppwszTip=NULL;
	HRESULT			hr;

	hr=SHBindToParent(pidlComplete,IID_IShellFolder,(void **)&pShellFolder,(LPCITEMIDLIST *)&pidlRelative);

	if (SUCCEEDED(hr))
	{
		hr=pShellFolder->GetUIObjectOf(NULL,1,(LPCITEMIDLIST *)&pidlRelative,
			IID_IQueryInfo,0,(void **)&pQueryInfo);

		if (SUCCEEDED(hr))
		{
			hr=pQueryInfo->GetInfoTip(QITIPF_USENAME,(WCHAR **)&ppwszTip);
			if (SUCCEEDED(hr))
				StringCchCopy(szInfoTip,cchMax,ppwszTip);

			pQueryInfo->Release();
		}
		pShellFolder->Release();
	}

	return hr;
}

