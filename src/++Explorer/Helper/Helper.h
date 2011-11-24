#ifndef HELPER_INCLUDED
#define HELPER_INCLUDED

#include <windows.h>
#include <winioctl.h>
#include <list>

// Major version numbers for various versions of Windows
#define WINDOWS_VISTA_SEVEN_MAJORVERSION	6
#define WINDOWS_XP_MAJORVERSION						5

#define MAX_STRING_LENGTH	512

/* ShellHelper definitions. */
#define DEFAULT_ICON_FOLDER		0
#define DEFAULT_ICON_FILE			1

#define FRIENDLY_NAME_DESKTOP	_T("Desktop")
#define FRIENDLY_NAME_PICTURES	_T("Pictures")
#define FRIENDLY_NAME_MUSIC		_T("Music")
#define FRIENDLY_NAME_VIDEOS	_T("Videos")
#define FRIENDLY_NAME_DOCUMENTS	_T("Documents")

/* See: http://msdn.microsoft.com/en-us/library/bb776902(v=VS.85).aspx#CFSTR_SHELLIDLIST */
#define HIDA_GetPIDLFolder(pida) (LPCITEMIDLIST)(((LPBYTE)pida)+(pida)->aoffset[0])
#define HIDA_GetPIDLItem(pida, i) (LPCITEMIDLIST)(((LPBYTE)pida)+(pida)->aoffset[i+1])

struct Column_t
{
	int  id;
	BOOL bChecked;
	int  iWidth;
};

enum ReplaceExplorerModes_t
{
	REPLACEEXPLORER_NONE=1,
	REPLACEEXPLORER_FILESYSTEM
};

/* Tab control helper functions. */
void			TabCtrl_SwapItems(HWND hTabCtrl,int iItem1,int iItem2);
void			TabCtrl_SetItemText(HWND,int,TCHAR *);

/* Drive information. */
LONG			GetSectorSize(TCHAR *Drive);
LONG			GetClusterSize(TCHAR *Drive);
LONG			GetFileSectorSize(TCHAR *FileName);
TCHAR			GetFirstDriveNameFromMask(const ULONG ulUnitmask, int &iBitIndex);
TCHAR			GetNextDriveNameFromMask(const ULONG ulUnitmask, int &iBitIndex);

/* Drag and drop helpers. */
DWORD			DetermineCurrentDragEffect(DWORD grfKeyState,DWORD dwCurrentEffect,BOOL bDataAccept,BOOL bOnSameDrive);

/* File helpers. */
int				CreateFileTimeString(FILETIME *FileTime,TCHAR *Buffer,int MaxCharacters);
BOOL			GetRealFileSize(const std::wstring &strFilename,PLARGE_INTEGER lpRealFileSize);
BOOL			CompareFileTypes(TCHAR *pszFile1,TCHAR *pszFile2);
DWORD			BuildFileAttributeString(TCHAR *lpszFileName,TCHAR *Buffer,DWORD BufSize);
void			BuildFileAttributeStringInternal(DWORD dwFileAttributes,TCHAR *szOutput,DWORD cchMax);
size_t		GetFileOwner(TCHAR *szFile,TCHAR *szOwner,DWORD BufSize);
int				ReadFileProperty(TCHAR *lpszFileName,DWORD dwPropertyId,TCHAR *lpszPropertyBuf,DWORD dwBufLen);
HRESULT		GetItemAttributes(TCHAR *szItemParsingPath,SFGAOF *pItemAttributes);
HRESULT		GetItemAttributes(LPCITEMIDLIST pidl,SFGAOF *pItemAttributes);
BOOL			ExecuteFileAction(HWND hwnd,TCHAR *szVerb,TCHAR *szParameters,TCHAR *szStartDirectory,LPCITEMIDLIST pidl);

/* Menu helpers. */
BOOL			lCheckMenuItem(HMENU hMenu,UINT ItemID,BOOL bCheck);
BOOL			lEnableMenuItem(HMENU hMenu,UINT ItemID,BOOL bEnable);

