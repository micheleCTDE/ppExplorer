#include "stdafx.h"
#include "../Helper/Helper.h"
#include "../Helper/ListViewHelper.h"
#include "../Helper/Macros.h"
#include "../Helper/RegistrySettings.h"
#include "../Helper/XMLSettings.h"
#include "FilterDialog.h"
#include "++Explorer.h"

#define REG_FILTER_PATTERN_KEY		_T("Patterns")
#define REG_FILTER_PATTERN_ENTRY	_T("Pattern_")
#define REG_FILTER_PATTERN				_T("Pattern_*")


const TCHAR CFilterDialogPersistentSettings::SETTINGS_KEY[] = _T("Filter");

CFilterDialog::CFilterDialog(HINSTANCE hInstance,int iResource,HWND hParent,Explorerplusplus *pexpp,ESelectMode mode) :
														 CBaseDialog(hInstance,iResource,hParent,true)
{
	m_SelectMode=mode;
	m_pexpp=pexpp;
	m_pfdps=&CFilterDialogPersistentSettings::GetInstance();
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

	HWND hComboBox=GetDlgItem(m_hDlg,IDC_FILTER_COMBOBOX);
	SetFocus(hComboBox);
	for each(auto strFilter in m_pfdps->m_FilterList)
		SendMessage(hComboBox,CB_ADDSTRING,static_cast<WPARAM>(-1),(LPARAM)(strFilter.c_str()));

	ComboBox_SetCurSel(hComboBox,0);
	SendMessage(hComboBox,CB_SETEDITSEL,0,MAKELPARAM(0,-1));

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
	if (m_pexpp->m_pActiveShellBrowser->m_bFilterUseStarFilenamePattern)
		CheckDlgButton(m_hDlg,IDC_FILTERS_USE_STAR_FILENAME_PATTERN,BST_CHECKED);

	m_pfdps->RestoreDialogPosition(m_hDlg,true);
	return 0;
}

void CFilterDialog::GetResizableControlInformation(CBaseDialog::DialogSizeConstraint &dsc,
	std::list<CResizableDialog::Control_t> &ControlList)
{
	dsc = CBaseDialog::DIALOG_SIZE_CONSTRAINT_X;

	CResizableDialog::Control_t Control;

	Control.iID = IDC_FILTER_COMBOBOX;
	Control.Type = CResizableDialog::TYPE_RESIZE;
	Control.Constraint = CResizableDialog::CONSTRAINT_X;
	ControlList.push_back(Control);

	Control.iID = IDC_FILTER_CLEAR_HISTORY;
	Control.Type = CResizableDialog::TYPE_MOVE;
	Control.Constraint = CResizableDialog::CONSTRAINT_X;
	ControlList.push_back(Control);

	Control.iID = IDOK;
	Control.Type = CResizableDialog::TYPE_MOVE;
	Control.Constraint = CResizableDialog::CONSTRAINT_NONE;
	ControlList.push_back(Control);

	Control.iID = IDCANCEL;
	Control.Type = CResizableDialog::TYPE_MOVE;
	Control.Constraint = CResizableDialog::CONSTRAINT_NONE;
	ControlList.push_back(Control);

	Control.iID = IDC_GRIPPER;
	Control.Type = CResizableDialog::TYPE_MOVE;
	Control.Constraint = CResizableDialog::CONSTRAINT_NONE;
	ControlList.push_back(Control);
}

