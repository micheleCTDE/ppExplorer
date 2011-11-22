/******************************************************************
 *
 * Project: ++Explorer
 * File: SearchDialog.cpp
 * License: GPL - See COPYING in the top level directory
 *
 * Handles all messages associated with the 'Search' dialog box.
 *
 * Written by David Erceg
 * www.explorerplusplus.com
 *
 *****************************************************************/

#include "stdafx.h"
#include <regex>
#include "++Explorer.h"
#include "++Explorer_internal.h"
#include "SearchDialog.h"
#include "MainResource.h"
#include "../Helper/BaseDialog.h"
#include "../Helper/FileContextMenuManager.h"
#include "../Helper/Helper.h"
#include "../Helper/ListViewHelper.h"
#include "../Helper/Macros.h"
#include "../Helper/RegistrySettings.h"
#include "../Helper/ShellHelper.h"
#include "../Helper/XMLSettings.h"

#define REG_SEARCH_DIRECTORY_KEY			_T("Directories")
#define REG_SEARCH_DIRECTORY_ENTRY		_T("Directory_")
#define REG_SEARCH_DIRECTORY_PATTERN	_T("Directory_*")
#define REG_SEARCH_FILENAME_KEY				_T("Filenames")
#define REG_SEARCH_FILENAME_ENTRY			_T("Filename_")
#define REG_SEARCH_FILENAME_PATTERN		_T("Filename_*")
#define REG_SEARCH_COLUMN_WIDTH_0			_T("ColumnWidth0")
#define REG_SEARCH_COLUMN_WIDTH_1			_T("ColumnWidth1")
#define REG_SEARCH_COLUMN_WIDTH_2			_T("ColumnWidth2")
#define REG_SEARCH_COLUMN_WIDTH_3			_T("ColumnWidth3")
#define REG_SEARCH_SUB_FOLDERS				_T("SearchSubFolders")
#define REG_SEARCH_USE_REGEX					_T("UseRegularExpressions")
#define REG_SEARCH_CASE_INSENSITIVE		_T("CaseInsensitive")
#define REG_SEARCH_USESTARTFILENAME		_T("UseStarFilenamePattern")
#define REG_SEARCH_ATTR_DIRECTORY			_T("Attr_Directory")
#define REG_SEARCH_ATTR_HIDDEN				_T("Attr_Hidden")
#define REG_SEARCH_ATTR_READONLY			_T("Attr_ReadOnly")
#define REG_SEARCH_ATTR_SYSTEM				_T("Attr_System")

#define SEARCH_TYPE_FOLDER						_T("[Folder]")

namespace NSearchDialog
{
	const int		WM_APP_SEARCHITEMFOUND = WM_APP + 1;
	const int		WM_APP_SEARCHFINISHED = WM_APP + 2;
	const int		WM_APP_SEARCHCHANGEDDIRECTORY = WM_APP + 3;
	const int		WM_APP_REGULAREXPRESSIONINVALID = WM_APP + 4;

	int CALLBACK	SortResultsStub(LPARAM lParam1,LPARAM lParam2,LPARAM lParamSort);

	DWORD WINAPI	SearchThread(LPVOID pParam);
	int CALLBACK	BrowseCallbackProc(HWND hwnd,UINT uMsg,LPARAM lParam,LPARAM lpData);
}

const TCHAR CSearchDialogPersistentSettings::SETTINGS_KEY[] = _T("Search");

CSearchDialog* CSearchDialog::s_pInstance=NULL; 

CSearchDialog* CSearchDialog::GetNewClassInstance(HINSTANCE hInstance,int iResource,HWND hParent,
																					TCHAR *szSearchDirectory,Explorerplusplus *pexpp)
{
	if (!s_pInstance)
		s_pInstance=new CSearchDialog(hInstance,iResource,hParent,szSearchDirectory,pexpp);

	return s_pInstance;
}

// Used when need a pointer to the class, but the current dirrectory is unknown or not available
CSearchDialog* CSearchDialog::GetExistingClassInstance()
{
	if (s_pInstance)
		return s_pInstance;
	else
		return NULL;
}

CSearchDialog::CSearchDialog(HINSTANCE hInstance,int iResource,HWND hParent,TCHAR *szSearchDirectory,Explorerplusplus *pexpp) :
														CBaseDialog(hInstance,iResource,hParent,true)
{
	StringCchCopy(m_szSearchDirectory,SIZEOF_ARRAY(m_szSearchDirectory),szSearchDirectory);

	m_pexpp=pexpp;
	m_bSearching=FALSE;
	m_bStopSearching=FALSE;
	m_bExit=FALSE;
	m_bSetSearchTimer=TRUE;
	m_iInternalIndex=0;
	m_iPreviousSelectedColumn=-1;
	m_pSearch=NULL;
	m_SortMode=SORT_NONE;
	m_bSortAscending=true;
	m_hListView=NULL;

	m_sdps=&CSearchDialogPersistentSettings::GetInstance();
}

CSearchDialog::~CSearchDialog()
{
	DestroyIcon(m_hDialogIcon);
	DestroyIcon(m_hDirectoryIcon);
	DestroyIcon(m_hDelHistoryIcon);

	if (m_pSearch!=NULL)
	{
		m_pSearch->StopSearching();
		m_pSearch->Release();
	}

	m_bShowingModelessDialog=FALSE;
	s_pInstance=NULL;
}

BOOL CSearchDialog::OnInitDialog()
{
	if (!m_sdps->m_SearchPatterns.empty())
	{
		SetDlgItemText(m_hDlg,IDC_COMBO_NAME,m_sdps->m_SearchPatterns.front().c_str());
	}
	SetDlgItemText(m_hDlg,IDC_COMBO_DIRECTORY,m_szSearchDirectory);

	HIMAGELIST himl=ImageList_Create(16,16,ILC_COLOR32|ILC_MASK,0,48);
	HBITMAP hBitmap=LoadBitmap(GetModuleHandle(0),MAKEINTRESOURCE(IDB_SHELLIMAGES));
	ImageList_Add(himl,hBitmap,NULL);

	m_hDirectoryIcon =ImageList_GetIcon(himl,SHELLIMAGES_NEWTAB,ILD_NORMAL);
	m_hDialogIcon    =ImageList_GetIcon(himl,SHELLIMAGES_SEARCH,ILD_NORMAL);
	m_hDelHistoryIcon=ImageList_GetIcon(himl,SHELLIMAGES_DELETE,ILD_NORMAL);

	SendMessage(GetDlgItem(m_hDlg,IDC_BUTTON_DIRECTORY),BM_SETIMAGE,
							IMAGE_ICON,reinterpret_cast<LPARAM>(m_hDirectoryIcon));
	SendMessage(GetDlgItem(m_hDlg,IDC_BUTTON_FILE_CLEAR_HISTORY),BM_SETIMAGE,
							IMAGE_ICON,reinterpret_cast<LPARAM>(m_hDelHistoryIcon));
	SendMessage(GetDlgItem(m_hDlg,IDC_BUTTON_DIR_CLEAR_HISTORY),BM_SETIMAGE,
							IMAGE_ICON,reinterpret_cast<LPARAM>(m_hDelHistoryIcon));

	SetClassLongPtr(m_hDlg,GCLP_HICONSM,reinterpret_cast<LONG_PTR>(m_hDialogIcon));

	DeleteObject(hBitmap);
	ImageList_Destroy(himl);

	m_hListView=GetDlgItem(m_hDlg,IDC_LISTVIEW_SEARCHRESULTS);

	ListView_SetExtendedListViewStyleEx(m_hListView,LVS_EX_GRIDLINES|LVS_EX_DOUBLEBUFFER,
									LVS_EX_GRIDLINES|LVS_EX_DOUBLEBUFFER);

	HIMAGELIST himlSmall;
	Shell_GetImageLists(NULL,&himlSmall);
	ListView_SetImageList(m_hListView,himlSmall,LVSIL_SMALL);

	SetWindowTheme(m_hListView,L"Explorer",NULL);

	int i = 0;
	for each (auto ci in m_sdps->m_Columns)
	{
		TCHAR szTemp[128];
		LoadString(GetInstance(),ci.uStringID,szTemp,SIZEOF_ARRAY(szTemp));

		LVCOLUMN lvColumn;
		lvColumn.mask=LVCF_TEXT;
		lvColumn.pszText=szTemp;
		ListView_InsertColumn(m_hListView,i,&lvColumn);

		i++;
	}

	RECT rc;
	GetClientRect(m_hListView,&rc);
	ListView_SetColumnWidth(m_hListView,0,(1.0/4.0)*GetRectWidth(&rc));
	ListView_SetColumnWidth(m_hListView,1,(0.3/4.0)*GetRectWidth(&rc));
	ListView_SetColumnWidth(m_hListView,2,(1.80/4.0)*GetRectWidth(&rc));
	ListView_SetColumnWidth(m_hListView,3,(0.9/4.0)*GetRectWidth(&rc));

	lCheckDlgButton(m_hDlg,IDC_CHECK_DIRECTORY,m_sdps->m_bDirectory);
	lCheckDlgButton(m_hDlg,IDC_CHECK_HIDDEN,m_sdps->m_bHidden);
	lCheckDlgButton(m_hDlg,IDC_CHECK_READONLY,m_sdps->m_bReadOnly);
	lCheckDlgButton(m_hDlg,IDC_CHECK_SYSTEM,m_sdps->m_bSystem);
	lCheckDlgButton(m_hDlg,IDC_CHECK_SEARCHSUBFOLDERS,m_sdps->m_bSearchSubFolders);
	lCheckDlgButton(m_hDlg,IDC_CHECK_CASEINSENSITIVE,m_sdps->m_bCaseInsensitive);
	lCheckDlgButton(m_hDlg,IDC_CHECK_USEREGULAREXPRESSIONS,m_sdps->m_bUseRegularExpressions);
	lCheckDlgButton(m_hDlg,IDC_CHECK_USE_STAR_FILENAME_PATTERN,m_sdps->m_bUseStarFilenamePattern);

	HWND hComboBoxEx = GetDlgItem(m_hDlg,IDC_COMBO_DIRECTORY);
	HWND hComboBox = reinterpret_cast<HWND>(SendMessage(hComboBoxEx,CBEM_GETCOMBOCONTROL,0,0));

	int iItem=0;
	for each(auto strDirectory in m_sdps->m_SearchDirectories)
	{
		TCHAR szDirectory[MAX_PATH*2];

		StringCchCopy(szDirectory,SIZEOF_ARRAY(szDirectory),strDirectory.c_str());

		COMBOBOXEXITEM cbi;
		cbi.mask	= CBEIF_TEXT;
		cbi.iItem	= iItem++;
		cbi.pszText	= szDirectory;
		SendMessage(hComboBoxEx,CBEM_INSERTITEM,0,reinterpret_cast<LPARAM>(&cbi));
	}

	ComboBox_SetCurSel(hComboBox,0);
	hComboBoxEx = GetDlgItem(m_hDlg,IDC_COMBO_NAME);
	hComboBox = reinterpret_cast<HWND>(SendMessage(hComboBoxEx,CBEM_GETCOMBOCONTROL,0,0));
	iItem = 0;

	for each(auto strPattern in m_sdps->m_SearchPatterns)
	{
		TCHAR szPattern[MAX_PATH];

		StringCchCopy(szPattern,SIZEOF_ARRAY(szPattern),strPattern.c_str());

		COMBOBOXEXITEM cbi;
		cbi.mask	= CBEIF_TEXT;
		cbi.iItem	= iItem++;
		cbi.pszText	= szPattern;
		SendMessage(hComboBoxEx,CBEM_INSERTITEM,0,reinterpret_cast<LPARAM>(&cbi));
	}

	ComboBox_SetCurSel(hComboBox,0);

	if (m_sdps->m_bStateSaved)
	{
		bool bFlag=true;
		for (int i=0; i<m_sdps->m_Columns.size(); i++)
		{
			if (m_sdps->m_Columns[i].iWidth==-1)
			{
				bFlag=false;
				break;
			}
		}

		if (bFlag)
		{
			for (int i=0; i<m_sdps->m_Columns.size(); i++)
				ListView_SetColumnWidth(m_hListView,i,m_sdps->m_Columns[i].iWidth);
		}
	}

	m_sdps->RestoreDialogPosition(m_hDlg,true);
	UpdateListViewHeader();

	SetFocus(GetDlgItem(m_hDlg,IDC_COMBO_NAME));

	return FALSE;
}

