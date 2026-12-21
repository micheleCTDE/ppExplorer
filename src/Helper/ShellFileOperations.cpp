#include "stdafx.h"
#include <shobjidl.h>
#include <vector>
#include "ShellFileOperations.h"
#include "Helper.h"
#include "Macros.h"
#include "ShellHelper.h"


static HRESULT CreateFileOperation(HWND hwnd,IFileOperation **ppfo)
{
	HRESULT hr=CoCreateInstance(CLSID_FileOperation,NULL,CLSCTX_ALL,IID_PPV_ARGS(ppfo));

	if (SUCCEEDED(hr))
		(*ppfo)->SetOwnerWindow(hwnd);

	return hr;
}

static HRESULT CreateShellItem(LPCITEMIDLIST pidl,IShellItem **ppsi)
{
	return SHCreateItemFromIDList(pidl,IID_PPV_ARGS(ppsi));
}

/* Looks for a child of the folder with the given display name. Returns S_OK and
the child's relative PIDL (which the caller frees) if it exists, or S_FALSE if not. */
static HRESULT FindChildByName(LPCITEMIDLIST pidlDirectory,const std::wstring &strName,LPITEMIDLIST *ppidlChild)
{
	*ppidlChild=NULL;

	IShellFolder *pShellFolder=NULL;
	HRESULT hr=SHBindToObject(NULL,pidlDirectory,NULL,IID_PPV_ARGS(&pShellFolder));

	if (FAILED(hr))
		return hr;

	IEnumIDList *pEnumIDList=NULL;
	hr=pShellFolder->EnumObjects(NULL,SHCONTF_FOLDERS|SHCONTF_NONFOLDERS,&pEnumIDList);

	if (SUCCEEDED(hr))
	{
		hr=S_FALSE;
		LPITEMIDLIST pidlChild=NULL;

		while (pEnumIDList->Next(1,&pidlChild,NULL)==S_OK)
		{
			STRRET str;
			LPWSTR pszName=NULL;
			bool bMatch=false;

			if (SUCCEEDED(pShellFolder->GetDisplayNameOf(pidlChild,SHGDN_INFOLDER,&str)) &&
				SUCCEEDED(StrRetToStr(&str,pidlChild,&pszName)))
			{
				bMatch=(lstrcmpi(pszName,strName.c_str())==0);
				CoTaskMemFree(pszName);
			}

			if (bMatch)
			{
				*ppidlChild=pidlChild;
				hr=S_OK;
				break;
			}

			CoTaskMemFree(pidlChild);
			pidlChild=NULL;
		}

		pEnumIDList->Release();
	}

	pShellFolder->Release();

	return hr;
}

/* Returns true if the drop source asked for a move rather than a copy. */
static bool IsMoveRequested(IDataObject *pDataObject)
{
	FORMATETC ftc={(CLIPFORMAT)RegisterClipboardFormat(CFSTR_PREFERREDDROPEFFECT),NULL,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};
	STGMEDIUM stg;

	if (FAILED(pDataObject->GetData(&ftc,&stg)))
		return false;

	bool bMove=false;
	DWORD *pdwEffect=static_cast<DWORD *>(GlobalLock(stg.hGlobal));

	if (pdwEffect)
	{
		bMove=((*pdwEffect & DROPEFFECT_MOVE)!=0);
		GlobalUnlock(stg.hGlobal);
	}

	ReleaseStgMedium(&stg);

	return bMove;
}

/* Returns true if the item is directly inside the given folder. */
static bool IsItemInFolder(IShellItem *psi,IShellItem *psiFolder)
{
	IShellItem *psiParent=NULL;

	if (FAILED(psi->GetParent(&psiParent)))
		return false;

	int iOrder=1;
	HRESULT hr=psiParent->Compare(psiFolder,SICHINT_CANONICAL,&iOrder);
	psiParent->Release();

	return (hr==S_OK && iOrder==0);
}

