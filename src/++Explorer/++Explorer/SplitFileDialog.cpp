#include "stdafx.h"
#include "../Helper/FileOperations.h"
#include "../Helper/Helper.h"
#include "../Helper/Macros.h"
#include "../Helper/RegistrySettings.h"
#include "../Helper/XMLSettings.h"
#include "SplitFileDialog.h"
#include "++Explorer_internal.h"

#define REG_SPLITFILE_SETTINGS_KEY	_T("SplitFile")
#define REG_SPLITFILE_SIZE					_T("Size")
#define REG_SPLITFILE_SIZEGROUP			_T("SizeGroup")

#define ELAPSED_TIMER_ID								1
#define ELAPSED_TIMER_TIMEOUT				 1000
#define COUNTER_PATTERN					 _T("/N")

#define POSITION_BYTES		0
#define POSITION_KB				1
#define POSITION_MB				2
#define POSITION_GB				3

#define	ERROR_NONE												0
#define	ERROR_OUTPUT_FILENAME_EMPTY				1
#define	ERROR_OUTPUT_FILENAME_CONSTANT		2
#define	ERROR_OUTPUT_DIRECTORY_EMPTY			3
#define	ERROR_SPLIT_SIZE									4

#define	WM_APP_SETTOTALSPLITCOUNT	   WM_APP+1
#define	WM_APP_SETCURRENTSPLITCOUNT	 WM_APP+2
#define	WM_APP_SPLITFINISHED				 WM_APP+3
#define	WM_APP_INPUTFILEINVALID			 WM_APP+4


static DWORD WINAPI SplitFileThreadProcStub(LPVOID pParam);


CSplitFileDialog& CSplitFileDialog::GetClassInstance()
{
	static CSplitFileDialog theInstance;
	return theInstance;
}

CSplitFileDialog& CSplitFileDialog::GetClassInstance(HINSTANCE hInstance,int iResource,HWND hParent,Explorerplusplus *pexpp,
																										 std::wstring strFullFilename)
{
	CSplitFileDialog& sfd=CSplitFileDialog::GetClassInstance();
	sfd.InitDialogParameters(hInstance,iResource,hParent,true);
	sfd.m_strFullFilename=strFullFilename;
	sfd.m_CurrentError=ERROR_NONE;
	sfd.m_pSFOperation=NULL;
	return sfd;
}

CSplitFileDialog::CSplitFileDialog() : CDialogSettings(REG_SPLITFILE_SETTINGS_KEY)
{
}

CSplitFileDialog::~CSplitFileDialog()
{
}

