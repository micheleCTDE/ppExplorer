/******************************************************************
 *
 * Project: ++Explorer
 * File: ColorRuleDialog.cpp
 * License: GPL - See COPYING in the top level directory
 *
 * Handles the new/edit color rule dialog.
 *
 *****************************************************************/

// NOTA: heaader inclusion da rovedere
#include "stdafx.h"
#include "++Explorer_internal.h"    
#include "ColorRuleDialog.h"
#include "../Helper/Helper.h"
#include "../Helper/Macros.h"
#include "../Helper/XMLSettings.h"


static LRESULT CALLBACK FgColorProcStub(HWND hwnd,UINT uMsg,WPARAM wParam,LPARAM lParam,
																						UINT_PTR uIdSubclass,DWORD_PTR dwRefData);
//static LRESULT CALLBACK BgColorProcStub(HWND hwnd,UINT uMsg,WPARAM wParam,LPARAM lParam,
//																						UINT_PTR uIdSubclass,DWORD_PTR dwRefData);

const TCHAR CColorRuleDialogPersistentSettings::SETTINGS_KEY[] = _T("ColorRules");

CColorRuleDialog::CColorRuleDialog(HINSTANCE hInstance,int iResource,HWND hParent,
																	 ColorRule_t *pColorRule,BOOL bEdit) :
CBaseDialog(hInstance,iResource,hParent,false)
{
	m_pColorRule=pColorRule;
	m_bEdit=bEdit;
	m_pcrdps=&CColorRuleDialogPersistentSettings::GetInstance();
}

CColorRuleDialog::~CColorRuleDialog()
{
}

BOOL CColorRuleDialog::OnInitDialog()
{
	if (m_bEdit)
	{
		SetWindowText(m_hDlg,_T("Edit Color Rule"));
		SetDlgItemText(m_hDlg,IDC_EDIT_DESCRIPTION,m_pColorRule->strDescription.c_str());
		SetDlgItemText(m_hDlg,IDC_EDIT_FILENAMEPATTERN,m_pColorRule->strFilterPattern.c_str());
		m_FgColor=m_pColorRule->fgColor;
		m_BgColor=m_pColorRule->bgColor;

		if (m_pColorRule->dwFilterAttributes & FILE_ATTRIBUTE_COMPRESSED)
			CheckDlgButton(m_hDlg,IDC_CHECK_COMPRESSED,BST_CHECKED);
		if (m_pColorRule->dwFilterAttributes & FILE_ATTRIBUTE_ENCRYPTED)
			CheckDlgButton(m_hDlg,IDC_CHECK_ENCRYPTED,BST_CHECKED);
		if (m_pColorRule->dwFilterAttributes & FILE_ATTRIBUTE_ARCHIVE)
			CheckDlgButton(m_hDlg,IDC_CHECK_ARCHIVE,BST_CHECKED);
		if (m_pColorRule->dwFilterAttributes & FILE_ATTRIBUTE_HIDDEN)
			CheckDlgButton(m_hDlg,IDC_CHECK_HIDDEN,BST_CHECKED);
		if (m_pColorRule->dwFilterAttributes & FILE_ATTRIBUTE_NOT_CONTENT_INDEXED)
			CheckDlgButton(m_hDlg,IDC_CHECK_INDEXED,BST_CHECKED);
		if (m_pColorRule->dwFilterAttributes & FILE_ATTRIBUTE_READONLY)
			CheckDlgButton(m_hDlg,IDC_CHECK_READONLY,BST_CHECKED);
		if (m_pColorRule->dwFilterAttributes & FILE_ATTRIBUTE_SYSTEM)
			CheckDlgButton(m_hDlg,IDC_CHECK_SYSTEM,BST_CHECKED);
		if (m_pColorRule->dwFilterAttributes & FILE_ATTRIBUTE_DIRECTORY)
			CheckDlgButton(m_hDlg,IDC_CHECK_DIRECTORY,BST_CHECKED);
	}
	else
	{
		m_FgColor=m_pcrdps->m_FgInitColor;
		m_BgColor=m_pcrdps->m_BgInitColor;
	}

	HWND hFgColorCtrl=GetDlgItem(m_hDlg,IDC_NCR_FG_COLOR);
	HWND hBgColorCtrl=GetDlgItem(m_hDlg,IDC_NCR_BG_COLOR);
	SetWindowSubclass(hFgColorCtrl,FgColorProcStub,0,(DWORD_PTR)(this));
	SetWindowSubclass(hBgColorCtrl,FgColorProcStub,0,(DWORD_PTR)(this));
	SendMessage(GetDlgItem(m_hDlg,IDC_EDIT_DESCRIPTION),EM_SETSEL,0,-1);
	SetFocus(GetDlgItem(m_hDlg,IDC_EDIT_DESCRIPTION));
	m_pcrdps->RestoreDialogPosition(m_hDlg,false);
	return 0;
}