/* Builds the name for a copy of an item that is pasted into the folder it came from, in the same form as a copy of a file on disk:
"name - Copy.ext", then "name - Copy (2).ext" and so on. Returns false if no free name could be found. */
static bool BuildCopyName(IShellItem *psi,LPCITEMIDLIST pidlDirectory,std::wstring &strCopyName)
{
	LPWSTR pszName=NULL;

	if (FAILED(psi->GetDisplayName(SIGDN_NORMALDISPLAY,&pszName)))
		return false;

	std::wstring strName=pszName;
	CoTaskMemFree(pszName);

	/* A folder has no extension. A folder that is also a stream (such as a zip file) is treated as a file. */
	SFGAOF attributes=0;
	bool bFolder=false;

	if (SUCCEEDED(psi->GetAttributes(SFGAO_FOLDER|SFGAO_STREAM,&attributes)))
		bFolder=((attributes & SFGAO_FOLDER)!=0 && (attributes & SFGAO_STREAM)==0);

	std::wstring strBase=strName;
	std::wstring strExtension;

	if (!bFolder)
	{
		size_t pos=strName.find_last_of(_T('.'));

		if (pos!=std::wstring::npos && pos>0)
		{
			strBase=strName.substr(0,pos);
			strExtension=strName.substr(pos);
		}
	}

	for (int i=1; i<1000; i++)
	{
		std::wstring strCandidate=strBase+_T(" - Copy");

		if (i>1)
		{
			TCHAR szNumber[16];
			StringCchPrintf(szNumber,SIZEOF_ARRAY(szNumber),_T(" (%d)"),i);
			strCandidate+=szNumber;
		}

		strCandidate+=strExtension;

		LPITEMIDLIST pidlExisting=NULL;
		HRESULT hr=FindChildByName(pidlDirectory,strCandidate,&pidlExisting);

		if (hr==S_FALSE)
		{
			strCopyName=strCandidate;
			return true;
		}

		if (FAILED(hr))
			return false;

		CoTaskMemFree(pidlExisting);
	}

	return false;
}
/* Returns true if the item has a file system path. Items inside a device, such as a phone, do not. */
static bool HasFileSystemPath(IShellItem *psi)
{
	LPWSTR pszPath=NULL;

	if (FAILED(psi->GetDisplayName(SIGDN_FILESYSPATH,&pszPath)))
		return false;

	CoTaskMemFree(pszPath);
	return true;
}

/* Copies one item with its own file operation. Returns E_ABORT if the user cancelled or skipped it. */
static HRESULT CopyOneItem(HWND hwnd,IShellItem *psi,IShellItem *psiDestination,LPCWSTR pszNewName)
{
	IFileOperation *pfo=NULL;
	HRESULT hr=CreateFileOperation(hwnd,&pfo);

	if (FAILED(hr))
		return hr;

	hr=pfo->CopyItem(psi,psiDestination,pszNewName,NULL);

	if (SUCCEEDED(hr))
		hr=pfo->PerformOperations();

	if (SUCCEEDED(hr))
	{
		BOOL bAborted=FALSE;
		pfo->GetAnyOperationsAborted(&bAborted);

		if (bAborted)
			hr=E_ABORT;
	}

	pfo->Release();

	return hr;
}

