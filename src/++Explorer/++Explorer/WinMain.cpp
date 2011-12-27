#include "stdafx.h"
#include "++Explorer.h"
#include "Version.h"
#include "../Helper/ShellHelper.h"
#include "../Helper/Macros.h"
#include <atlconv.h>
#include "SearchDialog.h"

typedef BOOL (WINAPI *MINIDUMPWRITEDUMP)(HANDLE hProcee,DWORD ProcessId,HANDLE hFile,MINIDUMP_TYPE DumpType,
	PMINIDUMP_EXCEPTION_INFORMATION ExceptionParam,PMINIDUMP_USER_STREAM_INFORMATION UserStreamParam,PMINIDUMP_CALLBACK_INFORMATION CallbackParam);

LONG WINAPI MyUnhandledExceptionFilter(struct _EXCEPTION_POINTERS *pExceptionInfo);

extern LRESULT CALLBACK WndProcStub(HWND hwnd,UINT Msg,WPARAM wParam,LPARAM lParam);

DWORD dwControlClasses=ICC_BAR_CLASSES|ICC_COOL_CLASSES|ICC_LISTVIEW_CLASSES|ICC_USEREX_CLASSES|ICC_STANDARD_CLASSES|ICC_LINK_CLASS;

/* Search and options dialogs. */
HWND g_hwndOptions;

HINSTANCE g_hLanguageModule;

LONG WINAPI MyUnhandledExceptionFilter(struct _EXCEPTION_POINTERS *pExceptionInfo)
{
	HMODULE hDbgHelp;
	MINIDUMPWRITEDUMP pMiniDumpWriteDump;
	MINIDUMP_EXCEPTION_INFORMATION mei;
	HANDLE hFile;
	SYSTEMTIME stLocalTime;
	TCHAR szFileName[MAX_PATH];
	TCHAR szPath[MAX_PATH];
	TCHAR szAppName[] = _T("++Explorer");
	LONG ret = EXCEPTION_CONTINUE_SEARCH;

	hDbgHelp = LoadLibrary(_T("Dbghelp.dll"));

	if(hDbgHelp != NULL)
	{
		pMiniDumpWriteDump = (MINIDUMPWRITEDUMP)GetProcAddress(hDbgHelp,"MiniDumpWriteDump");

		if(pMiniDumpWriteDump != NULL)
		{
			GetLocalTime(&stLocalTime);

			MyExpandEnvironmentStrings(_T("%TEMP%"),szPath,SIZEOF_ARRAY(szPath));

			StringCchPrintf(szFileName,SIZEOF_ARRAY(szFileName),
				_T("%s\\%s%s-%02d%02d%04d-%02d%02d%02d.dmp"),
				szPath,szAppName,VERSION_STRING_W,stLocalTime.wDay,stLocalTime.wMonth,
				stLocalTime.wYear,stLocalTime.wHour,stLocalTime.wMinute,stLocalTime.wSecond);
			hFile = CreateFile(szFileName,GENERIC_WRITE,0,NULL,CREATE_ALWAYS,
				FILE_ATTRIBUTE_NORMAL,NULL);

			if(hFile != INVALID_HANDLE_VALUE)
			{
				mei.ThreadId			= GetCurrentThreadId();
				mei.ExceptionPointers	= pExceptionInfo;
				mei.ClientPointers		= NULL;

				pMiniDumpWriteDump(GetCurrentProcess(),GetCurrentProcessId(),hFile,
					MiniDumpNormal,&mei,NULL,NULL);

				/* If this is enabled, it needs to have a proper error message, and block
				access to the main window. */
				/*StringCchPrintf(szMsg,SIZEOF_ARRAY(szMsg),_T("++Explorer has encountered an error and needs to close. \
A minidump has been saved to:\n%s\nPlease report this to the developer."),szFileName);
				MessageBox(NULL,szMsg,szAppName,MB_OK);

				ret = EXCEPTION_EXECUTE_HANDLER;*/
			}
		}
	}

	return ret;
}