BOOL CFilterDialog::OnCommand(WPARAM wParam,LPARAM lParam)
{
	switch(LOWORD(wParam))
	{
	case IDC_FILTER_CLEAR_HISTORY:
		{
			if (MessageBox(m_hDlg, _T("Are you sure you want\nto delete all history entries?"),
				NExplorerplusplus::WINDOW_NAME, MB_ICONQUESTION|MB_YESNO)==IDYES)
			{
				m_pfdps->m_FilterList.clear();

				HWND hComboBoxEx = GetDlgItem(m_hDlg,IDC_FILTER_COMBOBOX);
				int nRes = static_cast<int>(SendMessage(hComboBoxEx,CBEM_DELETEITEM,0,0));

				while (nRes != CB_ERR && nRes>0)
				{
					nRes = static_cast<int>(SendMessage(hComboBoxEx,CBEM_DELETEITEM,0,0));
				}
			}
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
	DestroyIcon(m_hDialogIcon);
	DestroyIcon(m_hDelHistoryIcon);
	return 0;
}

void CFilterDialog::OnOk()
{
	TCHAR szPattern[512];

	GetDlgItemText(m_hDlg,IDC_FILTER_COMBOBOX,szPattern,SIZEOF_ARRAY(szPattern));

	if (lstrcmp(szPattern,EMPTY_STRING)!=0)
	{
		// Save the pattern. If it is already in the list, move the pattern to the first position
		if (m_pfdps->m_FilterList.empty() || lstrcmp(szPattern,m_pfdps->m_FilterList.begin()->c_str())!=0)
		{
			// Search against old entries
			if (!m_pfdps->m_FilterList.empty())
			{
				std::list<std::wstring>::iterator itr;
				
				for (itr = m_pfdps->m_FilterList.begin();
				     itr != m_pfdps->m_FilterList.end(); itr++)
				{
					if (lstrcmp(szPattern,itr->c_str()) == 0)
					{
						// Remove old entry, since it will be pushed back at the beginning
						m_pfdps->m_FilterList.erase(itr);
						break;
					}
				}
			}
			
			// Save
			m_pfdps->m_FilterList.push_front(szPattern);
		}

		switch (m_SelectMode)
		{
			case SM_FILTER:
				// MICHELE : to be reviewed to handle wildselect as well
				m_pexpp->m_pActiveShellBrowser->m_bFilterCaseSensitive=IsDlgButtonChecked(m_hDlg,IDC_FILTERS_CASESENSITIVE)==BST_CHECKED;
				m_pexpp->m_pActiveShellBrowser->m_bFilterUseRegex=IsDlgButtonChecked(m_hDlg,IDC_FILTERS_USEREGEX)==BST_CHECKED;
				m_pexpp->m_pActiveShellBrowser->m_bFilterUseStarFilenamePattern=
																										IsDlgButtonChecked(m_hDlg,IDC_FILTERS_USE_STAR_FILENAME_PATTERN)==BST_CHECKED;

				m_pexpp->m_pActiveShellBrowser->SetFilterPattern(szPattern);
				m_pexpp->m_pActiveShellBrowser->ApplyFilter(TRUE);
				// Needed. Otherwise after applying a new filter on an already filtered folder, the file details are not shown
				m_pexpp->RefreshTab(m_pexpp->m_iCurrTabId); 
				break;

			case SM_SELECT:
			case SM_DESELECT:
				HWND hListView=m_pexpp->m_hActiveListView;
				int nItems=ListView_GetItemCount(hListView);
				for (int i=0; i<nItems; i++)
				{
					TCHAR szFilename[MAX_PATH];
					m_pexpp->m_pActiveShellBrowser->QueryDisplayName(i,SIZEOF_ARRAY(szFilename),szFilename);
					if (CheckWildcardMatch(szPattern,szFilename,false,false))
					{
						if (m_SelectMode==SM_SELECT)
							NListView::SelectItem(hListView,i,true);
						else
							NListView::SelectItem(hListView,i,false); // Deselect
					}
				}
				break;
		}
	}

	EndDialog(m_hDlg,1);
}

void CFilterDialog::SaveState()
{
	m_pfdps->SaveDialogPosition(m_hDlg);
	m_pfdps->m_bStateSaved=TRUE;
}

CFilterDialogPersistentSettings::CFilterDialogPersistentSettings() :
CDialogSettings(SETTINGS_KEY)
{
}

CFilterDialogPersistentSettings::~CFilterDialogPersistentSettings()
{
}

CFilterDialogPersistentSettings& CFilterDialogPersistentSettings::GetInstance()
{
	static CFilterDialogPersistentSettings sfadps;
	return sfadps;
}

void CFilterDialogPersistentSettings::SaveExtraRegistrySettings(HKEY hKey)
{
	NRegistrySettings::SaveStringListToRegistry(hKey, REG_FILTER_PATTERN_KEY,
						REG_FILTER_PATTERN_ENTRY, m_FilterList);
}

void CFilterDialogPersistentSettings::LoadExtraRegistrySettings(HKEY hKey)
{
	NRegistrySettings::ReadStringListFromRegistry(hKey,REG_FILTER_PATTERN_KEY,REG_FILTER_PATTERN_ENTRY,m_FilterList);
}

void CFilterDialogPersistentSettings::SaveExtraXMLSettings(MSXML2::IXMLDOMDocument *pXMLDom,MSXML2::IXMLDOMElement *pParentNode)
{
	NXMLSettings::AddStringListToNode(pXMLDom,pParentNode,REG_FILTER_PATTERN_KEY,REG_FILTER_PATTERN_ENTRY,m_FilterList);
	NXMLSettings::AddWhiteSpaceToNode(pXMLDom,_T("\n\t\t"),pParentNode);
}

void CFilterDialogPersistentSettings::DecodeExtraXMLSettings(BSTR bstrName,BSTR bstrValue)
{
	if (CheckWildcardMatch(REG_FILTER_PATTERN,bstrName,true,false))
		m_FilterList.push_back(bstrValue);
}

void CFilterDialogPersistentSettings::LoadChildrenXMLSettings(MSXML2::IXMLDOMNode *pNode)
{
	BSTR bNodeName;
	pNode->get_nodeName(&bNodeName);

	if (lstrcmpi(bNodeName,REG_FILTER_PATTERN_KEY) == 0)
	{
		DecodeNodeAttributes(pNode);
	}
}
