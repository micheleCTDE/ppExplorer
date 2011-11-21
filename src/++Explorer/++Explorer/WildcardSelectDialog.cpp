/******************************************************************
 *
 * Project: ++Explorer
 * File: WildcardSelectDialog.cpp
 * License: GPL - See COPYING in the top level directory
 *
 * Allows items to be selected/deselected based
 * on a wildcard filter.
 *
 * Written by David Erceg
 * www.explorerplusplus.com
 *
 *****************************************************************/

#include "stdafx.h"
#include "WildcardSelectDialog.h"
#include "../Helper/Helper.h"
#include "../Helper/XMLSettings.h"
#include "../Helper/Macros.h"
#include "../Helper/ListViewHelper.h"
#include "++Explorer.h"
#include "++Explorer_internal.h"

#define REG_WILDCARD_PATTERN_KEY	_T("Patterns")
#define REG_WILDCARD_PATTERN_ENTRY	_T("Pattern_")
#define REG_WILDCARD_PATTERN		_T("Pattern_*")


const TCHAR CWildcardSelectDialogPersistentSettings::SETTINGS_KEY[] = _T("WildcardSelect");

CWildcardSelectDialog::CWildcardSelectDialog(HINSTANCE hInstance,int iResource,HWND hParent,BOOL bSelect,Explorerplusplus *pexpp) :
CBaseDialog(hInstance,iResource,hParent,true)
{
	m_bSelect = bSelect;
	m_pexpp = pexpp;

	m_pwsdps = &CWildcardSelectDialogPersistentSettings::GetInstance();
}

CWildcardSelectDialog::~CWildcardSelectDialog()
{
	DestroyIcon(m_hDelHistoryIcon);
}

BOOL CWildcardSelectDialog::OnInitDialog()
{
	m_hDialogIcon = LoadIcon(GetModuleHandle(0),MAKEINTRESOURCE(IDI_MAIN_SMALL));
	SetClassLongPtr(m_hDlg,GCLP_HICONSM,reinterpret_cast<LONG_PTR>(m_hDialogIcon));

	HWND hComboBox = GetDlgItem(m_hDlg,IDC_SELECTGROUP_COMBOBOX);

	HIMAGELIST himl = ImageList_Create(16,16,ILC_COLOR32|ILC_MASK,0,48);
	HBITMAP hBitmap = LoadBitmap(GetModuleHandle(0),MAKEINTRESOURCE(IDB_SHELLIMAGES));
	ImageList_Add(himl,hBitmap,NULL);

	m_hDelHistoryIcon = ImageList_GetIcon(himl,SHELLIMAGES_DELETE,ILD_NORMAL);

	SendMessage(GetDlgItem(m_hDlg,IDC_WILDCARD_CLEAR_HISTORY),BM_SETIMAGE,
		IMAGE_ICON,reinterpret_cast<LPARAM>(m_hDelHistoryIcon));

	DeleteObject(hBitmap);
	ImageList_Destroy(himl);

	for each(auto strPattern in m_pwsdps->m_PatternList)
	{
		ComboBox_InsertString(hComboBox,-1,strPattern.c_str());
	}

	if (!m_pwsdps->m_PatternList.empty())
	{
		ComboBox_SetText(hComboBox,m_pwsdps->m_PatternList.front().c_str());
	}

	if(!m_bSelect)
	{
		TCHAR szTemp[64];
		LoadString(GetInstance(),IDS_WILDCARDDESELECTION,
			szTemp,SIZEOF_ARRAY(szTemp));
		SetWindowText(m_hDlg,szTemp);
	}

	SetFocus(hComboBox);

	m_pwsdps->RestoreDialogPosition(m_hDlg,true);

	return 0;
}

