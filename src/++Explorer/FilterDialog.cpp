#include "stdafx.h"
#include <regex>
#include "../Helper/Helper.h"
#include "../Helper/ListViewHelper.h"
#include "../Helper/Macros.h"
#include "../Helper/RegistrySettings.h"
#include "FilterDialog.h"
#include "++Explorer.h"

#define REG_FILTER_SETTINGS_KEY		_T("Filter")
#define REG_FILTER_PATTERN_KEY		_T("Patterns")
#define REG_FILTER_PATTERN_ENTRY	_T("Pattern_")
#define REG_FILTER_PATTERN				_T("Pattern_*")


CFilterDialog& CFilterDialog::GetClassInstance()
{
	static CFilterDialog theInstance;
	return theInstance;
}

CFilterDialog& CFilterDialog::GetClassInstance(HINSTANCE hInstance,int iResource,HWND hParent,Explorerplusplus *pexpp,ESelectMode mode)
{
	CFilterDialog& fd=CFilterDialog::GetClassInstance();
	fd.InitDialogParameters(hInstance,iResource,hParent,true);
	fd.m_SelectMode=mode;
	fd.m_pexpp=pexpp;
	fd.m_ACBPattern.CancelGUIParameters();
	return fd;
}

CFilterDialog::CFilterDialog() : CDialogSettings(REG_FILTER_SETTINGS_KEY)
{
}

CFilterDialog::~CFilterDialog()
{
}

BOOL CFilterDialog::OnInitDialog()
{
	HIMAGELIST himl=ImageList_Create(16,16,ILC_COLOR32|ILC_MASK,0,48);
	HBITMAP hBitmap=LoadBitmap(GetModuleHandle(0),MAKEINTRESOURCE(IDB_SHELLIMAGES));
	ImageList_Add(himl,hBitmap,NULL);

	m_hDialogIcon=ImageList_GetIcon(himl,SHELLIMAGES_FILTER,ILD_NORMAL);
	SetClassLongPtr(m_hDlg,GCLP_HICONSM,(LONG_PTR)(m_hDialogIcon));
	m_hDelHistoryIcon=ImageList_GetIcon(himl,SHELLIMAGES_DELETE,ILD_NORMAL);
	SendMessage(GetDlgItem(m_hDlg,IDC_FILTER_CLEAR_HISTORY),BM_SETIMAGE,IMAGE_ICON,(LPARAM)(m_hDelHistoryIcon));

	DeleteObject(hBitmap);
	ImageList_Destroy(himl);

	m_ACBPattern.InitGUIParameters(m_hDlg,IDC_FILTER_COMBOBOX);
	m_ACBPattern.SetFocusOnControl();

	switch (m_SelectMode)
	{
		case SM_FILTER:
			SetWindowText(m_hDlg,_T("Filter"));
			break;

		case SM_SELECT:
			SetWindowText(m_hDlg,_T("Select"));
			break;

		case SM_DESELECT:
			SetWindowText(m_hDlg,_T("Deselect"));
			break;
	}
	
	if (m_pexpp->m_pActiveShellBrowser->m_bFilterCaseSensitive)
		CheckDlgButton(m_hDlg,IDC_FILTERS_CASESENSITIVE,BST_CHECKED);
	if (m_pexpp->m_pActiveShellBrowser->m_bFilterUseRegex)
		CheckDlgButton(m_hDlg,IDC_FILTERS_USEREGEX,BST_CHECKED);
	if (m_pexpp->m_pActiveShellBrowser->m_bFilterUseStarPattern)
		CheckDlgButton(m_hDlg,IDC_FILTERS_USESTARPATTERN,BST_CHECKED);

  m_iDlgConstraint=RBIT_DLG_Y;
	AddResizableControl(CResizableControl(IDC_FILTER_COMBOBOX,RBIT_RESIZE|RBIT_RX));
	AddResizableControl(CResizableControl(IDC_FILTER_CLEAR_HISTORY,RBIT_MOVE|RBIT_MX));
	AddResizableControl(CResizableControl(IDOK,RBIT_MOVE|RBIT_MX|RBIT_MY));
	AddResizableControl(CResizableControl(IDCANCEL,RBIT_MOVE|RBIT_MX|RBIT_MY));
	AddResizableControl(CResizableControl(IDC_GRIPPER,RBIT_MOVE|RBIT_MX|RBIT_MY));
	RestoreDialogPosition(m_hDlg,true);
	return 0;
}

BOOL CFilterDialog::OnCommand(WPARAM wParam,LPARAM lParam)
{
	switch (LOWORD(wParam))
	{
		case IDC_FILTER_CLEAR_HISTORY:
			if (!CtrlIsPressed())
			{
				if (MessageBox(m_hDlg,_T("Are you sure you want\nto delete all history?"),PPE_PROGRAM_NAME,MB_ICONQUESTION|MB_YESNO)==IDYES)
					m_ACBPattern.DeleteHistory();
			}
			else
			{
				TCHAR szItem[MAX_PATH*2];
				m_ACBPattern.GetEditText(szItem,SIZEOF_ARRAY(szItem));
				m_ACBPattern.DeleteItem(szItem);
			}
		break;

		case IDOK:
			OnOk();
		break;

		case IDCANCEL:
			EndDialog(m_hDlg,0);
		break;
	}

	return 0;
}