/* Copies an item from a device to a folder on the same or another device, through a temporary folder on disk. A device runs one
transfer at a time, and a copy inside it reads the source and writes the destination together, which the device refuses as busy.
Staging the item on disk turns that into two separate transfers. */
static HRESULT CopyItemThroughTempFolder(HWND hwnd,IShellItem *psi,IShellItem *psiDestination,LPCWSTR pszNewName)
{
	TCHAR szTemp[MAX_PATH];

	if (!GetTempPath(SIZEOF_ARRAY(szTemp),szTemp))
		return HRESULT_FROM_WIN32(GetLastError());

	GUID guid;
	TCHAR szGuid[64];

	if (FAILED(CoCreateGuid(&guid)) || !StringFromGUID2(guid,szGuid,SIZEOF_ARRAY(szGuid)))
		return E_FAIL;

	/* The path is double null terminated, as SHFileOperation needs for the clean up. */
	TCHAR szStaging[MAX_PATH+2]={0};

	if (FAILED(StringCchPrintf(szStaging,MAX_PATH,_T("%sppExplorer%s"),szTemp,szGuid)))
		return E_FAIL;

	if (!CreateDirectory(szStaging,NULL))
		return HRESULT_FROM_WIN32(GetLastError());

	IShellItem *psiStaging=NULL;
	HRESULT hr=SHCreateItemFromParsingName(szStaging,NULL,IID_PPV_ARGS(&psiStaging));

	if (SUCCEEDED(hr))
	{
		hr=CopyOneItem(hwnd,psi,psiStaging,NULL);
		psiStaging->Release();
	}

	if (SUCCEEDED(hr))
	{
		/* The item is the only entry in the staging folder, and its name there may differ from its name on the device. */
		TCHAR szPattern[MAX_PATH];
		StringCchPrintf(szPattern,SIZEOF_ARRAY(szPattern),_T("%s\\*"),szStaging);

		WIN32_FIND_DATA wfd;
		HANDLE hFind=FindFirstFile(szPattern,&wfd);
		std::wstring strStaged;

		if (hFind!=INVALID_HANDLE_VALUE)
		{
			do
			{
				if (lstrcmp(wfd.cFileName,_T("."))!=0 && lstrcmp(wfd.cFileName,_T(".."))!=0)
				{
					strStaged=wfd.cFileName;
					break;
				}
			}
			while (FindNextFile(hFind,&wfd));

			FindClose(hFind);
		}

		hr=E_FAIL;

		if (!strStaged.empty())
		{
			TCHAR szStagedPath[MAX_PATH];
			StringCchPrintf(szStagedPath,SIZEOF_ARRAY(szStagedPath),_T("%s\\%s"),szStaging,strStaged.c_str());

			IShellItem *psiStaged=NULL;
			hr=SHCreateItemFromParsingName(szStagedPath,NULL,IID_PPV_ARGS(&psiStaged));

			if (SUCCEEDED(hr))
			{
				hr=CopyOneItem(hwnd,psiStaged,psiDestination,pszNewName);
				psiStaged->Release();
			}
		}
	}

	SHFILEOPSTRUCT sfo={0};
	sfo.wFunc=FO_DELETE;
	sfo.pFrom=szStaging;
	sfo.fFlags=FOF_NOCONFIRMATION|FOF_NOERRORUI|FOF_SILENT;
	SHFileOperation(&sfo);

	return hr;
}
/* Gets shell items from the data. Shell item data is used when it is present, since it covers
items inside devices. Otherwise the file paths in CF_HDROP are used. The caller releases the items. */
static HRESULT GetShellItemsFromDataObject(IDataObject *pDataObject,std::list<IShellItem *> &psiList)
{
	IShellItemArray *psia=NULL;

	if (SUCCEEDED(SHCreateShellItemArrayFromDataObject(pDataObject,IID_PPV_ARGS(&psia))))
	{
		DWORD dwCount=0;
		psia->GetCount(&dwCount);

		for (DWORD i=0; i<dwCount; i++)
		{
			IShellItem *psi=NULL;

			if (SUCCEEDED(psia->GetItemAt(i,&psi)))
				psiList.push_back(psi);
		}

		psia->Release();

		if (!psiList.empty())
			return S_OK;
	}

	FORMATETC ftcHDrop={CF_HDROP,NULL,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};
	STGMEDIUM stg;
	HRESULT hr=pDataObject->GetData(&ftcHDrop,&stg);

	if (FAILED(hr))
		return hr;

	HDROP hDrop=static_cast<HDROP>(GlobalLock(stg.hGlobal));

	if (hDrop)
	{
		UINT uCount=DragQueryFile(hDrop,0xFFFFFFFF,NULL,0);

		for (UINT i=0; i<uCount; i++)
		{
			UINT uLength=DragQueryFile(hDrop,i,NULL,0);
			std::vector<TCHAR> szPath(uLength+1);
			DragQueryFile(hDrop,i,&szPath[0],uLength+1);

			IShellItem *psi=NULL;

			if (SUCCEEDED(SHCreateItemFromParsingName(&szPath[0],NULL,IID_PPV_ARGS(&psi))))
				psiList.push_back(psi);
		}

		GlobalUnlock(stg.hGlobal);
	}

	ReleaseStgMedium(&stg);

	return S_OK;
}