/* Time helpers. */
BOOL			LocalSystemTimeToFileTime(LPSYSTEMTIME lpLocalTime,LPFILETIME lpFileTime);
BOOL			FileTimeToLocalSystemTime(LPFILETIME lpFileTime,LPSYSTEMTIME lpLocalTime);

/* File slack. */
void			WriteFileSlack(TCHAR *szFileName,void *pData,int iDataSize);
int				ReadFileSlack(TCHAR *FileName,TCHAR *pszSlack,int iBufferLen);

/* Default icon indices. */
int				GetDefaultIcon(int iIconType);

/* Infotips. */
HRESULT		GetFileInfoTip(HWND hwnd,LPCITEMIDLIST pidlDirectory,LPCITEMIDLIST *pridl,TCHAR *szInfoTip,UINT cchMax);

/* User interaction. */
BOOL			GetFileNameFromUser(HWND hwnd,TCHAR *FullFileName,TCHAR *InitialDirectory);

/* Device related. */
TCHAR			*DecodePrinterStatus(DWORD dwStatus);

/* Process helpers. */
DWORD			GetCurrentProcessImageName(TCHAR *szImageName,DWORD nSize);
void			SetAsDefaultFileManagerFileSystem();
void			RemoveAsDefaultFileManagerFileSystem();

/* General helper functions. */
void			FormatSizeString(ULARGE_INTEGER lFileSize,TCHAR *pszFileSize,size_t cchBuf);
HINSTANCE	StartCommandPrompt(TCHAR *Directory);
BOOL			SetProcessTokenPrivilege(DWORD ProcessId,TCHAR *PrivilegeName,BOOL bEnablePrivilege);
int				GetRectHeight(RECT *rc);
int				GetRectWidth(RECT *rc);
BOOL			lShowWindow(HWND hwnd,BOOL bShowWindow);
TCHAR*		PrintComma(unsigned long nPrint);
TCHAR*		PrintCommaLargeNum(LARGE_INTEGER lPrint);
bool			CheckWildcardMatch(const TCHAR *szWildcard,const TCHAR *szString,const bool bCaseSensitive, const bool bStarPattern);
bool			CheckWildcardMatchInternal(const TCHAR *szWildcard,const TCHAR *szString,const bool bCaseSensitive, const bool bStarPattern);
void			ReplaceCharacters(TCHAR *str,char ch,char replacement);
TCHAR*		GetToken(TCHAR *ptr,TCHAR *Buffer,TCHAR *BufferLength);
HRESULT		DecodeFriendlyPath(TCHAR *szFriendlyPath,TCHAR *szParsingPath);
void			AddGripperStyle(UINT *fStyle,BOOL bAddGripper);
void			AddWindowStyle(HWND hwnd,UINT fStyle,BOOL bAdd);
void			ReplaceCharacterWithString(TCHAR *szBaseString,TCHAR *szOutput,UINT cchMax,TCHAR chToReplace,TCHAR *szReplacement);
void			CenterWindow(HWND hParent,HWND hChild);
void			UpdateToolbarBandSizing(HWND hRebar,HWND hToolbar);
void			MergeDateTime(SYSTEMTIME *pstOutput,SYSTEMTIME *pstDate,SYSTEMTIME *pstTime);
void			GetWindowString(HWND hwnd,std::wstring &str);
BOOL			lCheckDlgButton(HWND hDlg,int ButtonId,BOOL bCheck);
void			TrimStringLeft(std::wstring &str,const std::wstring &strWhitespace);
void			TrimStringRight(std::wstring &str,const std::wstring &strWhitespace);
void			TrimString(std::wstring &str,const std::wstring &strWhitespace);

Column_t*		GetColumnFromId(std::list<Column_t> &ColumnList,const int id);
std::list<Column_t>::iterator GetColumnFromLVPosition(std::list<Column_t> &ColumnList,const int columnPos);

#endif