void CSearchDialog::GetResizableControlInformation(CBaseDialog::DialogSizeConstraint &dsc,
	std::list<CResizableDialog::Control_t> &ControlList)
{
	dsc = CBaseDialog::DIALOG_SIZE_CONSTRAINT_NONE;

	CResizableDialog::Control_t Control;

	Control.iID = IDC_COMBO_NAME;
	Control.Type = CResizableDialog::TYPE_RESIZE;
	Control.Constraint = CResizableDialog::CONSTRAINT_X;
	ControlList.push_back(Control);

	Control.iID = IDC_COMBO_DIRECTORY;
	Control.Type = CResizableDialog::TYPE_RESIZE;
	Control.Constraint = CResizableDialog::CONSTRAINT_X;
	ControlList.push_back(Control);

	Control.iID = IDC_BUTTON_DIRECTORY;
	Control.Type = CResizableDialog::TYPE_MOVE;
	Control.Constraint = CResizableDialog::CONSTRAINT_X;
	ControlList.push_back(Control);

	Control.iID = IDC_BUTTON_FILE_CLEAR_HISTORY;
	Control.Type = CResizableDialog::TYPE_MOVE;
	Control.Constraint = CResizableDialog::CONSTRAINT_X;
	ControlList.push_back(Control);

	Control.iID = IDC_BUTTON_DIR_CLEAR_HISTORY;
	Control.Type = CResizableDialog::TYPE_MOVE;
	Control.Constraint = CResizableDialog::CONSTRAINT_X;
	ControlList.push_back(Control);

	Control.iID = IDC_LISTVIEW_SEARCHRESULTS;
	Control.Type = CResizableDialog::TYPE_RESIZE;
	Control.Constraint = CResizableDialog::CONSTRAINT_NONE;
	ControlList.push_back(Control);

	Control.iID = IDC_STATIC_STATUSLABEL;
	Control.Type = CResizableDialog::TYPE_MOVE;
	Control.Constraint = CResizableDialog::CONSTRAINT_Y;
	ControlList.push_back(Control);

	Control.iID = IDC_STATIC_STATUS;
	Control.Type = CResizableDialog::TYPE_MOVE;
	Control.Constraint = CResizableDialog::CONSTRAINT_Y;
	ControlList.push_back(Control);

	Control.iID = IDC_STATIC_STATUS;
	Control.Type = CResizableDialog::TYPE_RESIZE;
	Control.Constraint = CResizableDialog::CONSTRAINT_X;
	ControlList.push_back(Control);

	Control.iID = IDC_LINK_STATUS;
	Control.Type = CResizableDialog::TYPE_MOVE;
	Control.Constraint = CResizableDialog::CONSTRAINT_Y;
	ControlList.push_back(Control);

	Control.iID = IDC_LINK_STATUS;
	Control.Type = CResizableDialog::TYPE_RESIZE;
	Control.Constraint = CResizableDialog::CONSTRAINT_X;
	ControlList.push_back(Control);

	Control.iID = IDC_STATIC_ETCHEDHORZ;
	Control.Type = CResizableDialog::TYPE_MOVE;
	Control.Constraint = CResizableDialog::CONSTRAINT_Y;
	ControlList.push_back(Control);

	Control.iID = IDC_STATIC_ETCHEDHORZ;
	Control.Type = CResizableDialog::TYPE_RESIZE;
	Control.Constraint = CResizableDialog::CONSTRAINT_X;
	ControlList.push_back(Control);

	Control.iID = IDSEARCH;
	Control.Type = CResizableDialog::TYPE_MOVE;
	Control.Constraint = CResizableDialog::CONSTRAINT_NONE;
	ControlList.push_back(Control);

	Control.iID = IDEXIT;
	Control.Type = CResizableDialog::TYPE_MOVE;
	Control.Constraint = CResizableDialog::CONSTRAINT_NONE;
	ControlList.push_back(Control);

	Control.iID = IDC_GRIPPER;
	Control.Type = CResizableDialog::TYPE_MOVE;
	Control.Constraint = CResizableDialog::CONSTRAINT_NONE;
	ControlList.push_back(Control);
}

