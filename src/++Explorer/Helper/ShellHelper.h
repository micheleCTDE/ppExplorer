#ifndef SHELLHELPER_INCLUDED
#define SHELLHELPER_INCLUDED

#include <list>

#define CONTROL_PANEL_CATEGORY_VIEW	_T("::{26EE0668-A00A-44D7-9371-BEB064C98683}")

struct ContextMenuHandler_t
{
	HMODULE		hDLL;
	IUnknown	*pUnknown;
};

void			DecodePath(TCHAR *szInitialPath,TCHAR *szCurrentDirectory,TCHAR *szParsingPath,size_t cchDest);
HRESULT		GetIdlFromParsingName(const TCHAR *szParsingName,LPITEMIDLIST *pidl);
bool			GetDisplayName(TCHAR *szParsingPath,TCHAR *szDisplayName,DWORD uFlags);
bool			GetDisplayName(LPCITEMIDLIST pidlDirectory,TCHAR *szDisplayName,DWORD uFlags);
bool			CheckIdl(LPITEMIDLIST pidl);
bool			IsIdlDirectory(LPITEMIDLIST pidl);
void			GetVirtualFolderParsingPath(UINT uFolderCSIDL,TCHAR *szParsingPath);
bool			CompareVirtualFolders(const TCHAR *pDir, const UINT uFolderCSIDL);
HRESULT		GetVirtualParentPath(LPITEMIDLIST pidlDirectory,LPITEMIDLIST *pidlParent);
bool			IsDesktop(LPCITEMIDLIST pidl);
bool			IsDesktop(TCHAR *szPath);
bool			IsDesktopSubChild(TCHAR *szFullFileName);
HRESULT		GetItemInfoTip(const TCHAR *szItemPath,TCHAR *szInfoTip,int cchMax);
HRESULT		GetItemInfoTip(LPITEMIDLIST pidlComplete,TCHAR *szInfoTip,int cchMax);
bool			MyExpandEnvironmentStrings(TCHAR *szSrc,TCHAR *szExpandedPath,DWORD nSize);
HRESULT		BuildHDropList(OUT FORMATETC *pftc,OUT STGMEDIUM *pstg,IN std::list<std::wstring> FilenameList);
HRESULT		BuildShellIDList(OUT FORMATETC *pftc,OUT STGMEDIUM *pstg,IN LPCITEMIDLIST pidlDirectory,IN std::list<LPITEMIDLIST> pidlList);
HRESULT		BindToShellFolder(LPCITEMIDLIST pidlDirectory,IShellFolder **pShellFolder);
bool			IsPathGUID(TCHAR *szPath);
bool			CompareIdls(LPCITEMIDLIST pidl1,LPCITEMIDLIST pidl2);
void			SetFORMATETC(FORMATETC *pftc,CLIPFORMAT cfFormat,DVTARGETDEVICE *ptd,DWORD dwAspect,LONG lindex,DWORD tymed);
void			LoadContextMenuHandlers(IN const TCHAR *szRegKey,OUT std::list<ContextMenuHandler_t> *pContextMenuHandlers);
BOOL			LoadIUnknownFromCLSID(IN TCHAR *szCLSID,OUT ContextMenuHandler_t *pContextMenuHandler);
void			CopyTextToClipboard(const std::wstring &str);

// Inline functions
inline bool IsFolderVirtual(LPITEMIDLIST pidl);


// ----- Inline functions definition -----
inline bool IsFolderVirtual(LPITEMIDLIST pidl)
{
	TCHAR szParsingPath[MAX_PATH];
	return (!SHGetPathFromIDList(pidl,szParsingPath));
}

#endif