BOOL CColorRuleDialog::OnCommand(WPARAM wParam,LPARAM lParam)
{
	if (HIWORD(wParam)!=0)
	{
		switch (HIWORD(wParam))
		{
			case STN_DBLCLK:
				if (LOWORD(wParam)==IDC_NCR_FG_COLOR)
					OnChangeColor(true);
				else
					OnChangeColor(false);
				break;
		}
	}
	else
	{
		switch (LOWORD(wParam))
		{
			case IDC_NCR_CHANGE_FG_COLOR:
				OnChangeColor(true);
				break;

			case IDC_NCR_CHANGE_BG_COLOR:
				OnChangeColor(false);
				break;

			case IDOK:
				OnOk();
				break;

			case IDCANCEL:
				OnCancel();
				break;
		}
	}

	return 0;
}

void CColorRuleDialog::OnOk()
{
	GetWindowString(GetDlgItem(m_hDlg,IDC_EDIT_DESCRIPTION),m_pColorRule->strDescription);
	GetWindowString(GetDlgItem(m_hDlg,IDC_EDIT_FILENAMEPATTERN),m_pColorRule->strFilterPattern);
	m_pColorRule->fgColor=m_FgColor;
	m_pColorRule->bgColor=m_BgColor;

	m_pColorRule->dwFilterAttributes=0;
	if(IsDlgButtonChecked(m_hDlg,IDC_CHECK_COMPRESSED)==BST_CHECKED)
		m_pColorRule->dwFilterAttributes|=FILE_ATTRIBUTE_COMPRESSED;
	if(IsDlgButtonChecked(m_hDlg,IDC_CHECK_ENCRYPTED)==BST_CHECKED)
		m_pColorRule->dwFilterAttributes|=FILE_ATTRIBUTE_ENCRYPTED;
	if(IsDlgButtonChecked(m_hDlg,IDC_CHECK_ARCHIVE)==BST_CHECKED)
		m_pColorRule->dwFilterAttributes|=FILE_ATTRIBUTE_ARCHIVE;
	if(IsDlgButtonChecked(m_hDlg,IDC_CHECK_HIDDEN)==BST_CHECKED)
		m_pColorRule->dwFilterAttributes|=FILE_ATTRIBUTE_HIDDEN;
	if(IsDlgButtonChecked(m_hDlg,IDC_CHECK_READONLY)==BST_CHECKED)
		m_pColorRule->dwFilterAttributes|=FILE_ATTRIBUTE_READONLY;
	if(IsDlgButtonChecked(m_hDlg,IDC_CHECK_SYSTEM)==BST_CHECKED)
		m_pColorRule->dwFilterAttributes|=FILE_ATTRIBUTE_SYSTEM;
	if(IsDlgButtonChecked(m_hDlg,IDC_CHECK_DIRECTORY)==BST_CHECKED)
		m_pColorRule->dwFilterAttributes|=FILE_ATTRIBUTE_DIRECTORY;

	EndDialog(m_hDlg,1);
}

void CColorRuleDialog::OnCancel()
{
	EndDialog(m_hDlg,0);
}

BOOL CColorRuleDialog::OnClose()
{
	EndDialog(m_hDlg,0);
	return 0;
}

void CColorRuleDialog::SaveState()
{
	m_pcrdps->SaveDialogPosition(m_hDlg);

	m_pcrdps->m_bStateSaved = TRUE;
}

void CColorRuleDialog::OnChangeColor(bool bFgColor)
{
	CHOOSECOLOR cc;
	cc.lStructSize=sizeof(cc);
	cc.hwndOwner=m_hDlg;
	cc.lpCustColors=m_pcrdps->m_cfCustomColors;
	cc.Flags=CC_RGBINIT;
	if (bFgColor)
		cc.rgbResult=m_FgColor;
	else
		cc.rgbResult=m_BgColor;

	if (ChooseColor(&cc))
	{
		if (bFgColor)
		{
			m_FgColor=cc.rgbResult;
			if (!m_bEdit)
				m_pcrdps->m_FgInitColor=cc.rgbResult;
			InvalidateRect(GetDlgItem(m_hDlg,IDC_NCR_FG_COLOR),NULL,TRUE);
		}
		else
		{
			m_BgColor=cc.rgbResult;
			if (!m_bEdit)
				m_pcrdps->m_BgInitColor=cc.rgbResult;
			InvalidateRect(GetDlgItem(m_hDlg,IDC_NCR_BG_COLOR),NULL,TRUE);
		}
	}
}