BOOL CSearchDialog::OnCommand(WPARAM wParam,LPARAM lParam)
{
	switch(LOWORD(wParam))
	{
		case IDSEARCH:
			OnSearch();
		break;

		case IDC_BUTTON_DIRECTORY:
		{
			BROWSEINFO bi;
			TCHAR szDirectory[MAX_PATH*2];
			TCHAR szDisplayName[MAX_PATH];
			TCHAR szParsingPath[MAX_PATH*2];
			TCHAR szTitle[MAX_PATH];
			TCHAR szTemp[MAX_PATH*2];
			BOOL  bControlPressed = GetKeyState(VK_CONTROL) & 0x80;

			LoadString(GetInstance(),IDS_SEARCHDIALOG_TITLE,szTitle,SIZEOF_ARRAY(szTitle));

			GetDlgItemText(m_hDlg,IDC_COMBO_DIRECTORY,szDirectory,SIZEOF_ARRAY(szDirectory));

			bool bMultiplePattern = FALSE;
			int i;

			for (i=0; i<lstrlen(szDirectory); ++i)
			{
				if (szDirectory[i] == '|')
				{
					bMultiplePattern = TRUE;
					break;
				}
			}

			if (bMultiplePattern)
				StringCchCopy(szTemp,i+1,szDirectory);
			else
				StringCchCopy(szTemp,SIZEOF_ARRAY(szTemp),szDirectory);

			bi.hwndOwner		= m_hDlg;
			bi.pidlRoot			= NULL;
			bi.pszDisplayName	= szDisplayName;
			bi.lpszTitle		= szTitle;
			bi.ulFlags			= BIF_RETURNONLYFSDIRS|BIF_NEWDIALOGSTYLE;
			bi.lpfn				= NSearchDialog::BrowseCallbackProc;
			bi.lParam			= reinterpret_cast<LPARAM>(szTemp);
			PIDLIST_ABSOLUTE pidl = SHBrowseForFolder(&bi);

			if(pidl != NULL)
			{
				GetDisplayName(pidl,szParsingPath,SHGDN_FORPARSING);

				if (!bControlPressed || !lstrlen(szDirectory))
				{
					SetDlgItemText(m_hDlg,IDC_COMBO_DIRECTORY,szParsingPath);
				}
				else
				{
					// CTRL was pressed, add selected folder to current path
					StringCchPrintf(szTemp,SIZEOF_ARRAY(szTemp),
						_T("%s|%s"),szDirectory,szParsingPath);
					SetDlgItemText(m_hDlg,IDC_COMBO_DIRECTORY,szTemp);
				}

				CoTaskMemFree(pidl);
			}
		}
		break;

		case IDC_BUTTON_FILE_CLEAR_HISTORY:
		{
			if (MessageBox(m_hDlg, _T("Are you sure you want\nto delete all history entries?"),
				NExplorerplusplus::WINDOW_NAME, MB_ICONQUESTION|MB_YESNO)==IDYES)
			{
				m_sdps->m_SearchPatterns.clear();

				HWND hComboBoxEx = GetDlgItem(m_hDlg,IDC_COMBO_NAME);
				int nRes = static_cast<int>(SendMessage(hComboBoxEx,CBEM_DELETEITEM,0,0));

				while (nRes != CB_ERR && nRes>0)
				{
					nRes = static_cast<int>(SendMessage(hComboBoxEx,CBEM_DELETEITEM,0,0));
				}
			}
		}
		break;

		case IDC_BUTTON_DIR_CLEAR_HISTORY:
		{
			if (MessageBox(m_hDlg, _T("Are you sure you want\nto delete all history entries?"),
				NExplorerplusplus::WINDOW_NAME, MB_ICONQUESTION|MB_YESNO)==IDYES)
			{
				m_sdps->m_SearchDirectories.clear();

				HWND hComboBoxEx = GetDlgItem(m_hDlg,IDC_COMBO_DIRECTORY);
				int nRes = static_cast<int>(SendMessage(hComboBoxEx,CBEM_DELETEITEM,0,0));

				while (nRes != CB_ERR && nRes>0)
				{
					nRes = static_cast<int>(SendMessage(hComboBoxEx,CBEM_DELETEITEM,0,0));
				}
			}
		}
		break;

		case IDEXIT:
			if (m_bSearching)
			{
				m_bExit=TRUE;
				m_bStopSearching=TRUE;
			}
			else
				DestroyWindow(m_hDlg);
		break;

		case IDCANCEL:
			DestroyWindow(m_hDlg);
		break;
	}

	return 0;
}

int CALLBACK NSearchDialog::BrowseCallbackProc(HWND hwnd,UINT uMsg,LPARAM lParam,LPARAM lpData)
{
	assert(lpData != NULL);

	TCHAR *szSearchPattern = reinterpret_cast<TCHAR *>(lpData);

	switch(uMsg)
	{
	case BFFM_INITIALIZED:
		SendMessage(hwnd,BFFM_SETSELECTION,TRUE,reinterpret_cast<LPARAM>(szSearchPattern));
		break;
	}

	return 0;
}

void CSearchDialog::OnSearch()
{
	if (!m_bSearching)
	{
		ShowWindow(GetDlgItem(m_hDlg,IDC_LINK_STATUS),SW_HIDE);
		ShowWindow(GetDlgItem(m_hDlg,IDC_STATIC_STATUS),SW_SHOW);

		m_AwaitingSearchItems.clear();
		m_SearchFilesMap.clear();
		m_iInternalIndex=0;
		m_SortMode=SORT_NONE;
		UpdateListViewHeader();

		ListView_DeleteAllItems(m_hListView);

		TCHAR szBaseDirectory[MAX_PATH*2];
		TCHAR szSearchPattern[MAX_PATH];

		/* Get the directory and name, and remove leading and
		trailing whitespace. */
		GetDlgItemText(m_hDlg,IDC_COMBO_DIRECTORY,szBaseDirectory,
			SIZEOF_ARRAY(szBaseDirectory));
		PathRemoveBlanks(szBaseDirectory);
		GetDlgItemText(m_hDlg,IDC_COMBO_NAME,szSearchPattern,
			SIZEOF_ARRAY(szSearchPattern));
		PathRemoveBlanks(szSearchPattern);

		BOOL bSearchSubFolders = IsDlgButtonChecked(m_hDlg,IDC_CHECK_SEARCHSUBFOLDERS) ==
			BST_CHECKED;

		BOOL bUseRegularExpressions = IsDlgButtonChecked(m_hDlg,IDC_CHECK_USEREGULAREXPRESSIONS) ==
			BST_CHECKED;

		BOOL bCaseInsensitive = IsDlgButtonChecked(m_hDlg,IDC_CHECK_CASEINSENSITIVE) ==
			BST_CHECKED;

		BOOL bUseStarFilenamePattern = IsDlgButtonChecked(m_hDlg,IDC_CHECK_USE_STAR_FILENAME_PATTERN) ==
			BST_CHECKED;

		DWORD dwAttributes=0;
		if(IsDlgButtonChecked(m_hDlg,IDC_CHECK_DIRECTORY)==BST_CHECKED)
			dwAttributes|=FILE_ATTRIBUTE_DIRECTORY;
		if(IsDlgButtonChecked(m_hDlg,IDC_CHECK_HIDDEN)==BST_CHECKED)
			dwAttributes|=FILE_ATTRIBUTE_HIDDEN;
		if(IsDlgButtonChecked(m_hDlg,IDC_CHECK_READONLY)==BST_CHECKED)
			dwAttributes|=FILE_ATTRIBUTE_READONLY;
		if(IsDlgButtonChecked(m_hDlg,IDC_CHECK_SYSTEM)==BST_CHECKED)
			dwAttributes|=FILE_ATTRIBUTE_SYSTEM;

		/* Save the directory pattern. If it is already in the list,
		   move the pattern to the first position */
		if (m_sdps->m_SearchDirectories.empty() ||
			lstrcmp(szBaseDirectory,m_sdps->m_SearchDirectories.begin()->c_str()) != 0)
		{
			HWND hComboBoxEx = GetDlgItem(m_hDlg,IDC_COMBO_DIRECTORY);
			HWND hComboBox = reinterpret_cast<HWND>(SendMessage(hComboBoxEx,CBEM_GETCOMBOCONTROL,0,0));

			// Search against old entries
			if (!m_sdps->m_SearchDirectories.empty())
			{
				std::list<std::wstring>::iterator itr;
				
				int j;
				for (itr = m_sdps->m_SearchDirectories.begin(), j=0;
				     itr != m_sdps->m_SearchDirectories.end(); itr++, j++)
				{
					if (lstrcmp(szBaseDirectory,itr->c_str()) == 0)
					{
						// Remove old entry, since it will be pushed back at the beginning
						m_sdps->m_SearchDirectories.erase(itr);
						SendMessage(hComboBoxEx,CBEM_DELETEITEM,j,0);
						break;
					}
				}
			}
			
			// Save
			m_sdps->m_SearchDirectories.push_front(szBaseDirectory);

			COMBOBOXEXITEM cbi;
			cbi.mask	= CBEIF_TEXT;
			cbi.iItem	= 0;
			cbi.pszText	= szBaseDirectory;
			SendMessage(hComboBoxEx,CBEM_INSERTITEM,0,reinterpret_cast<LPARAM>(&cbi));

			ComboBox_SetCurSel(hComboBox,0);
		}

		/* Save the filename pattern. If it is already in the list,
		   move the pattern to the first position */
		if (m_sdps->m_SearchPatterns.empty() ||
			lstrcmp(szSearchPattern,m_sdps->m_SearchPatterns.begin()->c_str()) != 0)
		{
			HWND hComboBoxEx = GetDlgItem(m_hDlg,IDC_COMBO_NAME);
			HWND hComboBox = (HWND)SendMessage(hComboBoxEx,CBEM_GETCOMBOCONTROL,0,0);

			// Search against old entries
			if (!m_sdps->m_SearchPatterns.empty())
			{
				std::list<std::wstring>::iterator itr;
				
				int j;
				for (itr = m_sdps->m_SearchPatterns.begin(), j=0;
				     itr != m_sdps->m_SearchPatterns.end(); itr++, j++)
				{
					if (lstrcmp(szSearchPattern,itr->c_str()) == 0)
					{
						// Remove old entry, since it will be pushed back at the beginning
						m_sdps->m_SearchPatterns.erase(itr);
						SendMessage(hComboBoxEx,CBEM_DELETEITEM,j,0);
						break;
					}
				}
			}
			
			// Save
			m_sdps->m_SearchPatterns.push_front(szSearchPattern);

			COMBOBOXEXITEM cbi;
			cbi.mask	= CBEIF_TEXT;
			cbi.iItem	= 0;
			cbi.pszText	= szSearchPattern;
			SendMessage(hComboBoxEx,CBEM_INSERTITEM,0,(LPARAM)&cbi);

			ComboBox_SetCurSel(hComboBox,0);
		}

		/* Turn search patterns of the form '???' into '*???*', and
		use this modified string to search. This is done after the filename pattern entry 
		has already been saved, to avoid saving * in front and at the back of the pattern */
		if(bUseStarFilenamePattern && !bUseRegularExpressions && lstrlen(szSearchPattern) > 0)
		{
			if(szSearchPattern[0] != '*' &&
				szSearchPattern[lstrlen(szSearchPattern) - 1] != '*')
			{

				TCHAR szTemp[MAX_PATH];

				StringCchPrintf(szTemp,SIZEOF_ARRAY(szTemp),_T("*%s*"),
					szSearchPattern);
				StringCchCopy(szSearchPattern,SIZEOF_ARRAY(szSearchPattern),
					szTemp);
			}
		}

		m_pSearch = new CSearch(m_hDlg,szBaseDirectory,szSearchPattern,
			dwAttributes,bUseRegularExpressions,bCaseInsensitive,bSearchSubFolders,bUseStarFilenamePattern);
		m_pSearch->AddRef();

		GetDlgItemText(m_hDlg,IDSEARCH,m_szSearchButton,SIZEOF_ARRAY(m_szSearchButton));

		TCHAR szTemp[64];

		LoadString(GetInstance(),IDS_STOP,szTemp,SIZEOF_ARRAY(szTemp));
		SetDlgItemText(m_hDlg,IDSEARCH,szTemp);

		m_bSearching = TRUE;

		/* Create a background thread, and search using it... */
		HANDLE hThread = CreateThread(NULL,0,NSearchDialog::SearchThread,
			reinterpret_cast<LPVOID>(m_pSearch),0,NULL);
		CloseHandle(hThread);
	}
	else
	{
		m_bStopSearching=TRUE;

		if (m_pSearch)
		{
			m_pSearch->StopSearching();
		}
	}
}

