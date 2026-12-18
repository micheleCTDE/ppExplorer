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

HRESULT NShellFileOperations::DeleteItems(HWND hwnd,const std::list<LPITEMIDLIST> &pidlList)
{
	IFileOperation *pfo=NULL;
	HRESULT hr=CreateFileOperation(hwnd,&pfo);

	if (FAILED(hr))
		return hr;

	pfo->SetOperationFlags(FOF_NOCONFIRMATION);

	for each (auto pidl in pidlList)
	{
		IShellItem *psi=NULL;
		hr=CreateShellItem(pidl,&psi);

		if (FAILED(hr))
			break;

		hr=pfo->DeleteItem(psi,NULL);
		psi->Release();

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

HRESULT NShellFileOperations::TransferDataObject(HWND hwnd,IDataObject *pDataObject,LPCITEMIDLIST pidlDestination,std::list<std::wstring> *pItemNames)
{
	IShellItem *psiDestination=NULL;
	HRESULT hr=CreateShellItem(pidlDestination,&psiDestination);

	if (FAILED(hr))
		return hr;

	std::list<IShellItem *> psiList;
	hr=GetShellItemsFromDataObject(pDataObject,psiList);

	if (SUCCEEDED(hr))
	{
		bool bMove=IsMoveRequested(pDataObject);
		IFileOperation *pfo=NULL;
		hr=CreateFileOperation(hwnd,&pfo);

		if (SUCCEEDED(hr))
		{
			for each (auto psi in psiList)
			{
				if (bMove)
					hr=pfo->MoveItem(psi,psiDestination,NULL,NULL);
				else
					hr=pfo->CopyItem(psi,psiDestination,NULL,NULL);

				if (FAILED(hr))
					break;

				if (pItemNames)
				{
					LPWSTR pszName=NULL;

					if (SUCCEEDED(psi->GetDisplayName(SIGDN_NORMALDISPLAY,&pszName)))
					{
						pItemNames->push_back(pszName);
						CoTaskMemFree(pszName);
					}
				}
			}

			if (SUCCEEDED(hr))
				hr=pfo->PerformOperations();

			pfo->Release();
		}
	}

	for each (auto psi in psiList)
		psi->Release();

	psiDestination->Release();

	return hr;
}

HRESULT NShellFileOperations::CreateDataObjectForItems(LPCITEMIDLIST pidlDirectory,const std::list<LPITEMIDLIST> &pidlRelativeList,IDataObject **ppDataObject)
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

	return hr;
}

BOOL NShellFileOperations::IsFolderWritable(LPCITEMIDLIST pidlDirectory)
{
	SFGAOF attributes=SFGAO_CANCOPY;

	if (FAILED(GetItemAttributes(pidlDirectory,&attributes)))
		return FALSE;

	return ((attributes & SFGAO_CANCOPY)==SFGAO_CANCOPY);
}