BOOL CFilterDialog::OnDestroy()
{
	m_ACBPattern.CancelGUIParameters();
	DestroyIcon(m_hDialogIcon);
	DestroyIcon(m_hDelHistoryIcon);
	return 0;
}

void CFilterDialog::OnOk()
{
	bool bCaseSensitive=GetDlgButtonStatus(m_hDlg,IDC_FILTERS_CASESENSITIVE);
	bool bUseRegex=GetDlgButtonStatus(m_hDlg,IDC_FILTERS_USEREGEX);
	bool bUseStarPattern=GetDlgButtonStatus(m_hDlg,IDC_FILTERS_USESTARPATTERN);

	TCHAR szPattern[MAX_PATH*2];
	m_ACBPattern.GetEditText(szPattern,SIZEOF_ARRAY(szPattern));
	PathRemoveBlanks(szPattern);
	if (lstrcmp(szPattern,EMPTY_STRING)==0)
	{
		EndDialog(m_hDlg,1);
		return;
	}

	auto ShowInvalidPattern=[this]()
	{
		MessageBox(m_hDlg,_T("Invalid regular expression."),PPE_PROGRAM_NAME,MB_ICONERROR|MB_OK);
		m_ACBPattern.SetFocusOnControl();
	};

	if (m_SelectMode==SM_FILTER)
	{
		CShellBrowser *pShellBrowser=m_pexpp->m_pActiveShellBrowser;

		// Remember the current settings, so they can be restored if the new pattern is invalid
		bool bPrevCaseSensitive=pShellBrowser->m_bFilterCaseSensitive;
		bool bPrevUseRegex=pShellBrowser->m_bFilterUseRegex;
		bool bPrevUseStarPattern=pShellBrowser->m_bFilterUseStarPattern;

		pShellBrowser->m_bFilterCaseSensitive=bCaseSensitive;
		pShellBrowser->m_bFilterUseRegex=bUseRegex;
		pShellBrowser->m_bFilterUseStarPattern=bUseStarPattern;

		if (!pShellBrowser->SetFilterPattern(szPattern))
		{
			pShellBrowser->m_bFilterCaseSensitive=bPrevCaseSensitive;
			pShellBrowser->m_bFilterUseRegex=bPrevUseRegex;
			pShellBrowser->m_bFilterUseStarPattern=bPrevUseStarPattern;
			ShowInvalidPattern();
			return;
		}

		m_ACBPattern.AddItem(szPattern,0,true);  // Save the pattern
		pShellBrowser->ApplyFilter(true);
		// Needed. Otherwise after applying a new filter on an already filtered folder, the file details are not shown
		m_pexpp->RefreshTab(m_pexpp->m_iCurrTabId);
	}
	else
	{
		// Select/Deselect only evaluate the pattern for this operation. They must not change the active filter.
		std::wregex rxPattern;
		if (bUseRegex)
		{
			try
			{
				if (bCaseSensitive)
					rxPattern.assign(szPattern);
				else
					rxPattern.assign(szPattern,std::regex_constants::icase);
			}
			catch (const std::regex_error &)
			{
				ShowInvalidPattern();
				return;
			}
		}

		m_ACBPattern.AddItem(szPattern,0,true);  // Save the pattern

		HWND hListView=m_pexpp->m_hActiveListView;
		SendMessage(hListView,WM_SETREDRAW,FALSE,0);
		m_pexpp->m_bSelectingItems=true;
		int nItems=ListView_GetItemCount(hListView);
		TCHAR szFilename[MAX_PATH];
		for (int i=0; i<nItems; i++)
		{
			m_pexpp->m_pActiveShellBrowser->QueryDisplayName(i,SIZEOF_ARRAY(szFilename),szFilename);
			bool bMatch;
			if (bUseRegex)
			{
				// "Use *...* pattern" ticked: match anywhere in the name. Unticked: match the whole name.
				try
				{
					if (bUseStarPattern)
						bMatch=std::regex_search(szFilename,rxPattern);
					else
						bMatch=std::regex_match(szFilename,rxPattern);
				}
				catch (const std::regex_error &)
				{
					bMatch=false;
				}
			}
			else
				bMatch=CheckWildcardMatch(szPattern,szFilename,bCaseSensitive,bUseStarPattern);

			if (bMatch)
			{
				if (m_SelectMode==SM_SELECT)
					NListView::SelectItem(hListView,i,true);
				else
					NListView::SelectItem(hListView,i,false); // Deselect
			}
		}
		m_pexpp->m_bSelectingItems=false;
		SendMessage(hListView,WM_SETREDRAW,TRUE,0);
		m_pexpp->UpdateWindowStates();
		SetFocus(hListView);
	}

	EndDialog(m_hDlg,1);
}

void CFilterDialog::SaveState()
{
	SaveDialogPosition(m_hDlg);
	m_bStateSaved=TRUE;
}

void CFilterDialog::SaveExtraRegistrySettings(HKEY hKey)
{
	m_ACBPattern.Save(hKey,REG_FILTER_PATTERN_KEY,REG_FILTER_PATTERN_ENTRY);
}

void CFilterDialog::LoadExtraRegistrySettings(HKEY hKey)
{
	m_ACBPattern.Load(hKey,REG_FILTER_PATTERN_KEY,REG_FILTER_PATTERN_ENTRY);
}