struct ChildItem_t
{
	IShellItem *psi;
	bool bFolder;
};

/* Deletes everything inside a folder, working from the bottom up: the contents of each subfolder first, then the items of the
folder itself in one operation. The folder is left empty, and the caller deletes it. A device cannot reliably delete a folder that
has contents in one step, so the items are removed from the inside out. */
static HRESULT DeleteFolderContents(HWND hwnd,IShellItem *psiFolder)
{
	LPITEMIDLIST pidlFolder=NULL;
	HRESULT hr=SHGetIDListFromObject(psiFolder,&pidlFolder);

	if (FAILED(hr))
		return hr;

	IShellFolder *pShellFolder=NULL;
	hr=SHBindToObject(NULL,pidlFolder,NULL,IID_PPV_ARGS(&pShellFolder));
	CoTaskMemFree(pidlFolder);

	if (FAILED(hr))
		return hr;

	/* The items are collected before any is deleted, so that nothing is removed while the folder is being enumerated. */
	std::vector<ChildItem_t> children;
	IEnumIDList *pEnumIDList=NULL;
	hr=pShellFolder->EnumObjects(NULL,SHCONTF_FOLDERS|SHCONTF_NONFOLDERS|SHCONTF_INCLUDEHIDDEN,&pEnumIDList);

	if (SUCCEEDED(hr) && pEnumIDList)
	{
		LPITEMIDLIST pidlChild=NULL;

		while (pEnumIDList->Next(1,&pidlChild,NULL)==S_OK)
		{
			ChildItem_t child={NULL,false};

			if (SUCCEEDED(SHCreateItemWithParent(NULL,pShellFolder,pidlChild,IID_PPV_ARGS(&child.psi))))
			{
				/* A folder that is also a stream (such as a zip file) is deleted as a single item. */
				SFGAOF attributes=SFGAO_FOLDER|SFGAO_STREAM;
				pShellFolder->GetAttributesOf(1,(LPCITEMIDLIST *)&pidlChild,&attributes);
				child.bFolder=((attributes & SFGAO_FOLDER)!=0 && (attributes & SFGAO_STREAM)==0);
				children.push_back(child);
			}

			CoTaskMemFree(pidlChild);
			pidlChild=NULL;
		}

		pEnumIDList->Release();
	}

	hr=S_OK;

	for each (auto child in children)
	{
		if (child.bFolder)
		{
			hr=DeleteFolderContents(hwnd,child.psi);

			if (FAILED(hr))
				break;
		}
	}

	if (SUCCEEDED(hr) && !children.empty())
	{
		IFileOperation *pfo=NULL;
		hr=CreateFileOperation(hwnd,&pfo);

		if (SUCCEEDED(hr))
		{
			pfo->SetOperationFlags(FOF_NOCONFIRMATION);

			for each (auto child in children)
			{
				hr=pfo->DeleteItem(child.psi,NULL);

				if (FAILED(hr))
					break;
			}

			if (SUCCEEDED(hr))
				hr=pfo->PerformOperations();

			if (SUCCEEDED(hr))
			{
				BOOL bAborted=FALSE;
				pfo->GetAnyOperationsAborted(&bAborted);

				if (bAborted)
					hr=E_ABORT;
			}

			pfo->Release();
		}
	}

	for each (auto child in children)
		child.psi->Release();

	pShellFolder->Release();

	return hr;
}

