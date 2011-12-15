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


const TCHAR CFilterDialog::SETTINGS_KEY[] = _T("Filter");

CFilterDialog& CFilterDialog::GetClassInstance()
{
	static CFilterDialog theInstance;
	return theInstance;
}

CFilterDialog& CFilterDialog::GetClassInstance(HINSTANCE hInstance,int iResource,HWND hParent,Explorerplusplus *pexpp,ESelectMode mode)
{
	CFilterDialog& fd=CFilterDialog::GetClassInstance();
	fd.InitDialogParameters(hInstance,iResource,hParent,pexpp);
	fd.m_SelectMode=mode;
	return fd;
}

CFilterDialog::CFilterDialog() : CDialogSettings(SETTINGS_KEY)
{
	m_SelectMode=SM_FILTER;
	m_pexpp=NULL;
}

CFilterDialog::~CFilterDialog()
{
}

void CFilterDialog::InitDialogParameters(HINSTANCE hInstance,int iResource,HWND hParent,Explorerplusplus *pexpp)
{
	CBaseDialog::InitDialogParameters(hInstance,iResource,hParent,true);
	m_pexpp=pexpp;
	m_ACBPattern.CancelGUIParameters();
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
	m_ACBPattern.SetSelectedItem(0);
	m_ACBPattern.SetEditTextFromHistory(0);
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

	RestoreDialogPosition(m_hDlg,true);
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
			if (!(GetKeyState(VK_CONTROL) & 0x80))
			{
				if (MessageBox(m_hDlg,_T("Are you sure you want\nto delete all history?"),NExplorerplusplus::WINDOW_NAME,MB_ICONQUESTION|MB_YESNO)==IDYES)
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
	m_pexpp->m_pActiveShellBrowser->m_bFilterCaseSensitive=IsDlgButtonChecked(m_hDlg,IDC_FILTERS_CASESENSITIVE)==BST_CHECKED;
	m_pexpp->m_pActiveShellBrowser->m_bFilterUseRegex=IsDlgButtonChecked(m_hDlg,IDC_FILTERS_USEREGEX)==BST_CHECKED;
	m_pexpp->m_pActiveShellBrowser->m_bFilterUseStarPattern=IsDlgButtonChecked(m_hDlg,IDC_FILTERS_USESTARPATTERN)==BST_CHECKED;

	TCHAR szPattern[MAX_PATH*2];
	m_ACBPattern.GetEditText(szPattern,SIZEOF_ARRAY(szPattern));
	PathRemoveBlanks(szPattern);
	if (lstrcmp(szPattern,EMPTY_STRING)!=0)
	{
		// Save the directory pattern. If it is already in the list, move it to the first position
		m_ACBPattern.AddItem(szPattern,0);
		m_ACBPattern.SetSelectedItem(0);

		if (m_pexpp->m_pActiveShellBrowser->SetFilterPattern(szPattern))
		{
			switch (m_SelectMode)
			{
				case SM_FILTER:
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
						if (m_pexpp->m_pActiveShellBrowser->FilenameMatchPattern(szFilename)) 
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
	m_ACBPattern.SaveToRegistry(hKey,REG_FILTER_PATTERN_KEY,REG_FILTER_PATTERN_ENTRY);
}

void CFilterDialog::LoadExtraRegistrySettings(HKEY hKey)
{
	m_ACBPattern.LoadFromRegistry(hKey,REG_FILTER_PATTERN_KEY,REG_FILTER_PATTERN_ENTRY);
}

void CFilterDialog::SaveExtraXMLSettings(MSXML2::IXMLDOMDocument *pXMLDom,MSXML2::IXMLDOMElement *pParentNode)
{
	m_ACBPattern.SaveToXML(pXMLDom,pParentNode,REG_FILTER_PATTERN_KEY,REG_FILTER_PATTERN_ENTRY);
}

void CFilterDialog::DecodeExtraXMLSettings(BSTR bstrName,BSTR bstrValue)
{
	if (CheckWildcardMatch(REG_FILTER_PATTERN,bstrName,true,false))
		m_ACBPattern.AddItemOnlyToHistory(bstrValue);
}

void CFilterDialog::LoadChildrenXMLSettings(MSXML2::IXMLDOMNode *pNode)
{
	BSTR bNodeName;
	pNode->get_nodeName(&bNodeName);
	if (lstrcmpi(bNodeName,REG_FILTER_PATTERN_KEY)==0)
		DecodeNodeAttributes(pNode);
}