BOOL CSplitFileDialog::OnInitDialog()
{
	SetDlgItemText(m_hDlg,IDC_SPLIT_EDIT_FILENAME,m_strFullFilename.c_str());
	// File icon
	SHFILEINFO shfi;
	DWORD_PTR dwRes=SHGetFileInfo(m_strFullFilename.c_str(),0,&shfi,sizeof(shfi),SHGFI_ICON);
	if (dwRes)
	{
		ICONINFO ii;
		GetIconInfo(shfi.hIcon,&ii);
		SendDlgItemMessage(m_hDlg,IDC_SPLIT_STATIC_ICON,STM_SETIMAGE,IMAGE_BITMAP,(LPARAM)(ii.hbmColor));
		DeleteObject(ii.hbmColor);
		DeleteObject(ii.hbmMask);
		DestroyIcon(shfi.hIcon);
	}
	// File size
	HANDLE hFile=CreateFile(m_strFullFilename.c_str(),GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
	if (hFile!=INVALID_HANDLE_VALUE)
	{
		LARGE_INTEGER lFileSize;
		GetFileSizeEx(hFile,&lFileSize);
		ULARGE_INTEGER ulFileSize;
		ulFileSize.QuadPart=lFileSize.QuadPart;
		TCHAR szFileSize[32];
		FormatSizeString(ulFileSize,szFileSize,SIZEOF_ARRAY(szFileSize));
		SetDlgItemText(m_hDlg,IDC_SPLIT_EDIT_FILESIZE,szFileSize);
		CloseHandle(hFile);
	}

	TCHAR szOutputDirectory[MAX_PATH];
	StringCchCopy(szOutputDirectory,SIZEOF_ARRAY(szOutputDirectory),m_strFullFilename.c_str());
	PathRemoveFileSpec(szOutputDirectory);
	SetDlgItemText(m_hDlg,IDC_SPLIT_EDIT_OUTPUT,szOutputDirectory);

	HWND hComboBox=GetDlgItem(m_hDlg,IDC_SPLIT_COMBOBOX_SIZES);
	SendMessage(hComboBox,CB_INSERTSTRING,POSITION_BYTES,(LPARAM)(_T("Bytes")));
	SendMessage(hComboBox,CB_INSERTSTRING,POSITION_KB,(LPARAM)(_T("KB")));
	SendMessage(hComboBox,CB_INSERTSTRING,POSITION_MB,(LPARAM)(_T("MB")));
	SendMessage(hComboBox,CB_INSERTSTRING,POSITION_GB,(LPARAM)(_T("GB")));
	SendMessage(hComboBox,CB_SELECTSTRING,(WPARAM)(-1),(LPARAM)(m_strSplitGroup.c_str()));

	HWND hEditSize=GetDlgItem(m_hDlg,IDC_SPLIT_EDIT_SIZE);
	SetWindowText(hEditSize,m_strSplitSize.c_str());
	SendMessage(hEditSize,EM_SETSEL,0,-1);
	SetFocus(hEditSize);

	TCHAR szOutputFilename[MAX_PATH];
	StringCchCopy(szOutputFilename,SIZEOF_ARRAY(szOutputFilename),m_strFullFilename.c_str());
	PathStripPath(szOutputFilename);
	StringCchPrintf(szOutputFilename,SIZEOF_ARRAY(szOutputFilename),_T("%s.part%s"),szOutputFilename,COUNTER_PATTERN);
	SetDlgItemText(m_hDlg,IDC_SPLIT_EDIT_OUTPUTFILENAME,szOutputFilename);

	HFONT hCurentFont=(HFONT)(SendDlgItemMessage(m_hDlg,IDC_SPLIT_STATIC_FILENAMEHELPER,WM_GETFONT,0,0));
	LOGFONT lf;
	GetObject(hCurentFont,sizeof(lf),reinterpret_cast<LPVOID>(&lf));
	lf.lfItalic=TRUE;
	m_hHelperTextFont=CreateFontIndirect(&lf);
	SendDlgItemMessage(m_hDlg,IDC_SPLIT_STATIC_FILENAMEHELPER,WM_SETFONT,(WPARAM)(m_hHelperTextFont),MAKEWORD(TRUE,0));

	SetDlgItemText(m_hDlg,IDC_SPLIT_STATIC_ELAPSEDTIME,_T("00:00:00"));
	RestoreDialogPosition(m_hDlg,false);
	return 0;
}

BOOL CSplitFileDialog::OnTimer(int iTimerID)
{
	if (iTimerID==ELAPSED_TIMER_ID)
	{
		m_uElapsedTime++;

		// Update the elapsed time display (form is hh:mm:ss)
		TCHAR szElapsedTime[9];
		StringCchPrintf(szElapsedTime,SIZEOF_ARRAY(szElapsedTime),_T("%02d:%02d:%02d"),
										m_uElapsedTime/3600,(m_uElapsedTime/60)%60,m_uElapsedTime % 60);
		SetDlgItemText(m_hDlg,IDC_SPLIT_STATIC_ELAPSEDTIME,szElapsedTime);
	}
	return 0;
}

INT_PTR CSplitFileDialog::OnCtlColorStatic(HWND hwnd,HDC hdc)
{
	if (hwnd==GetDlgItem(m_hDlg,IDC_SPLIT_STATIC_FILENAMEHELPER))
	{
		// Set a custom text color for the helper text
		SetTextColor(hdc,RGB(120,120,120));
		SetBkMode(hdc,TRANSPARENT);
		return (INT_PTR)(GetStockObject(NULL_BRUSH));
	}
	return 0;
}

BOOL CSplitFileDialog::OnCommand(WPARAM wParam,LPARAM lParam)
{
	if (HIWORD(wParam))
	{
		if (HIWORD(wParam)==EN_CHANGE && m_CurrentError!=ERROR_NONE)
		{
			// If an error is currently been shown, and it is for the control this notification is been sent for,	hide the error message
			SetDlgItemText(m_hDlg,IDC_SPLIT_STATIC_MESSAGE,EMPTY_STRING);
			m_CurrentError=ERROR_NONE;
		}
	}
	else
	{
		switch(LOWORD(wParam))
		{
			case IDC_SPLIT_BUTTON_OUTPUT:
			{
				std::wstring strOutputFilename;
				if (NFileOperations::CreateBrowseDialog(m_hDlg,_T("Select a destination folder"),strOutputFilename))
					SetDlgItemText(m_hDlg,IDC_SPLIT_EDIT_OUTPUT,strOutputFilename.c_str());
			}
			break;

			case IDOK:
				OnOk();
			break;

			case IDCANCEL:
				if (m_bSplittingFile)
					m_bStopSplitting=true;
				else
					EndDialog(m_hDlg,0);
			break;
		}
	}
	return 0;
}

BOOL CSplitFileDialog::OnDestroy()
{
	if (m_pSFOperation)
	{
		m_pSFOperation->StopSplitting();
		m_pSFOperation->Release();
		m_pSFOperation=NULL;
	}
	DeleteObject(m_hHelperTextFont);
	return 0;
}

void CSplitFileDialog::SaveState()
{
	SaveDialogPosition(m_hDlg);
	GetWindowString(GetDlgItem(m_hDlg,IDC_SPLIT_EDIT_SIZE),m_strSplitSize);
	GetWindowString(GetDlgItem(m_hDlg,IDC_SPLIT_COMBOBOX_SIZES),m_strSplitGroup);
	m_bStateSaved=TRUE;
}

void CSplitFileDialog::OnPrivateMessage(UINT uMsg,WPARAM wParam,LPARAM lParam)
{
	switch(uMsg)
	{
		case WM_APP_SETTOTALSPLITCOUNT:
			SendDlgItemMessage(m_hDlg,IDC_SPLIT_PROGRESS,PBM_SETRANGE32,0,wParam);
		break;

		case WM_APP_SETCURRENTSPLITCOUNT:
			SendDlgItemMessage(m_hDlg,IDC_SPLIT_PROGRESS,PBM_SETPOS,wParam,0);
		break;

		case WM_APP_SPLITFINISHED:
			OnSplitFinished();
		break;

		case WM_APP_INPUTFILEINVALID:
		{
			SetDlgItemText(m_hDlg,IDC_SPLIT_STATIC_MESSAGE,_T("Error - the input file could not be opened"));
			if (m_pSFOperation)
			{
				m_pSFOperation->Release();
				m_pSFOperation=NULL;
			}
			m_bSplittingFile=false;
			m_bStopSplitting=false;
			KillTimer(m_hDlg,ELAPSED_TIMER_ID);
			SetDlgItemText(m_hDlg,IDOK,m_szOk);
		}
		break;
	}
}

void CSplitFileDialog::OnOk()
{
	if (!m_bSplittingFile)
	{
		HWND hOutputFilename=GetDlgItem(m_hDlg,IDC_SPLIT_EDIT_OUTPUTFILENAME);
		if (GetWindowTextLength(hOutputFilename)==0)
		{
			SetDlgItemText(m_hDlg,IDC_SPLIT_STATIC_MESSAGE,_T("Error - please enter an output filename"));
			m_CurrentError=ERROR_OUTPUT_FILENAME_EMPTY;
			SetFocus(hOutputFilename);
			return;
		}

		// Now, check that the filename has a counter in it
		std::wstring strOutputFilename;
		GetWindowString(hOutputFilename,strOutputFilename);
		if (strOutputFilename.find(COUNTER_PATTERN)==std::wstring::npos)
		{
			SetDlgItemText(m_hDlg,IDC_SPLIT_STATIC_MESSAGE,_T("Error - the output filename is constant. Please enter a variable component."));
			m_CurrentError=ERROR_OUTPUT_FILENAME_CONSTANT;
			SetFocus(hOutputFilename);
			return;
		}

		HWND hEditOutputDirectory=GetDlgItem(m_hDlg,IDC_SPLIT_EDIT_OUTPUT);
		if (GetWindowTextLength(hEditOutputDirectory)==0)
		{
			SetDlgItemText(m_hDlg,IDC_SPLIT_STATIC_MESSAGE,_T("Error - please enter an output directory"));
			m_CurrentError=ERROR_OUTPUT_DIRECTORY_EMPTY;
			SetFocus(hEditOutputDirectory);
			return;
		}

		std::wstring strOutputDirectory;
		GetWindowString(hEditOutputDirectory,strOutputDirectory);
		BOOL bTranslated;
		UINT uSplitSize=GetDlgItemInt(m_hDlg,IDC_SPLIT_EDIT_SIZE,&bTranslated,FALSE);
		if (!bTranslated)
		{
			SetDlgItemText(m_hDlg,IDC_SPLIT_STATIC_MESSAGE,_T("Error - please enter a split size"));
			m_CurrentError=ERROR_SPLIT_SIZE;
			SetFocus(GetDlgItem(m_hDlg,IDC_SPLIT_EDIT_SIZE));
			return;
		}

		HWND hComboBox=GetDlgItem(m_hDlg,IDC_SPLIT_COMBOBOX_SIZES);
		int iCurSel=(int)SendMessage(hComboBox,CB_GETCURSEL,0,0);
		switch (iCurSel)
		{
			case POSITION_KB:
				uSplitSize*=SIZE_KB;
			break;

			case POSITION_MB:
				uSplitSize*=SIZE_MB;
			break;

			case POSITION_GB:
				uSplitSize*=SIZE_GB;
			break;
		}

		GetDlgItemText(m_hDlg,IDOK,m_szOk,SIZEOF_ARRAY(m_szOk));
		SetDlgItemText(m_hDlg,IDOK,_T("Stop"));
		m_bSplittingFile=true;
		m_uElapsedTime=0;
		SetTimer(m_hDlg,ELAPSED_TIMER_ID,ELAPSED_TIMER_TIMEOUT,NULL);
		SetDlgItemText(m_hDlg,IDC_SPLIT_STATIC_MESSAGE,_T("Splitting file..."));

		m_pSFOperation=new CSplitFileOperation(m_hDlg,m_strFullFilename,strOutputFilename,strOutputDirectory,uSplitSize);
		HANDLE hThread=CreateThread(NULL,0,SplitFileThreadProcStub,(LPVOID)(m_pSFOperation),0,NULL);
		SetThreadPriority(hThread,THREAD_PRIORITY_LOWEST);
		CloseHandle(hThread);
	}
	else
	{
		m_bStopSplitting=true;
		if (m_pSFOperation)
			m_pSFOperation->StopSplitting();
	}
}

void CSplitFileDialog::OnSplitFinished()
{
	KillTimer(m_hDlg,ELAPSED_TIMER_ID);
	m_bSplittingFile=false;
	m_bStopSplitting=false;
	if (m_pSFOperation)
	{
		m_pSFOperation->Release();
		m_pSFOperation=NULL;
	}
	if (!m_bStopSplitting)
		SetDlgItemText(m_hDlg,IDC_SPLIT_STATIC_MESSAGE,_T("Finished"));
	else
		SetDlgItemText(m_hDlg,IDC_SPLIT_STATIC_MESSAGE,_T("Cancelled"));

	int iHighLimit=(int)(SendDlgItemMessage(m_hDlg,IDC_SPLIT_PROGRESS,PBM_GETRANGE,FALSE,0));
	SendDlgItemMessage(m_hDlg,IDC_SPLIT_PROGRESS,PBM_SETPOS,iHighLimit,0);
	SetDlgItemText(m_hDlg,IDOK,m_szOk);
}

DWORD WINAPI SplitFileThreadProcStub(LPVOID pParam)
{
	CSplitFileOperation *pSplitFile=(CSplitFileOperation*)(pParam);
	pSplitFile->SplitFile();
	return 0;
}

CSplitFileOperation::CSplitFileOperation(HWND hDlg,std::wstring strFullFilename,std::wstring strOutputFilename,
																				 std::wstring strOutputDirectory,UINT uSplitSize)
{
	m_hDlg=hDlg;
	m_strFullFilename=strFullFilename;
	m_strOutputFilename=strOutputFilename;
	m_strOutputDirectory=strOutputDirectory;
	m_uSplitSize=uSplitSize;
	m_bStopSplitting=false;
	InitializeCriticalSection(&m_csStop);
}

CSplitFileOperation::~CSplitFileOperation()
{
	DeleteCriticalSection(&m_csStop);
}

void CSplitFileOperation::SplitFile()
{
	HANDLE hInputFile=CreateFile(m_strFullFilename.c_str(),GENERIC_READ,FILE_SHARE_READ,NULL,OPEN_EXISTING,0,NULL);
	if (hInputFile==INVALID_HANDLE_VALUE)
	{
		PostMessage(m_hDlg,WM_APP_INPUTFILEINVALID,0,0);
		return;
	}

	LARGE_INTEGER lFileSize;
	GetFileSizeEx(hInputFile,&lFileSize);
	LONGLONG nSplits=lFileSize.QuadPart/m_uSplitSize;
	if ((lFileSize.QuadPart%m_uSplitSize)!=0)
		nSplits++;

	PostMessage(m_hDlg,WM_APP_SETTOTALSPLITCOUNT,(WPARAM)(nSplits),0);
	SplitFileInternal(hInputFile,lFileSize);
	CloseHandle(hInputFile);
	SendMessage(m_hDlg,WM_APP_SPLITFINISHED,0,0);
}

void CSplitFileOperation::SplitFileInternal(HANDLE hInputFile,const LARGE_INTEGER &lFileSize)
{
	LARGE_INTEGER lRunningSplitSize={0};
	char *pBuffer=new char[m_uSplitSize];
	bool bStop=false;
	int nSplitsMade=1;
	while (lRunningSplitSize.QuadPart<lFileSize.QuadPart &&	!bStop)
	{
		DWORD dwNumberOfBytesRead;
		ReadFile(hInputFile,(LPVOID)(pBuffer),m_uSplitSize,&dwNumberOfBytesRead,NULL);

		std::wstring strOutputFullFilename;
		ProcessFilename(nSplitsMade,strOutputFullFilename);
		HANDLE hOutputFile=CreateFile(strOutputFullFilename.c_str(),GENERIC_WRITE,0,NULL,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,NULL);
		if (hOutputFile!=INVALID_HANDLE_VALUE)
		{
			DWORD dwNumberOfBytesWritten;
			WriteFile(hOutputFile,(LPCVOID)(pBuffer),dwNumberOfBytesRead,&dwNumberOfBytesWritten,NULL);
			CloseHandle(hOutputFile);
		}

		// TODO: Wait for a set period of time before sending message(so as not to block the GUI)
		PostMessage(m_hDlg,WM_APP_SETCURRENTSPLITCOUNT,nSplitsMade,0);
		lRunningSplitSize.QuadPart+=dwNumberOfBytesRead;
		nSplitsMade++;
		EnterCriticalSection(&m_csStop);
		if(m_bStopSplitting)
			bStop=true;
		LeaveCriticalSection(&m_csStop);
	}
	delete[] pBuffer;
}

void CSplitFileOperation::ProcessFilename(int nSplitsMade,std::wstring &strOutputFullFilename)
{
	std::wstring strOutputFilename=m_strOutputFilename;
	std::wstringstream ss;
	ss<<nSplitsMade;
	strOutputFilename.replace(strOutputFilename.find(COUNTER_PATTERN),2,ss.str());
	strOutputFullFilename=m_strOutputDirectory+_T("\\")+strOutputFilename;
}

void CSplitFileOperation::StopSplitting()
{
	EnterCriticalSection(&m_csStop);
	m_bStopSplitting=true;
	LeaveCriticalSection(&m_csStop);
}

void CSplitFileDialog::SaveExtraRegistrySettings(HKEY hKey)
{
	NRegistrySettings::SaveStringToRegistry(hKey,REG_SPLITFILE_SIZE,m_strSplitSize.c_str());
	NRegistrySettings::SaveStringToRegistry(hKey,REG_SPLITFILE_SIZEGROUP,m_strSplitGroup.c_str());
}

void CSplitFileDialog::LoadExtraRegistrySettings(HKEY hKey)
{
	NRegistrySettings::ReadStringFromRegistry(hKey,REG_SPLITFILE_SIZE,m_strSplitSize);
	NRegistrySettings::ReadStringFromRegistry(hKey,REG_SPLITFILE_SIZEGROUP,m_strSplitGroup);
}

void CSplitFileDialog::SaveExtraXMLSettings(MSXML2::IXMLDOMDocument *pXMLDom,MSXML2::IXMLDOMElement *pParentNode)
{
	NXMLSettings::AddAttributeToNode(pXMLDom,pParentNode,REG_SPLITFILE_SIZE,m_strSplitSize.c_str());
	NXMLSettings::AddAttributeToNode(pXMLDom,pParentNode,REG_SPLITFILE_SIZEGROUP,m_strSplitGroup.c_str());
}

void CSplitFileDialog::DecodeExtraXMLSettings(BSTR bstrName,BSTR bstrValue)
{
	if (lstrcmpi(bstrName,REG_SPLITFILE_SIZE)==0)
		m_strSplitSize=_bstr_t(bstrValue);
	else if(lstrcmpi(bstrName,REG_SPLITFILE_SIZEGROUP)==0)
		m_strSplitGroup=_bstr_t(bstrValue);
}