HRESULT NShellFileOperations::DeleteItems(HWND hwnd,const std::list<LPITEMIDLIST> &pidlList)
{
	std::list<IShellItem *> psiList;
	HRESULT hr=S_OK;

	for each (auto pidl in pidlList)
	{
		IShellItem *psi=NULL;
		hr=CreateShellItem(pidl,&psi);

		if (FAILED(hr))
			break;

		psiList.push_back(psi);

		/* A folder with contents is emptied first. This is done before the delete operation below is created, so that
		only one operation talks to the device at a time. */
		SFGAOF attributes=SFGAO_FOLDER|SFGAO_STREAM;

		if (SUCCEEDED(psi->GetAttributes(SFGAO_FOLDER|SFGAO_STREAM,&attributes)) &&
			(attributes & SFGAO_FOLDER) && !(attributes & SFGAO_STREAM))
		{
			hr=DeleteFolderContents(hwnd,psi);

			if (FAILED(hr))
				break;
		}
	}

	if (SUCCEEDED(hr))
	{
		IFileOperation *pfo=NULL;
		hr=CreateFileOperation(hwnd,&pfo);

		if (SUCCEEDED(hr))
		{
			pfo->SetOperationFlags(FOF_NOCONFIRMATION);

			for each (auto psi in psiList)
			{
				hr=pfo->DeleteItem(psi,NULL);

				if (FAILED(hr))
					break;
			}

			if (SUCCEEDED(hr))
				hr=pfo->PerformOperations();

			BOOL bAborted=FALSE;
			pfo->GetAnyOperationsAborted(&bAborted);
			pfo->Release();

			if (SUCCEEDED(hr) && bAborted)
				hr=E_ABORT;
		}
	}

	for each (auto psi in psiList)
		psi->Release();

	return hr;
}
HRESULT NShellFileOperations::RenameItem(LPCITEMIDLIST pidlItem,const std::wstring &strNewName)
{
	IShellItem *psi=NULL;
	HRESULT hr=CreateShellItem(pidlItem,&psi);

	if (FAILED(hr))
		return hr;

	IFileOperation *pfo=NULL;
	hr=CreateFileOperation(NULL,&pfo);

	if (SUCCEEDED(hr))
	{
		hr=pfo->RenameItem(psi,strNewName.c_str(),NULL);

		if (SUCCEEDED(hr))
			hr=pfo->PerformOperations();

		pfo->Release();
	}

	psi->Release();

	return hr;
}

HRESULT NShellFileOperations::NewFolder(LPCITEMIDLIST pidlDirectory,LPITEMIDLIST *ppidlNewFolder)
{
	*ppidlNewFolder=NULL;

	std::wstring strName=_T("New Folder");
	int i=2;
	LPITEMIDLIST pidlExisting=NULL;
	HRESULT hr;

	while ((hr=FindChildByName(pidlDirectory,strName,&pidlExisting))==S_OK)
	{
		CoTaskMemFree(pidlExisting);

		TCHAR szName[64];
		StringCchPrintf(szName,SIZEOF_ARRAY(szName),_T("New Folder (%d)"),i++);
		strName=szName;
	}

	if (FAILED(hr))
		return hr;

	IShellItem *psiDirectory=NULL;
	hr=CreateShellItem(pidlDirectory,&psiDirectory);

	if (FAILED(hr))
		return hr;

	IFileOperation *pfo=NULL;
	hr=CreateFileOperation(NULL,&pfo);

	if (SUCCEEDED(hr))
	{
		hr=pfo->NewItem(psiDirectory,FILE_ATTRIBUTE_DIRECTORY,strName.c_str(),NULL,NULL);

		if (SUCCEEDED(hr))
			hr=pfo->PerformOperations();

		pfo->Release();
	}

	psiDirectory->Release();

	if (FAILED(hr))
		return hr;

	hr=FindChildByName(pidlDirectory,strName,ppidlNewFolder);

	if (hr==S_FALSE)
		hr=E_FAIL;

	return hr;
}