void CSearchDialog::UpdateListViewHeader()
{
	HWND hHeader=ListView_GetHeader(m_hListView);
	HDITEM hdItem;

	// Remove the sort arrow from the column that was previously selected
	if (m_iPreviousSelectedColumn!=-1)
	{
		hdItem.mask=HDI_FORMAT;
		Header_GetItem(hHeader,m_iPreviousSelectedColumn,&hdItem);

		if (hdItem.fmt & HDF_SORTUP)
			hdItem.fmt&=~HDF_SORTUP;
		else if(hdItem.fmt & HDF_SORTDOWN)
			hdItem.fmt&=~HDF_SORTDOWN;

		Header_SetItem(hHeader,m_iPreviousSelectedColumn,&hdItem);
	}

	if (m_SortMode!=SORT_NONE)
	{
		int iColumn=0;
		for each (auto ci in m_sdps->m_Columns)
		{
			if (ci.SortMode==m_SortMode)
				break;

			iColumn++;
		}

		hdItem.mask=HDI_FORMAT;
		Header_GetItem(hHeader,iColumn,&hdItem);

		if (m_bSortAscending)
			hdItem.fmt|=HDF_SORTUP;
		else
			hdItem.fmt|=HDF_SORTDOWN;

		Header_SetItem(hHeader,iColumn,&hdItem);
		m_iPreviousSelectedColumn=iColumn;
	}
}

int CALLBACK NSearchDialog::SortResultsStub(LPARAM lParam1,LPARAM lParam2,LPARAM lParamSort)
{
	if (lParamSort)
	{
		CSearchDialog *psd=reinterpret_cast<CSearchDialog *>(lParamSort);
		return psd->SortResults(lParam1,lParam2);
	}
	else
		return 0;
}

int CALLBACK CSearchDialog::SortResults(LPARAM lParam1,LPARAM lParam2)
{
	int iRes=0;
	switch (m_SortMode)
	{
		case SORT_NAME:
			iRes=SortResultsByName(lParam1,lParam2);
			break;

		case SORT_TYPE:
			iRes=SortResultsByType(lParam1,lParam2);
			break;

		case SORT_PATH:
			iRes=SortResultsByPath(lParam1,lParam2);
			break;

		case SORT_DATE_MODIFIED:
			iRes=SortResultsByDateModified(lParam1,lParam2);
			break;
	}

	if (!m_bSortAscending)
		iRes=-iRes;

	return iRes;
}

int CALLBACK CSearchDialog::SortResultsByName(LPARAM lParam1,LPARAM lParam2)
{
	auto itr1 = m_SearchFilesMap.find(static_cast<int>(lParam1));
	auto itr2 = m_SearchFilesMap.find(static_cast<int>(lParam2));

	TCHAR szFilename1[MAX_PATH];
	TCHAR szFilename2[MAX_PATH];

	StringCchCopy(szFilename1,SIZEOF_ARRAY(szFilename1),itr1->second.FullFilename.c_str());
	StringCchCopy(szFilename2,SIZEOF_ARRAY(szFilename2),itr2->second.FullFilename.c_str());

	PathStripPath(szFilename1);
	PathStripPath(szFilename2);

	return StrCmpLogicalW(szFilename1,szFilename2);
}

int CALLBACK CSearchDialog::SortResultsByType(LPARAM lParam1,LPARAM lParam2)
{
	auto itr1 = m_SearchFilesMap.find(static_cast<int>(lParam1));
	auto itr2 = m_SearchFilesMap.find(static_cast<int>(lParam2));

	TCHAR szType1[MAX_PATH];
	TCHAR szType2[MAX_PATH];

	StringCchCopy(szType1,SIZEOF_ARRAY(szType1),itr1->second.Extension.c_str());
	StringCchCopy(szType2,SIZEOF_ARRAY(szType2),itr2->second.Extension.c_str());

	// Folders comes before files
	bool bType1IsFolder=(lstrcmp(szType1,SEARCH_TYPE_FOLDER)==0);
	bool bType2IsFolder=(lstrcmp(szType2,SEARCH_TYPE_FOLDER)==0);

	if (bType1IsFolder)  // In case Type2 is a folder too, just put Type1 first
		return -1;        // In case Type2 is not a folder, Type1 comes first being a folder 
	else if (bType2IsFolder)
		return 1;
	
	// In case Type1 and Type2 are both files
	if (szType1[0] && szType2[0])
		return StrCmpLogicalW(szType1,szType2);
	else if (szType1[0])
		return 1;
	else
		return -1;
}

int CALLBACK CSearchDialog::SortResultsByPath(LPARAM lParam1,LPARAM lParam2)
{
	auto itr1 = m_SearchFilesMap.find(static_cast<int>(lParam1));
	auto itr2 = m_SearchFilesMap.find(static_cast<int>(lParam2));

	TCHAR szPath1[MAX_PATH];
	TCHAR szPath2[MAX_PATH];

	StringCchCopy(szPath1,SIZEOF_ARRAY(szPath1),itr1->second.FullFilename.c_str());
	StringCchCopy(szPath2,SIZEOF_ARRAY(szPath2),itr2->second.FullFilename.c_str());

	PathRemoveFileSpec(szPath1);
	PathRemoveFileSpec(szPath2);

	return StrCmpLogicalW(szPath1,szPath2);
}

int CALLBACK CSearchDialog::SortResultsByDateModified(LPARAM lParam1,LPARAM lParam2)
{
	auto itr1 = m_SearchFilesMap.find(static_cast<int>(lParam1));
	auto itr2 = m_SearchFilesMap.find(static_cast<int>(lParam2));

	WIN32_FILE_ATTRIBUTE_DATA FileExtraData1=itr1->second.FileAttributeData;
	WIN32_FILE_ATTRIBUTE_DATA FileExtraData2=itr2->second.FileAttributeData;

	return CompareFileTime(&FileExtraData1.ftLastWriteTime,&FileExtraData2.ftLastWriteTime);
}

void CSearchDialog::AddMenuEntries(LPITEMIDLIST pidlParent,
	const std::list<LPITEMIDLIST> &pidlItemList,DWORD_PTR dwData,HMENU hMenu)
{
	LPITEMIDLIST pidlComplete = ILCombine(pidlParent,pidlItemList.front());
	SFGAOF ItemAttributes = SFGAO_FOLDER;
	GetItemAttributes(pidlComplete,&ItemAttributes);
	CoTaskMemFree(pidlComplete);

	TCHAR szTemp[64];

	if((ItemAttributes & SFGAO_FOLDER) == SFGAO_FOLDER)
	{
		LoadString(GetInstance(),IDS_SEARCH_OPEN_FOLDER_LOCATION,
			szTemp,SIZEOF_ARRAY(szTemp));
	}
	else
	{
		LoadString(GetInstance(),IDS_SEARCH_OPEN_FILE_LOCATION,
			szTemp,SIZEOF_ARRAY(szTemp));
	}

	MENUITEMINFO mii;
	mii.cbSize		= sizeof(MENUITEMINFO);
	mii.fMask		= MIIM_STRING|MIIM_ID;
	mii.wID			= MENU_ID_OPEN_FILE_LOCATION;
	mii.dwTypeData	= szTemp;
	InsertMenuItem(hMenu,1,TRUE,&mii);
}