LRESULT CALLBACK FgColorProcStub(HWND hwnd,UINT uMsg,WPARAM wParam,LPARAM lParam,
																		 UINT_PTR uIdSubclass,DWORD_PTR dwRefData)
{
	CColorRuleDialog *pcrd=(CColorRuleDialog*)(dwRefData);
	return pcrd->FgColorProc(hwnd,uMsg,wParam,lParam);
}

LRESULT CALLBACK CColorRuleDialog::FgColorProc(HWND hwnd,UINT Msg,WPARAM wParam,LPARAM lParam)
{
	switch(Msg)
	{
		case WM_ERASEBKGND:
		{
			HDC hdc=(HDC)(wParam);
			RECT rc;
			GetClientRect(hwnd,&rc);
			HBRUSH hBrush;
			if (hwnd==GetDlgItem(m_hDlg,IDC_NCR_FG_COLOR))
				hBrush=CreateSolidBrush(m_FgColor);
			else
				hBrush=CreateSolidBrush(m_BgColor);
			FillRect(hdc,&rc,hBrush);
			DeleteObject(hBrush);
			return 1;
		}
		break;
	}
	return DefSubclassProc(hwnd,Msg,wParam,lParam);
}

CColorRuleDialogPersistentSettings::CColorRuleDialogPersistentSettings() : CDialogSettings(SETTINGS_KEY)
{
	m_FgInitColor=RGB(0,94,138);
	m_BgInitColor=RGB(255,255,255);
	for (int i=0; i<SIZEOF_ARRAY(m_cfCustomColors); i++)
		m_cfCustomColors[i]=RGB(255,255,255);
}

CColorRuleDialogPersistentSettings::~CColorRuleDialogPersistentSettings()
{
}

CColorRuleDialogPersistentSettings& CColorRuleDialogPersistentSettings::GetInstance()
{
	static CColorRuleDialogPersistentSettings sfadps;
	return sfadps;
}

void CColorRuleDialogPersistentSettings::SaveExtraRegistrySettings(HKEY hKey)
{
	RegSetValueEx(hKey,_T("FgInitColor"),0,REG_BINARY,(LPBYTE)(&m_FgInitColor),sizeof(m_FgInitColor));
	RegSetValueEx(hKey,_T("BgInitColor"),0,REG_BINARY,(LPBYTE)(&m_BgInitColor),sizeof(m_BgInitColor));
	RegSetValueEx(hKey,_T("CustomColors"),0,REG_BINARY,(LPBYTE)(&m_cfCustomColors),sizeof(m_cfCustomColors));
}

void CColorRuleDialogPersistentSettings::LoadExtraRegistrySettings(HKEY hKey)
{
	DWORD dwSize=sizeof(m_FgInitColor);
	RegQueryValueEx(hKey,_T("FgInitColor"),NULL,NULL,(LPBYTE)(&m_FgInitColor),&dwSize);
	RegQueryValueEx(hKey,_T("BgInitColor"),NULL,NULL,(LPBYTE)(&m_BgInitColor),&dwSize);
	dwSize=sizeof(m_cfCustomColors);
	RegQueryValueEx(hKey,_T("CustomColors"),NULL,NULL,(LPBYTE)(&m_cfCustomColors),&dwSize);
}