/* Deletes one item inside a device permanently, after emptying it if it is a folder. */
static HRESULT DeleteOneItem(HWND hwnd,IShellItem *psi)
{
	SFGAOF attributes=SFGAO_FOLDER|SFGAO_STREAM;

	if (SUCCEEDED(psi->GetAttributes(SFGAO_FOLDER|SFGAO_STREAM,&attributes)) &&
		(attributes & SFGAO_FOLDER) && !(attributes & SFGAO_STREAM))
	{
		HRESULT hrContents=DeleteFolderContents(hwnd,psi);

		if (FAILED(hrContents))
			return hrContents;
	}

	IFileOperation *pfo=NULL;
	HRESULT hr=CreateFileOperation(hwnd,&pfo);

	if (FAILED(hr))
		return hr;

	pfo->SetOperationFlags(FOF_NOCONFIRMATION);
	hr=pfo->DeleteItem(psi,NULL);

	if (SUCCEEDED(hr))
		hr=pfo->PerformOperations();

	pfo->Release();

	return hr;
}

HRESULT NShellFileOperations::TransferDataObject(HWND hwnd,IDataObject *pDataObject,LPCITEMIDLIST pidlDestination,std::list<std::wstring> *pItemNames,DWORD dwDropEffect)
{
	IShellItem *psiDestination=NULL;
	HRESULT hr=CreateShellItem(pidlDestination,&psiDestination);

	if (FAILED(hr))
		return hr;

	std::list<IShellItem *> psiList;
	hr=GetShellItemsFromDataObject(pDataObject,psiList);

	if (SUCCEEDED(hr))
	{
		bool bMove=(dwDropEffect & DROPEFFECT_MOVE) ? true : ((dwDropEffect & DROPEFFECT_COPY) ? false : IsMoveRequested(pDataObject));
		bool bDestinationHasPath=HasFileSystemPath(psiDestination);
		bool bQueued=false;
		std::list<std::pair<IShellItem *,std::wstring> > StagedList;
		std::list<IShellItem *> DeviceMoveList;
		IFileOperation *pfo=NULL;
		hr=CreateFileOperation(hwnd,&pfo);

		if (SUCCEEDED(hr))
		{
			for each (auto psi in psiList)
			{
				/* Copying an item into the folder it is already in would collide with the item itself, so the copy is
				given its own name, as it is for a copy on disk. */
				std::wstring strCopyName;
				bool bRename=(!bMove && IsItemInFolder(psi,psiDestination) && BuildCopyName(psi,pidlDestination,strCopyName));

				if (!bDestinationHasPath && !HasFileSystemPath(psi))
				{
					/* Device to device: copied one at a time through the PC, once the other items are done. A move is a copy followed
					by a delete, since the device refuses to read and write together for a move as well. */
					StagedList.push_back(std::make_pair(psi,strCopyName));
				}
				else if (bMove && bDestinationHasPath && !HasFileSystemPath(psi))
				{
					/* Device to disk: the device cannot hand an item over as a move, and the shell only copies it, leaving the original
					behind. So the item is copied, and deleted from the device once the copy is complete. */
					DeviceMoveList.push_back(psi);
				}
				else
				{
					if (bMove)
						hr=pfo->MoveItem(psi,psiDestination,NULL,NULL);
					else
						hr=pfo->CopyItem(psi,psiDestination,bRename ? strCopyName.c_str() : NULL,NULL);

					if (FAILED(hr))
						break;

					bQueued=true;
				}

				if (pItemNames)
				{
					if (bRename)
						pItemNames->push_back(strCopyName);
					else
					{
						LPWSTR pszName=NULL;

						if (SUCCEEDED(psi->GetDisplayName(SIGDN_NORMALDISPLAY,&pszName)))
						{
							pItemNames->push_back(pszName);
							CoTaskMemFree(pszName);
						}
					}
				}
			}

			if (SUCCEEDED(hr) && bQueued)
				hr=pfo->PerformOperations();

			pfo->Release();
		}

		/* This runs after the file operation above is released, so that two transfers never run on a device together. */
		for each (auto Staged in StagedList)
		{
			if (FAILED(hr))
				break;

			hr=CopyItemThroughTempFolder(hwnd,Staged.first,psiDestination,Staged.second.empty() ? NULL : Staged.second.c_str());

			/* The original is only removed once the copy is complete, so a failed or skipped item is never lost. */
			if (bMove && hr==S_OK)
				hr=DeleteOneItem(hwnd,Staged.first);
		}

		for each (auto psiMove in DeviceMoveList)
		{
			if (FAILED(hr))
				break;

			hr=CopyOneItem(hwnd,psiMove,psiDestination,NULL);

			/* The original is only removed once the copy is complete, so a failed or skipped item is never lost. */
			if (hr==S_OK)
				hr=DeleteOneItem(hwnd,psiMove);
		}

		/* The user cancelled or skipped an item, which is not an error. */
		if (hr==E_ABORT)
			hr=S_OK;
	}
	for each (auto psi in psiList)
		psi->Release();

	psiDestination->Release();

	return hr;
}

