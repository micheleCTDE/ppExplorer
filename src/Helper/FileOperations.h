#ifndef FILEOPERATIONS_INCLUDED
#define FILEOPERATIONS_INCLUDED

#include <list>

#define PASTE_CLIPBOARD_LINK		  0
#define PASTE_CLIPBOARD_HARDLINK	1


namespace NFileOperations
{
	enum
	{
		OVERWRITE_ONEPASS=1,
		OVERWRITE_THREEPASS=2
	};

	BOOL	RenameFile(const std::wstring &strOldFilename,const std::wstring &strNewFilename);
	BOOL	DeleteFiles(HWND hwnd,const std::list<std::wstring> &FullFilenameList,BOOL bPermanent=FALSE);
	void	DeleteFileSecurely(const std::wstring &strFilename,int uOverwriteMethod);

	TCHAR	*BuildFilenameList(const std::list<std::wstring> &FilenameList);

	BOOL	SaveDirectoryListing(const std::wstring &strDirectory,const std::wstring &strFilename);

	HRESULT	CreateLinkToFile(const std::wstring &strTargetFilename,const std::wstring &strLinkFilename,const std::wstring &strLinkDescription);
	HRESULT	ResolveLink(HWND hwnd,DWORD fFlags,TCHAR *szLinkFilename,TCHAR *szResolvedPath,int nBufferSize);

	BOOL	CreateBrowseDialog(HWND hOwner,const std::wstring &strTitle,std::wstring &strOutputFilename);
	BOOL	CreateBrowseDialog(HWND hOwner,const std::wstring &strTitle,LPITEMIDLIST *ppidl);
};

HRESULT	CreateNewFolder(TCHAR *Directory,TCHAR *szNewFolderName,int cchMax);
BOOL	ConfirmDeleteFiles(HWND hwnd,BOOL bPermanent,int iNumItems);
HRESULT	CopyFilesToClipboard(std::list<std::wstring> FileNameList,BOOL bMove,IDataObject **pClipboardDataObject);
int PasteFilesFromClipboardSpecial(TCHAR *szDestination,UINT fPasteType);

// Inline functions
inline HRESULT CopyFiles(std::list<std::wstring> FileNameList,IDataObject **pClipboardDataObject);
inline HRESULT CutFiles(std::list<std::wstring> FileNameList,IDataObject **pClipboardDataObject);
inline int PasteLinksToClipboardFiles(TCHAR *szDestination);
inline int PasteHardLinks(TCHAR *szDestination);


// ----- Inline functions definition -----
inline HRESULT CopyFiles(std::list<std::wstring> FileNameList,IDataObject **pClipboardDataObject)
{
	return CopyFilesToClipboard(FileNameList,FALSE,pClipboardDataObject);
}

inline HRESULT CutFiles(std::list<std::wstring> FileNameList,IDataObject **pClipboardDataObject)
{
	return CopyFilesToClipboard(FileNameList,TRUE,pClipboardDataObject);
}

inline int PasteLinksToClipboardFiles(TCHAR *szDestination)
{
	return PasteFilesFromClipboardSpecial(szDestination,PASTE_CLIPBOARD_LINK);
}

inline int PasteHardLinks(TCHAR *szDestination)
{
	return PasteFilesFromClipboardSpecial(szDestination,PASTE_CLIPBOARD_HARDLINK);
}


#endif