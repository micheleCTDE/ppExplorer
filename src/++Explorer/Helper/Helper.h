#ifndef HELPER_INCLUDED
#define HELPER_INCLUDED

#include <list>

// Disable the '#pragma deprecated' warnings
#pragma warning( disable : 4800 )

// Major version numbers for various versions of Windows
#define WINDOWS_VISTA_SEVEN_MAJORVERSION	6
#define WINDOWS_XP_MAJORVERSION						5

#define MAX_STRING_LENGTH	512

/* ShellHelper definitions. */
#define DEFAULT_ICON_FOLDER		0
#define DEFAULT_ICON_FILE			1


enum ReplaceExplorerModes_t
{
	REPLACEEXPLORER_NONE=1,
	REPLACEEXPLORER_FILESYSTEM
};


// Tab control helper functions
void TabCtrl_SwapItems(HWND hTabCtrl,int iItem1,int iItem2);

/* Drive information. */
TCHAR			GetFirstDriveNameFromMask(const ULONG ulUnitmask, int &iBitIndex);
TCHAR			GetNextDriveNameFromMask(const ULONG ulUnitmask, int &iBitIndex);

/* Drag and drop helpers. */
DWORD			DetermineCurrentDragEffect(DWORD grfKeyState,DWORD dwCurrentEffect,BOOL bDataAccept,BOOL bOnSameDrive);

/* File helpers. */
BOOL			GetRealFileSize(const std::wstring &strFilename,PLARGE_INTEGER lpRealFileSize);
bool			CompareFileTypes(TCHAR *pszFile1,TCHAR *pszFile2);
void			BuildFileAttributeString(TCHAR *lpszFileName,TCHAR *Buffer,DWORD BufSize);
void			BuildFileAttributeStringInternal(DWORD dwFileAttributes,TCHAR *szOutput,DWORD cchMax);
HRESULT		GetItemAttributes(TCHAR *szItemParsingPath,SFGAOF *pItemAttributes);
HRESULT		GetItemAttributes(LPCITEMIDLIST pidl,SFGAOF *pItemAttributes);
BOOL			ExecuteFileAction(HWND hwnd,TCHAR *szVerb,TCHAR *szParameters,TCHAR *szStartDirectory,LPCITEMIDLIST pidl);
BOOL			LocalSystemTimeToFileTime(LPSYSTEMTIME lpLocalTime,LPFILETIME lpFileTime);
BOOL			FileTimeToLocalSystemTime(LPFILETIME lpFileTime,LPSYSTEMTIME lpLocalTime);
int				GetDefaultIcon(int iIconType);
bool			GetFileNameFromUser(HWND hwnd,const TCHAR *szFullFileName,const TCHAR *szInitialDirectory);
TCHAR*    DecodePrinterStatus(DWORD dwStatus);
DWORD			GetCurrentProcessImageName(TCHAR *szImageName,DWORD nSize);
bool			GetUserHomeDir(TCHAR *szDir,DWORD nSize);
void			SetAsDefaultFileManagerFileSystem();
void			RemoveAsDefaultFileManagerFileSystem();

/* General helper functions. */
void			FormatSizeString(ULARGE_INTEGER lFileSize,TCHAR *pszFileSize,size_t cchBuf);
bool			CreateFileTimeString(FILETIME *FileTime,TCHAR *Buffer,int iBufSize);
void			StartCommandPrompt(TCHAR *Directory);
TCHAR*		PrintComma(unsigned long nPrint);
bool			CheckWildcardMatch(const TCHAR *szWildcard,const TCHAR *szString,const bool bCaseSensitive, const bool bStarPattern);
bool			CheckWildcardMatchInternal(const TCHAR *szWildcard,const TCHAR *szString,const bool bCaseSensitive, const bool bStarPattern);
void			ReplaceCharacters(TCHAR *str,char ch,char replacement);
TCHAR*		GetToken(TCHAR *ptr,TCHAR *Buffer,TCHAR *BufferLength);
HRESULT		DecodeFriendlyPath(TCHAR *szFriendlyPath,TCHAR *szParsingPath);
void			ReplaceCharacterWithString(TCHAR *szBaseString,TCHAR *szOutput,UINT cchMax,TCHAR chToReplace,TCHAR *szReplacement);
void			CenterWindow(HWND hParent,HWND hChild);
void			UpdateToolbarBandSizing(HWND hRebar,HWND hToolbar);
void			MergeDateTime(SYSTEMTIME *pstOutput,SYSTEMTIME *pstDate,SYSTEMTIME *pstTime);
void			GetWindowString(HWND hwnd,std::wstring &str);
void			TrimString(std::wstring &str,const std::wstring &strWhitespace);

// Inline functions
inline void SetDlgButtonStatus(HWND hDlg,int ButtonId,bool bCheck);
inline bool GetDlgButtonStatus(HWND hDlg,int ButtonId);
inline void SetMenuItem_Check(HMENU hMenu,UINT ItemID,bool bCheck);
inline void SetMenuItem_Enable(HMENU hMenu,UINT ItemID,bool bCheck);
inline int  GetRectHeight(RECT *rc);
inline int  GetRectWidth(RECT *rc);

inline bool CtrlIsPressed();
inline bool ShiftIsPressed();
inline bool AltIsPressed();


// ----- Inline functions definition -----
inline void SetDlgButtonStatus(HWND hDlg,int ButtonId,bool bCheck)
{
	CheckDlgButton(hDlg,ButtonId,(bCheck ? BST_CHECKED : BST_UNCHECKED));
}

inline bool GetDlgButtonStatus(HWND hDlg,int ButtonId)
{
	return IsDlgButtonChecked(hDlg,ButtonId)==BST_CHECKED;
}

inline void SetMenuItem_Check(HMENU hMenu,UINT ItemID,bool bCheck)
{
	CheckMenuItem(hMenu,ItemID,(bCheck ? MF_CHECKED : MF_UNCHECKED));
}

inline void SetMenuItem_Enable(HMENU hMenu,UINT ItemID,bool bCheck)
{
	EnableMenuItem(hMenu,ItemID,(bCheck ? MF_ENABLED : MF_GRAYED));
}

inline int GetRectHeight(RECT *rc)
{
	return rc->bottom-rc->top;
}

inline int GetRectWidth(RECT *rc)
{
	return rc->right-rc->left;
}

inline bool CtrlIsPressed()
{
  return GetKeyState(VK_CONTROL) & 0x80;
}

inline bool ShiftIsPressed()
{
  return GetKeyState(VK_SHIFT) & 0x80;
}

inline bool AltIsPressed()
{
  return GetKeyState(VK_MENU) & 0x80;
}

#endif