/* Tells the data object that the items are to be moved, rather than copied, when they are pasted. */
static HRESULT SetMoveAsPreferredDropEffect(IDataObject *pDataObject)
{
	HGLOBAL hGlobal=GlobalAlloc(GMEM_MOVEABLE,sizeof(DWORD));

	if (!hGlobal)
		return E_OUTOFMEMORY;

	DWORD *pdwEffect=static_cast<DWORD *>(GlobalLock(hGlobal));

	if (!pdwEffect)
	{
		GlobalFree(hGlobal);
		return E_FAIL;
	}

	*pdwEffect=DROPEFFECT_MOVE;
	GlobalUnlock(hGlobal);

	FORMATETC ftc={(CLIPFORMAT)RegisterClipboardFormat(CFSTR_PREFERREDDROPEFFECT),NULL,DVASPECT_CONTENT,-1,TYMED_HGLOBAL};
	STGMEDIUM stg={0};
	stg.tymed=TYMED_HGLOBAL;
	stg.hGlobal=hGlobal;

	/* The data object takes ownership of the memory if this succeeds. */
	HRESULT hr=pDataObject->SetData(&ftc,&stg,TRUE);

	if (FAILED(hr))
		GlobalFree(hGlobal);

	return hr;
}

HRESULT NShellFileOperations::CreateDataObjectForItems(LPCITEMIDLIST pidlDirectory,const std::list<LPITEMIDLIST> &pidlRelativeList,IDataObject **ppDataObject,bool bMove)
{
	*ppDataObject=NULL;

	IShellFolder *pShellFolder=NULL;
	HRESULT hr=SHBindToObject(NULL,pidlDirectory,NULL,IID_PPV_ARGS(&pShellFolder));

	if (FAILED(hr))
		return hr;

	std::vector<LPCITEMIDLIST> pidlArray;

	for each (auto pidl in pidlRelativeList)
		pidlArray.push_back(pidl);

	hr=pShellFolder->GetUIObjectOf(NULL,(UINT)pidlArray.size(),pidlArray.data(),IID_IDataObject,NULL,(void **)ppDataObject);
	pShellFolder->Release();

	if (SUCCEEDED(hr) && bMove)
	{
		hr=SetMoveAsPreferredDropEffect(*ppDataObject);

		if (FAILED(hr))
		{
			(*ppDataObject)->Release();
			*ppDataObject=NULL;
		}
	}

	return hr;
}

HRESULT NShellFileOperations::FindChild(LPCITEMIDLIST pidlDirectory,const std::wstring &strName,LPITEMIDLIST *ppidlChild)
{
	return FindChildByName(pidlDirectory,strName,ppidlChild);
}

BOOL NShellFileOperations::IsDeletableDeviceItem(LPCITEMIDLIST pidl)
{
	std::wstring strPath;

	if (GetFileSystemPath(pidl,strPath))
		return FALSE;

	SFGAOF attributes=SFGAO_CANDELETE;

	if (FAILED(GetItemAttributes(pidl,&attributes)))
		return FALSE;

	return ((attributes & SFGAO_CANDELETE)==SFGAO_CANDELETE);
}

BOOL NShellFileOperations::IsFolderWritable(LPCITEMIDLIST pidlDirectory)
{
	SFGAOF attributes=SFGAO_CANCOPY;

	if (FAILED(GetItemAttributes(pidlDirectory,&attributes)))
		return FALSE;

	return ((attributes & SFGAO_CANCOPY)==SFGAO_CANCOPY);
}