BOOL CSearchDialog::HandleShellMenuItem(LPITEMIDLIST pidlParent,
	const std::list<LPITEMIDLIST> &pidlItemList,DWORD_PTR dwData,TCHAR *szCmd)
{
	if(StrCmpI(szCmd,_T("open")) == 0)
	{
		for each(auto pidlItem in pidlItemList)
		{
			LPITEMIDLIST pidlComplete=ILCombine(pidlParent,pidlItem);
			m_pexpp->OpenItem(pidlComplete,FALSE,FALSE);
			CoTaskMemFree(pidlComplete);
		}

		return TRUE;
	}

	return FALSE;
}

void CSearchDialog::HandleCustomMenuItem(LPITEMIDLIST pidlParent,
	const std::list<LPITEMIDLIST> &pidlItemList,int iCmd)
{
	switch(iCmd)
	{
	case MENU_ID_OPEN_FILE_LOCATION:
		{
			m_pexpp->BrowseFolder(pidlParent,SBSP_ABSOLUTE,TRUE,TRUE,FALSE);

			TCHAR szFilename[MAX_PATH];
			LPITEMIDLIST pidlComplete = ILCombine(pidlParent,pidlItemList.front());
			GetDisplayName(pidlComplete,szFilename,SHGDN_INFOLDER|SHGDN_FORPARSING);
			CoTaskMemFree(pidlComplete);

			m_pexpp->m_pActiveShellBrowser->SelectFiles(szFilename);
		}
		break;
	}
}

BOOL CSearchDialog::OnNotify(NMHDR *pnmhdr)
{
	switch(pnmhdr->code)
	{
		case NM_DBLCLK:
		{
			if (pnmhdr->hwndFrom==m_hListView)
			{
				int iSelected = ListView_GetNextItem(m_hListView,-1,LVNI_ALL|LVNI_SELECTED);

				if (iSelected != -1)
				{
					LVITEM lvItem;

					lvItem.mask		= LVIF_PARAM;
					lvItem.iItem	= iSelected;
					lvItem.iSubItem	= 0;

					BOOL bRet = ListView_GetItem(m_hListView,&lvItem);

					if(bRet)
					{
						auto itr = m_SearchFilesMap.find(static_cast<int>(lvItem.lParam));

						/* Item should always exist. */
						if (itr != m_SearchFilesMap.end())
						{
							LPITEMIDLIST pidlFull = NULL;

							HRESULT hr = GetIdlFromParsingName(itr->second.FullFilename.c_str(),&pidlFull);

							if(hr == S_OK)
							{
								m_pexpp->OpenItem(pidlFull,FALSE,FALSE);

								CoTaskMemFree(pidlFull);
							}
						}
					}
				}
			}
		}
		break;

		case NM_CLICK:
		{
			if(pnmhdr->hwndFrom == GetDlgItem(m_hDlg,IDC_LINK_STATUS))
			{
				PNMLINK pnmlink = reinterpret_cast<PNMLINK>(pnmhdr);

				ShellExecute(NULL,L"open",pnmlink->item.szUrl,
					NULL,NULL,SW_SHOW);
			}
		}
		break;

		case NM_RCLICK:
		{
			if (pnmhdr->hwndFrom==m_hListView)
			{
				OnListRClick();
			}
		}
		break;

		case LVN_COLUMNCLICK:
		{
			// A listview header has been clicked, so sort by that column
			NMLISTVIEW *pnmlv=reinterpret_cast<NMLISTVIEW *>(pnmhdr);

			/* If the column clicked matches the current sort mode,
			flip the sort direction, else switch to that sort mode. */
			if (m_sdps->m_Columns[pnmlv->iSubItem].SortMode==m_SortMode)
			{
				m_bSortAscending=!m_bSortAscending;
			}
			else
			{
				m_SortMode=m_sdps->m_Columns[pnmlv->iSubItem].SortMode;
				m_bSortAscending=true;
			}

			ListView_SortItems(m_hListView,NSearchDialog::SortResultsStub,(LPARAM)(this));
			UpdateListViewHeader();
		}
		break;

		case LVN_KEYDOWN:
		{
			NMLVKEYDOWN *lv_key=lv_key=(NMLVKEYDOWN*)pnmhdr;
			if (lv_key->wVKey=='A')
			{
				if ((GetKeyState(VK_CONTROL) & 0x80) && !(GetKeyState(VK_SHIFT) & 0x80))
				{
					NListView::SelectAllItems(m_hListView,true);
				}
				else if ((GetKeyState(VK_CONTROL) & 0x80) && (GetKeyState(VK_SHIFT) & 0x80))
				{
					NListView::SelectAllItems(m_hListView,false);
				}
			}
			else if (lv_key->wVKey==VK_DELETE)
			{
				if (ListView_GetSelectedCount(m_hListView)==1)
				{
					//TODO: delete selected file
					;
				}
			}
		}
		break;
	}

	return 0;
}

void CSearchDialog::OnPrivateMessage(UINT uMsg,WPARAM wParam,LPARAM lParam)
{
	switch(uMsg)
	{
		/* We won't actually process the item here. Instead, we'll
		add it onto the list of current items, which will be processed
		in batch. This is done to stop this message from blocking the
		main GUI (also see http://www.flounder.com/iocompletion.htm). */
		case NSearchDialog::WM_APP_SEARCHITEMFOUND:
		{
			m_AwaitingSearchItems.push_back(reinterpret_cast<LPITEMIDLIST>(wParam));

			if(m_bSetSearchTimer)
			{
				SetTimer(m_hDlg,SEARCH_PROCESSITEMS_TIMER_ID,SEARCH_PROCESSITEMS_TIMER_ELAPSED,NULL);
				m_bSetSearchTimer = FALSE;
			}
		}
		break;

		case NSearchDialog::WM_APP_SEARCHFINISHED:
		{
			TCHAR szStatus[512];

			if (!m_bStopSearching)
			{
				int iFoldersFound=LOWORD(lParam);
				int iFilesFound=HIWORD(lParam);

				TCHAR szTemp[128];
				LoadString(GetInstance(),IDS_SEARCH_FINISHED_MESSAGE,szTemp,SIZEOF_ARRAY(szTemp));
				StringCchPrintf(szStatus,SIZEOF_ARRAY(szStatus),szTemp,iFoldersFound,iFilesFound);
				SetDlgItemText(m_hDlg,IDC_STATIC_STATUS,szStatus);
			}
			else
			{
				TCHAR szTemp[128];
				LoadString(GetInstance(),IDS_SEARCH_CANCELLED_MESSAGE,szTemp,SIZEOF_ARRAY(szTemp));
				SetDlgItemText(m_hDlg,IDC_STATIC_STATUS,szTemp);

				if (m_bExit)
					DestroyWindow(m_hDlg);
			}

			if (m_pSearch)
			{
				m_pSearch->Release();
				m_pSearch=NULL;

				m_bSearching=FALSE;
				m_bStopSearching=FALSE;
				SetDlgItemText(m_hDlg,IDSEARCH,m_szSearchButton);
			}
		}
		break;

		case NSearchDialog::WM_APP_SEARCHCHANGEDDIRECTORY:
		{
			TCHAR szStatus[512];
			TCHAR *pszDirectory = NULL;

			pszDirectory = reinterpret_cast<TCHAR *>(wParam);

			TCHAR szTemp[64];
			LoadString(GetInstance(),IDS_SEARCHING,
				szTemp,SIZEOF_ARRAY(szTemp));
			StringCchPrintf(szStatus,SIZEOF_ARRAY(szStatus),szTemp,
				pszDirectory);
			SetDlgItemText(m_hDlg,IDC_STATIC_STATUS,szStatus);
		}
		break;

		case NSearchDialog::WM_APP_REGULAREXPRESSIONINVALID:
		{
			/* The link/status controls are in the same position, and
			have the same size. If one of the controls is showing text,
			the other should not be visible. */
			ShowWindow(GetDlgItem(m_hDlg,IDC_LINK_STATUS),SW_SHOW);
			ShowWindow(GetDlgItem(m_hDlg,IDC_STATIC_STATUS),SW_HIDE);

			/* The regular expression passed to the search
			thread was invalid. Show the user an error message. */
			TCHAR szTemp[128];
			LoadString(GetInstance(),IDS_SEARCH_REGULAR_EXPRESSION_INVALID,
				szTemp,SIZEOF_ARRAY(szTemp));
			SetDlgItemText(m_hDlg,IDC_LINK_STATUS,szTemp);

			assert(m_pSearch != NULL);

			m_pSearch->Release();
			m_pSearch = NULL;

			m_bSearching = FALSE;
			m_bStopSearching = FALSE;
			SetDlgItemText(m_hDlg,IDSEARCH,m_szSearchButton);
		}
		break;
	}
}