void CWildcardSelectDialog::GetResizableControlInformation(CBaseDialog::DialogSizeConstraint &dsc,
	std::list<CResizableDialog::Control_t> &ControlList)
{
	dsc = CBaseDialog::DIALOG_SIZE_CONSTRAINT_X;

	CResizableDialog::Control_t Control;

	Control.iID = IDC_SELECTGROUP_COMBOBOX;
	Control.Type = CResizableDialog::TYPE_RESIZE;
	Control.Constraint = CResizableDialog::CONSTRAINT_X;
	ControlList.push_back(Control);

	Control.iID = IDC_WILDCARD_CLEAR_HISTORY;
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

BOOL CWildcardSelectDialog::OnCommand(WPARAM wParam,LPARAM lParam)
{
	switch(LOWORD(wParam))
	{
	case IDC_WILDCARD_CLEAR_HISTORY:
		{
			if (MessageBox(m_hDlg, _T("Are you sure you want\nto delete all history entries?"),
				NExplorerplusplus::WINDOW_NAME, MB_ICONQUESTION|MB_YESNO)==IDYES)
			{
				m_pwsdps->m_PatternList.clear();

				HWND hComboBoxEx = GetDlgItem(m_hDlg,IDC_SELECTGROUP_COMBOBOX);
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
		OnCancel();
		break;
	}

	return 0;
}

void CWildcardSelectDialog::OnOk()
{
	TCHAR szPattern[512];

	GetDlgItemText(m_hDlg,IDC_SELECTGROUP_COMBOBOX,szPattern,SIZEOF_ARRAY(szPattern));

	if(lstrcmp(szPattern,EMPTY_STRING) != 0)
	{
		/* Save the pattern. If it is already in the list, move the pattern
		   to the first position */
		if (m_pwsdps->m_PatternList.empty() ||
			lstrcmp(szPattern,m_pwsdps->m_PatternList.begin()->c_str()) != 0)
		{
			// Search against old entries
			if (!m_pwsdps->m_PatternList.empty())
			{
				std::list<std::wstring>::iterator itr;
				
				for (itr = m_pwsdps->m_PatternList.begin();
				     itr != m_pwsdps->m_PatternList.end(); itr++)
				{
					if (lstrcmp(szPattern,itr->c_str()) == 0)
					{
						// Remove old entry, since it will be pushed back at the beginning
						m_pwsdps->m_PatternList.erase(itr);
						break;
					}
				}
			}
			
			// Save
			m_pwsdps->m_PatternList.push_front(szPattern);
		}

		HWND hListView=m_pexpp->m_hActiveListView;
		int nItems=ListView_GetItemCount(hListView);

		for (int i=0; i<nItems; i++)
		{
			TCHAR szFilename[MAX_PATH];
			m_pexpp->m_pActiveShellBrowser->QueryDisplayName(i,SIZEOF_ARRAY(szFilename),szFilename);

			if (CheckWildcardMatch(szPattern,szFilename,false)==1)
				NListView::SelectItem(hListView,i,m_bSelect);
		}
	}

	EndDialog(m_hDlg,1);
}

void CWildcardSelectDialog::OnCancel()
{
	EndDialog(m_hDlg,0);
}

BOOL CWildcardSelectDialog::OnClose()
{
	EndDialog(m_hDlg,0);
	return 0;
}

BOOL CWildcardSelectDialog::OnDestroy()
{
	DestroyIcon(m_hDialogIcon);
	return 0;
}

void CWildcardSelectDialog::SaveState()
{
	m_pwsdps->SaveDialogPosition(m_hDlg);
	m_pwsdps->m_bStateSaved = TRUE;
}

CWildcardSelectDialogPersistentSettings::CWildcardSelectDialogPersistentSettings() :
CDialogSettings(SETTINGS_KEY)
{
}

CWildcardSelectDialogPersistentSettings::~CWildcardSelectDialogPersistentSettings()
{
	
}

CWildcardSelectDialogPersistentSettings& CWildcardSelectDialogPersistentSettings::GetInstance()
{
	static CWildcardSelectDialogPersistentSettings wsdps;
	return wsdps;
}

void CWildcardSelectDialogPersistentSettings::SaveExtraRegistrySettings(HKEY hKey)
{
	NRegistrySettings::SaveStringListToRegistry(hKey, REG_WILDCARD_PATTERN_KEY,
					REG_WILDCARD_PATTERN_ENTRY, m_PatternList);
}

void CWildcardSelectDialogPersistentSettings::LoadExtraRegistrySettings(HKEY hKey)
{
	NRegistrySettings::ReadStringListFromRegistry(hKey,REG_WILDCARD_PATTERN_KEY,REG_WILDCARD_PATTERN_ENTRY,m_PatternList);
}

void CWildcardSelectDialogPersistentSettings::SaveExtraXMLSettings(
	MSXML2::IXMLDOMDocument *pXMLDom,MSXML2::IXMLDOMElement *pParentNode)
{
	NXMLSettings::AddStringListToNode(pXMLDom,pParentNode, REG_WILDCARD_PATTERN_KEY,
					REG_WILDCARD_PATTERN_ENTRY, m_PatternList,true);
}

void CWildcardSelectDialogPersistentSettings::DecodeExtraXMLSettings(BSTR bstrName,BSTR bstrValue)
{
	if (CheckWildcardMatch(REG_WILDCARD_PATTERN,bstrName,true))
		m_PatternList.push_back(bstrValue);
}

void CWildcardSelectDialogPersistentSettings::LoadChildrenXMLSettings(MSXML2::IXMLDOMNode *pNode)
{
	BSTR bNodeName;
	pNode->get_nodeName(&bNodeName);

	if (lstrcmpi(bNodeName,REG_WILDCARD_PATTERN_KEY) == 0)
	{
		DecodeNodeAttributes(pNode);
	}
}