void CColorRuleDialogPersistentSettings::SaveExtraXMLSettings(
	MSXML2::IXMLDOMDocument *pXMLDom,MSXML2::IXMLDOMElement *pParentNode)
{
	TCHAR szNode[32];

	NXMLSettings::AddAttributeToNode(pXMLDom,pParentNode,_T("FgInitColor_r"),NXMLSettings::EncodeIntValue(GetRValue(m_FgInitColor)));
	NXMLSettings::AddAttributeToNode(pXMLDom,pParentNode,_T("FgInitColor_g"),NXMLSettings::EncodeIntValue(GetGValue(m_FgInitColor)));
	NXMLSettings::AddAttributeToNode(pXMLDom,pParentNode,_T("FgInitColor_b"),NXMLSettings::EncodeIntValue(GetBValue(m_FgInitColor)));
	NXMLSettings::AddAttributeToNode(pXMLDom,pParentNode,_T("BgInitColor_r"),NXMLSettings::EncodeIntValue(GetRValue(m_BgInitColor)));
	NXMLSettings::AddAttributeToNode(pXMLDom,pParentNode,_T("BgInitColor_g"),NXMLSettings::EncodeIntValue(GetGValue(m_BgInitColor)));
	NXMLSettings::AddAttributeToNode(pXMLDom,pParentNode,_T("BgInitColor_b"),NXMLSettings::EncodeIntValue(GetBValue(m_BgInitColor)));

	for(int i = 0;i < SIZEOF_ARRAY(m_cfCustomColors);i++)
	{
		StringCchPrintf(szNode,SIZEOF_ARRAY(szNode),_T("r%d"),i);
		NXMLSettings::AddAttributeToNode(pXMLDom,pParentNode,szNode,NXMLSettings::EncodeIntValue(GetRValue(m_cfCustomColors[i])));
		StringCchPrintf(szNode,SIZEOF_ARRAY(szNode),_T("g%d"),i);
		NXMLSettings::AddAttributeToNode(pXMLDom,pParentNode,szNode,NXMLSettings::EncodeIntValue(GetGValue(m_cfCustomColors[i])));
		StringCchPrintf(szNode,SIZEOF_ARRAY(szNode),_T("b%d"),i);
		NXMLSettings::AddAttributeToNode(pXMLDom,pParentNode,szNode,NXMLSettings::EncodeIntValue(GetBValue(m_cfCustomColors[i])));
	}
}

void CColorRuleDialogPersistentSettings::DecodeExtraXMLSettings(BSTR bstrName,BSTR bstrValue)
{
	if (CheckWildcardMatch(_T("r*"),bstrName,true) ||
		  CheckWildcardMatch(_T("g*"),bstrName,true) ||
		  CheckWildcardMatch(_T("b*"),bstrName,true))
	{
		// At the very least, the attribute name should reference a color component and index
		if (lstrlen(bstrName)<2)
			return;

		int iIndex=0;

		/* Extract the index. */
		std::wstring strIndex=bstrName;
		std::wistringstream iss(strIndex.substr(1));
		iss>>iIndex;

		if (iIndex<0 || iIndex>(sizeof(m_cfCustomColors)-1))
			return;

		COLORREF clr=m_cfCustomColors[iIndex];
		BYTE c=static_cast<BYTE>(NXMLSettings::DecodeIntValue(bstrValue));
		if (CheckWildcardMatch(_T("r*"),bstrName,true))
			m_cfCustomColors[iIndex]=RGB(c,GetGValue(clr),GetBValue(clr));
		else if (CheckWildcardMatch(_T("g*"),bstrName,true))
			m_cfCustomColors[iIndex]=RGB(GetRValue(clr),c,GetBValue(clr));
		else if (CheckWildcardMatch(_T("b*"),bstrName,true))
			m_cfCustomColors[iIndex]=RGB(GetRValue(clr),GetGValue(clr),c);
	}
	else
	{
		BYTE c=(BYTE)(NXMLSettings::DecodeIntValue(bstrValue));
		if (lstrcmpi(_T("FgInitColor_r"),bstrName)==0)
			m_FgInitColor=RGB(c,GetGValue(m_FgInitColor),GetBValue(m_FgInitColor));
		else if (lstrcmpi(_T("FgInitColor_g"),bstrName)==0)
			m_FgInitColor=RGB(c,GetGValue(m_FgInitColor),GetBValue(m_FgInitColor));
		else if (lstrcmpi(_T("FgInitColor_b"),bstrName)==0)
			m_FgInitColor=RGB(c,GetGValue(m_FgInitColor),GetBValue(m_FgInitColor));
		else if (lstrcmpi(_T("BgInitColor_r"),bstrName)==0)
			m_FgInitColor=RGB(c,GetGValue(m_FgInitColor),GetBValue(m_BgInitColor));
		else if (lstrcmpi(_T("BgInitColor_g"),bstrName)==0)
			m_FgInitColor=RGB(c,GetGValue(m_FgInitColor),GetBValue(m_BgInitColor));
		else if (lstrcmpi(_T("BgInitColor_b"),bstrName)==0)
			m_FgInitColor=RGB(c,GetGValue(m_FgInitColor),GetBValue(m_BgInitColor));
	}
}