BOOL CSearchDialog::OnTimer(int iTimerID)
{
	if (iTimerID!=SEARCH_PROCESSITEMS_TIMER_ID)
		return 1;

	int nListViewItems=ListView_GetItemCount(m_hListView);

	int nItems=min(static_cast<int>(m_AwaitingSearchItems.size()),SEARCH_MAX_ITEMS_BATCH_PROCESS);

	auto itr=m_AwaitingSearchItems.begin();

	int i=0;
	while (i<nItems)
	{
		TCHAR szFullFileName[MAX_PATH];
		TCHAR szDirectory[MAX_PATH];
		TCHAR szFileName[MAX_PATH];
		LVITEM lvItem;
		SHFILEINFO shfi;
		int iIndex;

		LPITEMIDLIST pidl = *itr;

		GetDisplayName(pidl,szDirectory,SHGDN_FORPARSING);
		PathRemoveFileSpec(szDirectory);

		GetDisplayName(pidl,szFullFileName,SHGDN_FORPARSING);
		GetDisplayName(pidl,szFileName,SHGDN_INFOLDER|SHGDN_FORPARSING);

		SHGetFileInfo((LPCWSTR)pidl,0,&shfi,sizeof(shfi),SHGFI_PIDL|SHGFI_SYSICONINDEX);

		SearchedFileInfo_t sfi;

		// Filename
		lvItem.mask		= LVIF_IMAGE|LVIF_TEXT|LVIF_PARAM;
		lvItem.pszText	= szFileName;
		lvItem.iItem	= nListViewItems + i;
		lvItem.iSubItem	= 0;
		lvItem.iImage	= shfi.iIcon;
		lvItem.lParam	= m_iInternalIndex;
		iIndex = ListView_InsertItem(m_hListView,&lvItem);

		sfi.FullFilename=szFullFileName;

		// Type
		if (PathIsDirectory(szFullFileName))
		{
			sfi.Extension=SEARCH_TYPE_FOLDER;
		}
		else
		{
			TCHAR *pszType=PathFindExtension(szFileName);
			
			if (pszType[0])
			{
				sfi.Extension=&pszType[1];
			}
			else
			{
				sfi.Extension=EMPTY_STRING;
			}
		}
		ListView_SetItemText(m_hListView,iIndex,1,(TCHAR*)sfi.Extension.c_str());

		// Path
		ListView_SetItemText(m_hListView,iIndex,2,szDirectory);

		// Date modified
		WIN32_FILE_ATTRIBUTE_DATA FileExtraData;
		TCHAR szFileDateModified[MAX_PATH];

		if (GetFileAttributesEx(szFullFileName, GetFileExInfoStandard, &FileExtraData))
		{
			CreateFileTimeString(&FileExtraData.ftLastWriteTime,
					szFileDateModified, SIZEOF_ARRAY(szFileDateModified));
			ListView_SetItemText(m_hListView,iIndex,3,szFileDateModified);
		}
		else
		{
			ListView_SetItemText(m_hListView,iIndex,3,EMPTY_STRING);
		}
		sfi.FileAttributeData=FileExtraData;

		m_SearchFilesMap.insert(std::unordered_map<int,SearchedFileInfo_t>::value_type(m_iInternalIndex,sfi));
		m_iInternalIndex++;

		itr = m_AwaitingSearchItems.erase(itr);
		i++;

		CoTaskMemFree(pidl);
	}

	m_bSetSearchTimer=TRUE;
	return 0;
}

BOOL CSearchDialog::OnClose()
{
	if (m_bSearching)
	{
		m_bExit=TRUE;
		m_bStopSearching=TRUE;
	}
	else
		DestroyWindow(m_hDlg);

	m_bShowingModelessDialog=FALSE;
	return 0;
}

BOOL CSearchDialog::OnNcDestroy()
{
	delete this;

	return 0;
}

DWORD WINAPI NSearchDialog::SearchThread(LPVOID pParam)
{
	assert(pParam != NULL);

	CSearch *pSearch = reinterpret_cast<CSearch *>(pParam);
	pSearch->StartSearching();

	return 0;
}

CSearch::CSearch(HWND hDlg,TCHAR *szBaseDirectory,
	TCHAR *szPattern,DWORD dwAttributes,BOOL bUseRegularExpressions,
	BOOL bCaseInsensitive,BOOL bSearchSubFolders, BOOL bUseStarFilenamePattern)
{
	m_hDlg = hDlg;
	m_dwAttributes = dwAttributes;
	m_bUseRegularExpressions = bUseRegularExpressions;
	m_bCaseInsensitive = bCaseInsensitive;
	m_bSearchSubFolders = bSearchSubFolders;
	m_bUseStarFilenamePattern = bUseStarFilenamePattern;

	StringCchCopy(m_szBaseDirectory,SIZEOF_ARRAY(m_szBaseDirectory),
		szBaseDirectory);
	StringCchCopy(m_szSearchPattern,SIZEOF_ARRAY(m_szSearchPattern),
		szPattern);

	InitializeCriticalSection(&m_csStop);
	m_bStopSearching = FALSE;
}

CSearch::~CSearch()
{
	DeleteCriticalSection(&m_csStop);
}

void CSearch::StartSearching()
{
	m_iFoldersFound = 0;
	m_iFilesFound = 0;

	if (lstrcmp(m_szSearchPattern,EMPTY_STRING)!=0 && m_bUseRegularExpressions)
	{
		try
		{
			if(m_bCaseInsensitive)
			{
				m_rxPattern.assign(m_szSearchPattern,std::regex_constants::icase);
			}
			else
			{
				m_rxPattern.assign(m_szSearchPattern);
			}
		}
		catch(std::exception)
		{
			SendMessage(m_hDlg,NSearchDialog::WM_APP_REGULAREXPRESSIONINVALID,
				0,0);

			return;
		}
	}

	/* Handles search in multiple folders. If the directory path contains '|', 
	split the path into multiple subpaths.
	For example "C:\|D:\" would search both the C:\ and the D:\ folders */
	BOOL bMultipleFolders = FALSE;

	for(int i = 0; i < lstrlen(m_szBaseDirectory); i++)
	{
		if(m_szBaseDirectory[i] == '|')
		{
			bMultipleFolders = TRUE;
			break;
		}
	}

	if (!bMultipleFolders)
	{
		SearchDirectory(m_szBaseDirectory);
	}
	else
	{
		TCHAR szFolderPattern[MAX_PATH*2];
		TCHAR *szSinglePattern = NULL;
		TCHAR *szSearchPattern = NULL;
		TCHAR *szRemainingPattern = NULL;

		StringCchCopy(szFolderPattern,SIZEOF_ARRAY(szFolderPattern),m_szBaseDirectory);

		szSinglePattern = wcstok_s(szFolderPattern,_T("|"),&szRemainingPattern);
		
		PathRemoveBlanks(szSinglePattern);

		while(szSinglePattern != NULL)
		{
			SearchDirectory(szSinglePattern);

			szSearchPattern = szRemainingPattern;
			szSinglePattern = wcstok_s(szSearchPattern,_T("|"),&szRemainingPattern);
			PathRemoveBlanks(szSinglePattern);
		}
	}

	SendMessage(m_hDlg,NSearchDialog::WM_APP_SEARCHFINISHED,0,
							MAKELPARAM(m_iFoldersFound,m_iFilesFound));

	Release();
}

void CSearch::SearchDirectory(const TCHAR *szDirectory)
{
	SendMessage(m_hDlg,NSearchDialog::WM_APP_SEARCHCHANGEDDIRECTORY,
		reinterpret_cast<WPARAM>(szDirectory),0);

	std::list<std::wstring> SubFolderList;

	SearchDirectoryInternal(szDirectory,&SubFolderList);

	bool bStop=false;
	EnterCriticalSection(&m_csStop);
	if (m_bStopSearching)
		bStop=true;
	LeaveCriticalSection(&m_csStop);

	if (bStop)
		return;

	if(m_bSearchSubFolders)
	{
		for each(auto strSubFolder in SubFolderList)
		{
			SearchDirectory(strSubFolder.c_str());
		}
	}
}

/* Can't recurse, as it would overflow the stack. */
void CSearch::SearchDirectoryInternal(const TCHAR *szSearchDirectory,
																			std::list<std::wstring> *pSubFolderList)
{
	if (!szSearchDirectory || !pSubFolderList)
		return;

	TCHAR szSearchTerm[MAX_PATH];
	PathCombine(szSearchTerm,szSearchDirectory,_T("*"));
	WIN32_FIND_DATA wfd;
	HANDLE hFindFile=FindFirstFile(szSearchTerm,&wfd);
	if (hFindFile!=INVALID_HANDLE_VALUE)
	{
		bool bStop=false;
		while (FindNextFile(hFindFile,&wfd) && !bStop)
		{
			if (lstrcmpi(wfd.cFileName,_T("."))!=0 && lstrcmpi(wfd.cFileName,_T(".."))!=0)
			{
				bool bMatchFileName=false;
				bool bMatchAttributes=false;

				if (lstrcmp(m_szSearchPattern,EMPTY_STRING)!=0)
				{
					if (m_bUseRegularExpressions)
					{
						if(std::tr1::regex_match(wfd.cFileName,m_rxPattern))
							bMatchFileName=true;
					}
					else
					{
						if(CheckWildcardMatch(m_szSearchPattern,wfd.cFileName,!m_bCaseInsensitive))
							bMatchFileName=true;
					}
				}
				else
				{
					/* No filename constraint, so all filenames match. */
					bMatchFileName=true;
				}

				if (m_dwAttributes)
				{
					if ((wfd.dwFileAttributes & m_dwAttributes)==m_dwAttributes)
						bMatchAttributes=true;
				}
				else
				{
					bMatchAttributes=true;
				}

				bool bItemMatch=bMatchFileName && bMatchAttributes;

				if (bItemMatch)
				{
					if ((wfd.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)==FILE_ATTRIBUTE_DIRECTORY)
						m_iFoldersFound++;
					else
						m_iFilesFound++;

					TCHAR szFullFileName[MAX_PATH];
					PathCombine(szFullFileName,szSearchDirectory,wfd.cFileName);
					LPITEMIDLIST pidl;
					GetIdlFromParsingName(szFullFileName,&pidl);
					PostMessage(m_hDlg,NSearchDialog::WM_APP_SEARCHITEMFOUND,
											reinterpret_cast<WPARAM>(ILClone(pidl)),0);
					CoTaskMemFree(pidl);
				}

				if ((wfd.dwFileAttributes&FILE_ATTRIBUTE_DIRECTORY)==FILE_ATTRIBUTE_DIRECTORY)
				{
					TCHAR szSubFolder[MAX_PATH];
					PathCombine(szSubFolder,szSearchDirectory,wfd.cFileName);
					pSubFolderList->push_back(szSubFolder);
				}
			}

			EnterCriticalSection(&m_csStop);
			if (m_bStopSearching)
				bStop=true;
			LeaveCriticalSection(&m_csStop);
		}
		FindClose(hFindFile);
	}
}

