#include "stdafx.h"
#include "DiskListing.h"
#include "ShellHelper.h"
#include "../Storage/ShellProvider.h"

using namespace NStorage;

namespace
{
	class CCancel : public ICancel
	{
	public:

		explicit CCancel(const volatile LONG *plCancelled) :
			m_plCancelled(plCancelled)
		{
		}

		bool IsCancelled() override
		{
			return m_plCancelled && *m_plCancelled;
		}

	private:

		const volatile LONG *m_plCancelled;
	};

	class CItemSink : public IItemSink
	{
	public:

		CItemSink(IShellFolder *pShellFolder,bool bShowProtected,bool bFoldersOnly,const DiskItemFn &fn) :
			m_pShellFolder(pShellFolder),m_bShowProtected(bShowProtected),m_bFoldersOnly(bFoldersOnly),m_fn(fn)
		{
		}

		bool	m_bListed=false;

		void OnItem(const ItemInfo_t &Item) override
		{
			if (!Item.pFindData)
				return;

			m_bListed=true;

			/* The shell leaves out protected operating system files unless it is set to show them. */
			const DWORD dwProtected=FILE_ATTRIBUTE_HIDDEN|FILE_ATTRIBUTE_SYSTEM;

			if (!m_bShowProtected && (Item.pFindData->dwFileAttributes & dwProtected)==dwProtected)
				return;

			/* Skipped before the shell is asked about them, which is the slow part. */
			if (m_bFoldersOnly && !(Item.pFindData->dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
				return;

			WCHAR szName[MAX_PATH];
			StringCchCopyW(szName,ARRAYSIZE(szName),Item.pFindData->cFileName);

			LPITEMIDLIST pidlRelative=NULL;

			/* The shell reads the file for this, so that the PIDL is the same as one from its own listing. Without that,
			translated names and some icons are lost. */
			if (SUCCEEDED(m_pShellFolder->ParseDisplayName(NULL,NULL,szName,NULL,&pidlRelative,NULL)))
			{
				m_fn(pidlRelative,*Item.pFindData);
				CoTaskMemFree(pidlRelative);
			}
		}

	private:

		IShellFolder		*m_pShellFolder;
		bool				m_bShowProtected;
		bool				m_bFoldersOnly;
		const DiskItemFn	&m_fn;
	};

	/* A folder whose desktop.ini names a class has a view of its own (the fonts folder, for example), which shows something
	other than its files. The shell only reads desktop.ini in a read only or system folder. */
	bool HasOwnView(const std::wstring &strFolder,DWORD dwAttributes)
	{
		if (!(dwAttributes & (FILE_ATTRIBUTE_READONLY|FILE_ATTRIBUTE_SYSTEM)))
			return false;

		std::wstring strIni=strFolder;

		if (strIni.back()!=L'\\')
			strIni+=L'\\';

		strIni+=L"desktop.ini";

		const WCHAR *szKeys[]={L"CLSID",L"UICLSID"};

		for (const WCHAR *szKey : szKeys)
		{
			WCHAR szValue[64];

			if (GetPrivateProfileStringW(L".ShellClassInfo",szKey,L"",szValue,ARRAYSIZE(szValue),strIni.c_str()))
				return true;
		}

		return false;
	}

	/* True if the folder is a folder on disk, and the shell shows its files. A zip file, for example, is a folder to the
	shell but not on disk. */
	bool IsPlainFolder(const std::wstring &strPath)
	{
		/* A drive is kept without its '\', which the file functions need. */
		std::wstring strFolder=(strPath.size()==2) ? strPath+L"\\" : strPath;
		DWORD dwAttributes=GetFileAttributesW(strFolder.c_str());

		if (dwAttributes==INVALID_FILE_ATTRIBUTES || !(dwAttributes & FILE_ATTRIBUTE_DIRECTORY))
			return false;

		return PathIsRootW(strFolder.c_str()) || !HasOwnView(strFolder,dwAttributes);
	}

	bool ShowProtectedFiles()
	{
		SHELLSTATE State={};
		SHGetSetSettings(&State,SSF_SHOWSUPERHIDDEN,FALSE);
		return State.fShowSuperHidden!=0;
	}
}

Location_t GetDiskLocation(LPCITEMIDLIST pidlFolder)
{
	Location_t Location;
	std::wstring strPath;

	/* The desktop has a path, but also shows items that are not in that folder. */
	if (IsDesktop(pidlFolder) || !GetFileSystemPath(pidlFolder,strPath) || strPath.empty())
		return Location;

	while (!strPath.empty() && strPath.back()==L'\\')
		strPath.pop_back();

	Location.strProvider=L"shell";
	Location.strPath=strPath;

	return Location;
}

LPITEMIDLIST GetLocationIdl(const Location_t &Location)
{
	if (Location.strProvider!=L"shell" || Location.strPath.empty())
		return NULL;

	/* A drive is kept without its '\', which the shell needs. */
	std::wstring strPath=(Location.strPath.size()==2) ? Location.strPath+L"\\" : Location.strPath;
	LPITEMIDLIST pidl=NULL;

	if (FAILED(SHParseDisplayName(strPath.c_str(),NULL,&pidl,0,NULL)))
		return NULL;

	return pidl;
}

bool ListDiskFolder(const Location_t &Location,IShellFolder *pShellFolder,const volatile LONG *plCancelled,
	const DiskItemFn &fn,bool bFoldersOnly)
{
	if (Location.IsEmpty() || !IsPlainFolder(Location.strPath))
		return false;

	IStorageProvider *pProvider=NULL;

	if (FAILED(CreateShellProvider(NULL,&pProvider)))
		return false;

	CItemSink Sink(pShellFolder,ShowProtectedFiles(),bFoldersOnly,fn);
	CCancel Cancel(plCancelled);
	HRESULT hr=pProvider->Enumerate(Location.strPath.c_str(),&Sink,&Cancel);
	pProvider->Release();

	/* A listing that stopped part way is kept, rather than being listed again from the start. */
	return SUCCEEDED(hr) || Sink.m_bListed;
}