int WINAPI WinMain(HINSTANCE hInstance,HINSTANCE hPrevInstance,LPSTR lpCmdLine,int nCmdShow)
{
	OSVERSIONINFO	VersionInfo;
	VersionInfo.dwOSVersionInfoSize=sizeof(OSVERSIONINFO);
	if (GetVersionEx(&VersionInfo)!=0)
	{
		if(VersionInfo.dwMajorVersion<WINDOWS_XP_MAJORVERSION)
		{
			MessageBox(NULL,_T("This application needs Windows XP or above to run properly."),_T("++Explorer"),MB_ICONERROR|MB_OK);
			return 0;
		}
	}

	/* Initialize OLE, as well as the various window classes that
	will be needed (listview, TreeView, comboboxex, etc.). */
	INITCOMMONCONTROLSEX	ccEx;
	ccEx.dwSize=sizeof(INITCOMMONCONTROLSEX);
	ccEx.dwICC=dwControlClasses;
	InitCommonControlsEx(&ccEx);
	OleInitialize(NULL);

	HANDLE hMutex=CreateMutex(NULL,TRUE,_T("++Explorer"));

	/* This dll is needed to create a richedit control. */
	HMODULE	hRichEditLib;
	hRichEditLib=LoadLibrary(_T("Riched20.dll"));

	// Registers the main window class.
	WNDCLASSEX wcex;
	wcex.cbSize			=sizeof(wcex);
	wcex.style			=0;
	wcex.lpfnWndProc=WndProcStub;
	wcex.cbClsExtra	=0;
	wcex.cbWndExtra	=sizeof(Explorerplusplus*);
	wcex.hInstance	=hInstance;
	wcex.hIcon			=(HICON)LoadImage(hInstance,MAKEINTRESOURCE(IDI_MAIN),IMAGE_ICON,48,48,LR_VGACOLOR);
	wcex.hIconSm		=(HICON)LoadImage(hInstance,MAKEINTRESOURCE(IDI_MAIN_SMALL),IMAGE_ICON,16,16,LR_VGACOLOR);
	wcex.hCursor		=LoadCursor(NULL,IDC_ARROW);
	wcex.hbrBackground=(HBRUSH)NULL;
	wcex.lpszMenuName	=NULL;
	wcex.lpszClassName=NExplorerplusplus::CLASS_NAME;
	if (!RegisterClassEx(&wcex))
	{
		MessageBox(NULL,_T("Could not register class"),NExplorerplusplus::WINDOW_NAME,MB_OK|MB_ICONERROR);
		FreeLibrary(hRichEditLib);
		OleUninitialize();
		return 0;
	}

	SetUnhandledExceptionFilter(MyUnhandledExceptionFilter);

	// Create the main window
	HWND hwnd=CreateWindow(NExplorerplusplus::CLASS_NAME,NExplorerplusplus::WINDOW_NAME,WS_OVERLAPPEDWINDOW,CW_USEDEFAULT,CW_USEDEFAULT,
												 CW_USEDEFAULT,	CW_USEDEFAULT, NULL, NULL, hInstance, NULL);
	if (!hwnd)
	{
		MessageBox(NULL,_T("Could not create main window."),NExplorerplusplus::WINDOW_NAME,MB_OK|MB_ICONERROR);
		FreeLibrary(hRichEditLib);
		OleUninitialize();
		return 0;
	}

	WINDOWPLACEMENT	wndpl;
	bool bWindowPosLoaded=false;
	if (TestXMLConfigFileExistance())
		bWindowPosLoaded=LoadWindowPositionFromXML(&wndpl);
	else
		bWindowPosLoaded=LoadWindowPositionFromRegistry(&wndpl);
	if (!bWindowPosLoaded)
	{
		wndpl.showCmd=nCmdShow;
		wndpl.flags=0;
		wndpl.ptMinPosition.x=0;
		wndpl.ptMinPosition.y=0;
		wndpl.ptMaxPosition.x=-1;
		wndpl.ptMaxPosition.y=-1;
		wndpl.rcNormalPosition.left=0;
		wndpl.rcNormalPosition.top=0;
		wndpl.rcNormalPosition.right=wndpl.rcNormalPosition.left+GetSystemMetrics(SM_CXSCREEN)-1;
		wndpl.rcNormalPosition.bottom=wndpl.rcNormalPosition.top+GetSystemMetrics(SM_CYSCREEN)-1;
	}
	// If the incoming state (nCmdShow) is minimized or maximized, use that state instead of the saved state
	if (nCmdShow==SW_MINIMIZE || nCmdShow==SW_SHOWMINIMIZED || nCmdShow==SW_MAXIMIZE)
		wndpl.showCmd=nCmdShow;
	wndpl.length=sizeof(wndpl);
	SetWindowPlacement(hwnd,&wndpl);
	UpdateWindow(hwnd);

	HACCEL hAccl=LoadAccelerators(hInstance,MAKEINTRESOURCE(IDR_MAINACCELERATORS));
	MSG	msg;
	while (GetMessage(&msg,NULL,0,0)>0)
	{
		CSearchDialog& sd=CSearchDialog::GetClassInstance();
		if (!(sd.m_hDlg && IsDialogMessage(sd.m_hDlg,&msg)) && !PropSheet_IsDialogMessage(g_hwndOptions,&msg))
		{
			if (!TranslateAccelerator(hwnd,hAccl,&msg))
			{
				TranslateMessage(&msg);
				DispatchMessage(&msg);
			}
		}
		if (PropSheet_GetCurrentPageHwnd(g_hwndOptions)==NULL)
		{
			DestroyWindow(g_hwndOptions);
			g_hwndOptions=NULL;
		}
	}

	FreeLibrary(hRichEditLib);
	OleUninitialize();
	if (hMutex)
		CloseHandle(hMutex);
	return (int)msg.wParam;
}