void CSearch::StopSearching()
{
	EnterCriticalSection(&m_csStop);
	m_bStopSearching=TRUE;
	LeaveCriticalSection(&m_csStop);
}

void CSearchDialog::SaveState()
{
	m_sdps->SaveDialogPosition(m_hDlg);

	m_sdps->m_bCaseInsensitive=IsDlgButtonChecked(m_hDlg,IDC_CHECK_CASEINSENSITIVE)==BST_CHECKED;
	m_sdps->m_bUseRegularExpressions=IsDlgButtonChecked(m_hDlg,IDC_CHECK_USEREGULAREXPRESSIONS)==BST_CHECKED;
	m_sdps->m_bSearchSubFolders=IsDlgButtonChecked(m_hDlg,IDC_CHECK_SEARCHSUBFOLDERS)==BST_CHECKED;
	m_sdps->m_bUseStarFilenamePattern=IsDlgButtonChecked(m_hDlg,IDC_CHECK_USE_STAR_FILENAME_PATTERN)==BST_CHECKED;

	m_sdps->m_bDirectory=(IsDlgButtonChecked(m_hDlg,IDC_CHECK_DIRECTORY)==BST_CHECKED);
	m_sdps->m_bHidden   =(IsDlgButtonChecked(m_hDlg,IDC_CHECK_HIDDEN)==BST_CHECKED);
	m_sdps->m_bReadOnly =(IsDlgButtonChecked(m_hDlg,IDC_CHECK_READONLY)==BST_CHECKED);
	m_sdps->m_bSystem   =(IsDlgButtonChecked(m_hDlg,IDC_CHECK_SYSTEM)==BST_CHECKED);

	for (int i=0; i<m_sdps->m_Columns.size(); i++)
		m_sdps->m_Columns[i].iWidth=ListView_GetColumnWidth(m_hListView,i);

	m_sdps->m_bStateSaved=TRUE;
}

void CSearchDialog::OnListRClick()
{
	int iSelected = ListView_GetNextItem(m_hListView,-1,LVNI_ALL|LVNI_SELECTED);

	if(iSelected != -1)
	{
		LVITEM lvItem;
		lvItem.mask		= LVIF_PARAM;
		lvItem.iItem	= iSelected;
		lvItem.iSubItem	= 0;
		BOOL bRet = ListView_GetItem(m_hListView,&lvItem);

		if(bRet)
		{
			auto itr = m_SearchFilesMap.find(static_cast<int>(lvItem.lParam));
			
			if (itr != m_SearchFilesMap.end())
			{
				LPITEMIDLIST pidlFull = NULL;

				HRESULT hr = GetIdlFromParsingName(itr->second.FullFilename.c_str(),&pidlFull);

				if(hr == S_OK)
				{
					LPITEMIDLIST pidlDirectory = ILClone(pidlFull);
					ILRemoveLastID(pidlDirectory);

					std::list<LPITEMIDLIST> pidlList;
					int iItem = -1;
					while ((iItem=ListView_GetNextItem(m_hListView,iItem,LVNI_SELECTED)) != -1)
					{
						auto itr=m_SearchFilesMap.find(iItem);
			
						if (itr!=m_SearchFilesMap.end())
						{
							GetIdlFromParsingName(itr->second.FullFilename.c_str(),&pidlFull);
							pidlList.push_back(ILFindLastID(pidlFull));
						}
					}

					CFileContextMenuManager fcmm(m_hDlg,pidlDirectory,pidlList);

					DWORD dwCursorPos=GetMessagePos();

					POINT ptCursor;
					ptCursor.x=GET_X_LPARAM(dwCursorPos);
					ptCursor.y=GET_Y_LPARAM(dwCursorPos);

					fcmm.ShowMenu(this,MIN_SHELL_MENU_ID,MAX_SHELL_MENU_ID,&ptCursor,NULL,FALSE,GetKeyState(VK_SHIFT) & 0x80);

					CoTaskMemFree(pidlDirectory);
					CoTaskMemFree(pidlFull);
				}
			}
		}
	} 
}

CSearchDialogPersistentSettings::CSearchDialogPersistentSettings() : CDialogSettings(SETTINGS_KEY)
{
	m_bSearchSubFolders=TRUE;
	m_bUseRegularExpressions=FALSE;
	m_bCaseInsensitive=FALSE;
	m_bUseStarFilenamePattern=FALSE;
	m_bDirectory=FALSE;
	m_bHidden=FALSE;
	m_bReadOnly=FALSE;
	m_bSystem=FALSE;

	ColumnInfo_t ci;
	ci.SortMode=SORT_NAME;
	ci.uStringID=IDS_SEARCH_COLUMN_NAME;
	ci.iWidth=-1;
	m_Columns.push_back(ci);

	ci.SortMode=SORT_TYPE;
	ci.uStringID=IDS_SEARCH_COLUMN_TYPE;
	ci.iWidth=-1;
	m_Columns.push_back(ci);

	ci.SortMode=SORT_PATH;
	ci.uStringID=IDS_SEARCH_COLUMN_PATH;
	ci.iWidth=-1;
	m_Columns.push_back(ci);

	ci.SortMode=SORT_DATE_MODIFIED;
	ci.uStringID=IDS_SEARCH_COLUMN_DATE_MODIFIED;
	ci.iWidth=-1;
	m_Columns.push_back(ci);
}

CSearchDialogPersistentSettings::~CSearchDialogPersistentSettings()
{
	
}

CSearchDialogPersistentSettings& CSearchDialogPersistentSettings::GetInstance()
{
	static CSearchDialogPersistentSettings sdps;
	return sdps;
}

void CSearchDialogPersistentSettings::SaveExtraRegistrySettings(HKEY hKey)
{
	NRegistrySettings::SaveDwordToRegistry(hKey,REG_SEARCH_COLUMN_WIDTH_0,m_Columns[0].iWidth);
	NRegistrySettings::SaveDwordToRegistry(hKey,REG_SEARCH_COLUMN_WIDTH_1,m_Columns[1].iWidth);
	NRegistrySettings::SaveDwordToRegistry(hKey,REG_SEARCH_COLUMN_WIDTH_2,m_Columns[2].iWidth);
	NRegistrySettings::SaveDwordToRegistry(hKey,REG_SEARCH_COLUMN_WIDTH_3,m_Columns[3].iWidth);
	NRegistrySettings::SaveDwordToRegistry(hKey,REG_SEARCH_SUB_FOLDERS,m_bSearchSubFolders);
	NRegistrySettings::SaveDwordToRegistry(hKey,REG_SEARCH_USE_REGEX,m_bUseRegularExpressions);
	NRegistrySettings::SaveDwordToRegistry(hKey,REG_SEARCH_CASE_INSENSITIVE,m_bCaseInsensitive);
	NRegistrySettings::SaveDwordToRegistry(hKey,REG_SEARCH_USESTARTFILENAME,m_bUseStarFilenamePattern);
	NRegistrySettings::SaveDwordToRegistry(hKey,REG_SEARCH_ATTR_DIRECTORY,m_bDirectory);
	NRegistrySettings::SaveDwordToRegistry(hKey,REG_SEARCH_ATTR_HIDDEN,m_bHidden);
	NRegistrySettings::SaveDwordToRegistry(hKey,REG_SEARCH_ATTR_READONLY,m_bReadOnly);
	NRegistrySettings::SaveDwordToRegistry(hKey,REG_SEARCH_ATTR_SYSTEM,m_bSystem);
	NRegistrySettings::SaveStringListToRegistry(hKey, REG_SEARCH_DIRECTORY_KEY,
						REG_SEARCH_DIRECTORY_ENTRY, m_SearchDirectories);
	NRegistrySettings::SaveStringListToRegistry(hKey, REG_SEARCH_FILENAME_KEY,
						REG_SEARCH_FILENAME_ENTRY, m_SearchPatterns);
}

