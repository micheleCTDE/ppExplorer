#ifndef SHELLHELPER_INCLUDED
#define SHELLHELPER_INCLUDED

#include <list>

struct ContextMenuHandler_t
{
	HMODULE		hDLL;
	IUnknown	*pUnknown;
	TCHAR		szCLSID[64];
};

void			DecodePath(const TCHAR *szInitialPath,const TCHAR *szCurrentDirectory,std::wstring &strParsingPath);
HRESULT		GetIdlFromParsingName(const TCHAR *szParsingName,LPITEMIDLIST *pidl);
HRESULT		GetIdlFromAddressBarName(const TCHAR *szName,LPITEMIDLIST *pidl);
bool			GetDisplayName(const TCHAR *szParsingPath,TCHAR *szDisplayName,DWORD uFlags);
bool			GetDisplayName(LPCITEMIDLIST pidlDirectory,TCHAR *szDisplayName,DWORD uFlags);
bool			GetDisplayName(LPCITEMIDLIST pidlDirectory,std::wstring &strDisplayName,DWORD uFlags);
bool			GetFileSystemPath(LPCITEMIDLIST pidl,std::wstring &strPath);
bool			CheckIdl(LPITEMIDLIST pidl);
bool			GetDeviceSpace(LPCITEMIDLIST pidl,ULONGLONG *pullTotal,ULONGLONG *pullFree);
bool			IsIdlDirectory(LPITEMIDLIST pidl);
void			GetVirtualFolderParsingPath(UINT uFolderCSIDL,TCHAR *szParsingPath);
bool			CompareVirtualFolders(const TCHAR *pDir, const UINT uFolderCSIDL);
bool			CompareVirtualFolders(const std::wstring &strDir, const UINT uFolderCSIDL);
HRESULT		GetVirtualParentPath(LPITEMIDLIST pidlDirectory,LPITEMIDLIST *pidlParent);
bool			IsDesktop(LPCITEMIDLIST pidl);
bool			IsDesktop(TCHAR *szPath);
bool			IsDesktopSubChild(TCHAR *szFullFileName);
HRESULT		GetItemInfoTip(const TCHAR *szItemPath,TCHAR *szInfoTip,int cchMax);
HRESULT		GetItemInfoTip(LPITEMIDLIST pidlComplete,TCHAR *szInfoTip,int cchMax);
bool			MyExpandEnvironmentStrings(const TCHAR *szSrc,TCHAR *szExpandedPath,DWORD nSize);
HRESULT		BuildHDropList(OUT FORMATETC *pftc,OUT STGMEDIUM *pstg,IN std::list<std::wstring> FilenameList);
HRESULT		BuildShellIDList(OUT FORMATETC *pftc,OUT STGMEDIUM *pstg,IN LPCITEMIDLIST pidlDirectory,IN std::list<LPITEMIDLIST> pidlList);
HRESULT		BindToShellFolder(LPCITEMIDLIST pidlDirectory,IShellFolder **pShellFolder);
bool			IsPathGUID(const TCHAR *szPath);
bool			CompareIdls(LPCITEMIDLIST pidl1,LPCITEMIDLIST pidl2);
void			SetFORMATETC(FORMATETC *pftc,CLIPFORMAT cfFormat,DVTARGETDEVICE *ptd,DWORD dwAspect,LONG lindex,DWORD tymed);
void			LoadContextMenuHandlers(IN const TCHAR *szRegKey,OUT std::list<ContextMenuHandler_t> *pContextMenuHandlers);
BOOL			LoadIUnknownFromCLSID(IN TCHAR *szCLSID,OUT ContextMenuHandler_t *pContextMenuHandler);
void			CopyTextToClipboard(const std::wstring &str);


#endif