void CSearchDialogPersistentSettings::LoadExtraRegistrySettings(HKEY hKey)
{
	NRegistrySettings::ReadDwordFromRegistry(hKey,REG_SEARCH_COLUMN_WIDTH_0,(LPDWORD)(&m_Columns[0].iWidth));
	NRegistrySettings::ReadDwordFromRegistry(hKey,REG_SEARCH_COLUMN_WIDTH_1,(LPDWORD)(&m_Columns[1].iWidth));
	NRegistrySettings::ReadDwordFromRegistry(hKey,REG_SEARCH_COLUMN_WIDTH_2,(LPDWORD)(&m_Columns[2].iWidth));
	NRegistrySettings::ReadDwordFromRegistry(hKey,REG_SEARCH_COLUMN_WIDTH_3,(LPDWORD)(&m_Columns[3].iWidth));
	NRegistrySettings::ReadDwordFromRegistry(hKey,REG_SEARCH_SUB_FOLDERS,(LPDWORD)(&m_bSearchSubFolders));
	NRegistrySettings::ReadDwordFromRegistry(hKey,REG_SEARCH_USE_REGEX,(LPDWORD)(&m_bUseRegularExpressions));
	NRegistrySettings::ReadDwordFromRegistry(hKey,REG_SEARCH_CASE_INSENSITIVE,(LPDWORD)(&m_bCaseInsensitive));
	NRegistrySettings::ReadDwordFromRegistry(hKey,REG_SEARCH_USESTARTFILENAME,(LPDWORD)(&m_bUseStarFilenamePattern));
	NRegistrySettings::ReadDwordFromRegistry(hKey,REG_SEARCH_ATTR_DIRECTORY,(LPDWORD)(&m_bDirectory));
	NRegistrySettings::ReadDwordFromRegistry(hKey,REG_SEARCH_ATTR_HIDDEN,(LPDWORD)(&m_bHidden));
	NRegistrySettings::ReadDwordFromRegistry(hKey,REG_SEARCH_ATTR_READONLY,(LPDWORD)(&m_bReadOnly));
	NRegistrySettings::ReadDwordFromRegistry(hKey,REG_SEARCH_ATTR_SYSTEM,(LPDWORD)(&m_bSystem));
	NRegistrySettings::ReadStringListFromRegistry(hKey,REG_SEARCH_DIRECTORY_KEY,REG_SEARCH_DIRECTORY_ENTRY,m_SearchDirectories);
	NRegistrySettings::ReadStringListFromRegistry(hKey,REG_SEARCH_FILENAME_KEY,REG_SEARCH_FILENAME_ENTRY,m_SearchPatterns);
}

void CSearchDialogPersistentSettings::SaveExtraXMLSettings(
	MSXML2::IXMLDOMDocument *pXMLDom,MSXML2::IXMLDOMElement *pParentNode)
{
	NXMLSettings::AddAttributeToNode(pXMLDom,pParentNode,REG_SEARCH_COLUMN_WIDTH_0,NXMLSettings::EncodeIntValue(m_Columns[0].iWidth));
	NXMLSettings::AddAttributeToNode(pXMLDom,pParentNode,REG_SEARCH_COLUMN_WIDTH_1,NXMLSettings::EncodeIntValue(m_Columns[1].iWidth));
	NXMLSettings::AddAttributeToNode(pXMLDom,pParentNode,REG_SEARCH_COLUMN_WIDTH_2,NXMLSettings::EncodeIntValue(m_Columns[2].iWidth));
	NXMLSettings::AddAttributeToNode(pXMLDom,pParentNode,REG_SEARCH_COLUMN_WIDTH_3,NXMLSettings::EncodeIntValue(m_Columns[3].iWidth));
	NXMLSettings::AddAttributeToNode(pXMLDom,pParentNode,REG_SEARCH_SUB_FOLDERS,NXMLSettings::EncodeBoolValue(m_bSearchSubFolders));
	NXMLSettings::AddAttributeToNode(pXMLDom,pParentNode,REG_SEARCH_USE_REGEX,NXMLSettings::EncodeBoolValue(m_bUseRegularExpressions));
	NXMLSettings::AddAttributeToNode(pXMLDom,pParentNode,REG_SEARCH_CASE_INSENSITIVE,NXMLSettings::EncodeBoolValue(m_bCaseInsensitive));
	NXMLSettings::AddAttributeToNode(pXMLDom,pParentNode,REG_SEARCH_USESTARTFILENAME,NXMLSettings::EncodeBoolValue(m_bUseStarFilenamePattern));
	NXMLSettings::AddAttributeToNode(pXMLDom,pParentNode,REG_SEARCH_ATTR_DIRECTORY,NXMLSettings::EncodeBoolValue(m_bDirectory));
	NXMLSettings::AddAttributeToNode(pXMLDom,pParentNode,REG_SEARCH_ATTR_HIDDEN,NXMLSettings::EncodeBoolValue(m_bHidden));
	NXMLSettings::AddAttributeToNode(pXMLDom,pParentNode,REG_SEARCH_ATTR_READONLY,NXMLSettings::EncodeBoolValue(m_bReadOnly));
	NXMLSettings::AddAttributeToNode(pXMLDom,pParentNode,REG_SEARCH_ATTR_SYSTEM,NXMLSettings::EncodeBoolValue(m_bSystem));
	NXMLSettings::AddStringListToNode(pXMLDom,pParentNode,REG_SEARCH_DIRECTORY_KEY,
						REG_SEARCH_DIRECTORY_ENTRY,m_SearchDirectories,false);
	NXMLSettings::AddStringListToNode(pXMLDom,pParentNode,REG_SEARCH_FILENAME_KEY,
						REG_SEARCH_FILENAME_ENTRY,m_SearchPatterns,true);
}

void CSearchDialogPersistentSettings::DecodeExtraXMLSettings(BSTR bstrName,BSTR bstrValue)
{
	if (lstrcmpi(bstrName,REG_SEARCH_COLUMN_WIDTH_0) == 0)
	{
		m_Columns[0].iWidth=NXMLSettings::DecodeIntValue(bstrValue);
	}
	else if (lstrcmpi(bstrName,REG_SEARCH_COLUMN_WIDTH_1) == 0)
	{
		m_Columns[1].iWidth=NXMLSettings::DecodeIntValue(bstrValue);
	}
	else if (lstrcmpi(bstrName,REG_SEARCH_COLUMN_WIDTH_2) == 0)
	{
		m_Columns[2].iWidth=NXMLSettings::DecodeIntValue(bstrValue);
	}
	else if (lstrcmpi(bstrName,REG_SEARCH_COLUMN_WIDTH_3) == 0)
	{
		m_Columns[3].iWidth=NXMLSettings::DecodeIntValue(bstrValue);
	}
	else if (lstrcmpi(bstrName,REG_SEARCH_SUB_FOLDERS) == 0)
	{
		m_bSearchSubFolders=NXMLSettings::DecodeBoolValue(bstrValue);
	}
	else if (lstrcmpi(bstrName,REG_SEARCH_USE_REGEX) == 0)
	{
		m_bUseRegularExpressions=NXMLSettings::DecodeBoolValue(bstrValue);
	}
	else if (lstrcmpi(bstrName,REG_SEARCH_CASE_INSENSITIVE) == 0)
	{
		m_bCaseInsensitive=NXMLSettings::DecodeBoolValue(bstrValue);
	}
	else if (lstrcmpi(bstrName,REG_SEARCH_USESTARTFILENAME) == 0)
	{
		m_bUseStarFilenamePattern=NXMLSettings::DecodeBoolValue(bstrValue);
	}
	else if (lstrcmpi(bstrName,REG_SEARCH_ATTR_DIRECTORY) == 0)
	{
		m_bDirectory=NXMLSettings::DecodeBoolValue(bstrValue);
	}
	else if (lstrcmpi(bstrName,REG_SEARCH_ATTR_HIDDEN) == 0)
	{
		m_bHidden=NXMLSettings::DecodeBoolValue(bstrValue);
	}
	else if (lstrcmpi(bstrName,REG_SEARCH_ATTR_READONLY) == 0)
	{
		m_bReadOnly=NXMLSettings::DecodeBoolValue(bstrValue);
	}
	else if (lstrcmpi(bstrName,REG_SEARCH_ATTR_SYSTEM) == 0)
	{
		m_bSystem=NXMLSettings::DecodeBoolValue(bstrValue);
	}
	else if (CheckWildcardMatch(REG_SEARCH_DIRECTORY_PATTERN,bstrName,true))
	{
		m_SearchDirectories.push_back(bstrValue);
	}
	else if (CheckWildcardMatch(REG_SEARCH_FILENAME_PATTERN,bstrName,true))
	{
		m_SearchPatterns.push_back(bstrValue);
	}
}

void CSearchDialogPersistentSettings::LoadChildrenXMLSettings(MSXML2::IXMLDOMNode *pNode)
{
	BSTR bNodeName;
	pNode->get_nodeName(&bNodeName);
	if (lstrcmpi(bNodeName,REG_SEARCH_DIRECTORY_KEY)==0 ||
	    lstrcmpi(bNodeName,REG_SEARCH_FILENAME_KEY)==0)
	{
		DecodeNodeAttributes(pNode);
	}
}

