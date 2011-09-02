/******************************************************************
 *
 * Project: ++Explorer
 * File: MassRenameDialog.cpp
 * License: GPL - See COPYING in the top level directory
 *
 * Provides support for the mass renaming of files.
 * The following special characters are supported:
 * /N	- Counter
 * /F	- Filename
 * /B	- Basename (filename without extension)
 * /E	- Extension
 *****************************************************************/

#include "stdafx.h"
#include <list>
#include <regex>
#include <boost/regex.hpp>
#include <iomanip>
#include "++Explorer_internal.h"
#include "MassRenameDialog.h"
#include "MainResource.h"
#include "../Helper/RegistrySettings.h"
#include "../Helper/XMLSettings.h"
#include "../Helper/Macros.h"

#define REG_MRD_COLUMN_WIDTH_0			_T("ColumnWidth0")
#define REG_MRD_COLUMN_WIDTH_1			_T("ColumnWidth1")
#define REG_MRD_PATTERN_TYPE				_T("PatternType")


const TCHAR CMassRenameDialogPersistentSettings::SETTINGS_KEY[] = _T("MassRename");

CMassRenameDialog::CMassRenameDialog(HINSTANCE hInstance,int iResource,HWND hParent,
					std::list<std::wstring> FullFilenameList,CFileActionHandler *pFileActionHandler) :
CBaseDialog(hInstance,iResource,hParent,true)
{
	m_FullFilenameList=FullFilenameList;
	m_pFileActionHandler=pFileActionHandler;
	m_pmrdps=&CMassRenameDialogPersistentSettings::GetInstance();
	m_hListView=NULL;
}

CMassRenameDialog::~CMassRenameDialog()
{
}

BOOL CMassRenameDialog::OnInitDialog()
{
	HIMAGELIST himl = ImageList_Create(16,16,ILC_COLOR32|ILC_MASK,0,48);
	HBITMAP hBitmap = LoadBitmap(GetModuleHandle(0),MAKEINTRESOURCE(IDB_SHELLIMAGES));
	ImageList_Add(himl,hBitmap,NULL);

	m_hDialogIcon = ImageList_GetIcon(himl,SHELLIMAGES_RENAME,ILD_NORMAL);
	SetClassLongPtr(m_hDlg,GCLP_HICONSM,reinterpret_cast<LONG_PTR>(m_hDialogIcon));

	m_hMoreIcon = ImageList_GetIcon(himl,SHELLIMAGES_RIGHTARROW,ILD_NORMAL);
	SendDlgItemMessage(m_hDlg,IDC_MRD_STANDARD_MORE,BM_SETIMAGE,IMAGE_ICON,
		reinterpret_cast<LPARAM>(m_hMoreIcon));

	DeleteObject(hBitmap);
	ImageList_Destroy(himl);

	if (m_pmrdps->m_iPatternType==MRD_STANDARD)
		CheckDlgButton(m_hDlg,IDC_MRD_RB_STANDARD,BST_CHECKED);
	else
		CheckDlgButton(m_hDlg,IDC_MRD_RB_REGEX,BST_CHECKED);
	SetPatternTypeControls();
	
	m_hListView=GetDlgItem(m_hDlg,IDC_MASSRENAME_FILELISTVIEW);
	LONG Style=GetWindowLong(m_hListView,GWL_STYLE);
	SetWindowLongPtr(m_hListView,GWL_STYLE,Style|LVS_SHAREIMAGELISTS);

	SetWindowTheme(m_hListView,L"Explorer",NULL);
	ListView_SetExtendedListViewStyleEx(m_hListView,
						LVS_EX_DOUBLEBUFFER|LVS_EX_SUBITEMIMAGES|LVS_EX_FULLROWSELECT|LVS_EX_GRIDLINES,
						LVS_EX_DOUBLEBUFFER|LVS_EX_SUBITEMIMAGES|LVS_EX_FULLROWSELECT|LVS_EX_GRIDLINES);

	HIMAGELIST himlSmall;
	Shell_GetImageLists(NULL,&himlSmall);
	ListView_SetImageList(m_hListView,himlSmall,LVSIL_SMALL);

	LVCOLUMN lvCol;
	TCHAR szTemp[64];

	LoadString(GetInstance(),IDS_MASS_RENAME_CURRENT_NAME,szTemp,SIZEOF_ARRAY(szTemp));
	lvCol.mask		= LVCF_TEXT;
	lvCol.pszText	= szTemp;
	ListView_InsertColumn(m_hListView,1,&lvCol);

	LoadString(GetInstance(),IDS_MASS_RENAME_PREVIEW_NAME,szTemp,SIZEOF_ARRAY(szTemp));
	lvCol.mask		= LVCF_TEXT;
	lvCol.pszText	= szTemp;
	ListView_InsertColumn(m_hListView,2,&lvCol);

	SendMessage(m_hListView,LVM_SETCOLUMNWIDTH,0,m_pmrdps->m_iColumnWidth0);
	SendMessage(m_hListView,LVM_SETCOLUMNWIDTH,1,m_pmrdps->m_iColumnWidth1);

	LVITEM lvItem;
	SHFILEINFO shfi;
	TCHAR szFilename[MAX_PATH];
	int iItem = 0;

	// Add each file to the listview, along with its icon
	for each(auto strFilename in m_FullFilenameList)
	{
		SHGetFileInfo(strFilename.c_str(),0,&shfi,sizeof(SHFILEINFO),SHGFI_SYSICONINDEX);
		StringCchCopy(szFilename,SIZEOF_ARRAY(szFilename),strFilename.c_str());
		PathStripPath(szFilename);

		lvItem.mask=LVIF_TEXT|LVIF_IMAGE;
		lvItem.iItem=iItem;
		lvItem.iSubItem=0;
		lvItem.iImage=shfi.iIcon;
		lvItem.pszText=szFilename;
		ListView_InsertItem(m_hListView,&lvItem);

		lvItem.mask=LVIF_TEXT;
		lvItem.iItem=iItem;
		lvItem.iSubItem=1;
		lvItem.pszText=szFilename;
		ListView_SetItem(m_hListView,&lvItem);

		iItem++;
	}

	SetDlgItemText(m_hDlg,IDC_MRD_STANDARD_TARGET,_T("/F"));
	SendMessage(GetDlgItem(m_hDlg,IDC_MRD_STANDARD_TARGET),EM_SETSEL,0,-1);
	SetFocus(GetDlgItem(m_hDlg,IDC_MRD_STANDARD_TARGET));
	m_pmrdps->RestoreDialogPosition(m_hDlg,true);
	return 0;
}

void CMassRenameDialog::GetResizableControlInformation(CBaseDialog::DialogSizeConstraint &dsc,
	std::list<CResizableDialog::Control_t> &ControlList)
{
	dsc = CBaseDialog::DIALOG_SIZE_CONSTRAINT_NONE;

	CResizableDialog::Control_t Control;

	Control.iID=IDC_MRD_GROUPBOX;
	Control.Type=CResizableDialog::TYPE_RESIZE;
	Control.Constraint=CResizableDialog::CONSTRAINT_X;
	ControlList.push_back(Control);

	Control.iID=IDC_MRD_STANDARD_TARGET;
	Control.Type=CResizableDialog::TYPE_RESIZE;
	Control.Constraint=CResizableDialog::CONSTRAINT_X;
	ControlList.push_back(Control);

	Control.iID=IDC_MRD_STANDARD_MORE;
	Control.Type=CResizableDialog::TYPE_MOVE;
	Control.Constraint=CResizableDialog::CONSTRAINT_X;
	ControlList.push_back(Control);

	Control.iID=IDC_MRD_REGEX_MATCH;
	Control.Type=CResizableDialog::TYPE_RESIZE;
	Control.Constraint=CResizableDialog::CONSTRAINT_X;
	ControlList.push_back(Control);

	Control.iID=IDC_MRD_REGEX_REPLACE;
	Control.Type=CResizableDialog::TYPE_RESIZE;
	Control.Constraint=CResizableDialog::CONSTRAINT_X;
	ControlList.push_back(Control);

	Control.iID=IDC_MASSRENAME_FILELISTVIEW;
	Control.Type=CResizableDialog::TYPE_RESIZE;
	Control.Constraint=CResizableDialog::CONSTRAINT_NONE;
	ControlList.push_back(Control);

	Control.iID=IDC_MRD_BUTTON_APPLY;
	Control.Type=CResizableDialog::TYPE_MOVE;
	Control.Constraint=CResizableDialog::CONSTRAINT_NONE;
	ControlList.push_back(Control);

	Control.iID=IDOK;
	Control.Type=CResizableDialog::TYPE_MOVE;
	Control.Constraint=CResizableDialog::CONSTRAINT_NONE;
	ControlList.push_back(Control);

	Control.iID=IDCANCEL;
	Control.Type=CResizableDialog::TYPE_MOVE;
	Control.Constraint=CResizableDialog::CONSTRAINT_NONE;
	ControlList.push_back(Control);

	Control.iID=IDC_GRIPPER;
	Control.Type=CResizableDialog::TYPE_MOVE;
	Control.Constraint=CResizableDialog::CONSTRAINT_NONE;
	ControlList.push_back(Control);
}

BOOL CMassRenameDialog::OnCommand(WPARAM wParam,LPARAM lParam)
{
	if (HIWORD(wParam))
	{
		switch (HIWORD(wParam))
		{
			case EN_CHANGE:
				OnPatternChange();
				break;
		}
	}
	else
	{
		switch (LOWORD(wParam))
		{
			case IDC_MRD_STANDARD_MORE:
				OnMoreButton();
				break;

			case IDC_MRD_RB_STANDARD:
			case IDC_MRD_RB_REGEX:
				SetPatternTypeControls();
				OnPatternChange();
				break;

			case IDC_MRD_BUTTON_APPLY:
				OnApply();
				OnPatternChange();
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

BOOL CMassRenameDialog::OnClose()
{
	EndDialog(m_hDlg,0);
	return 0;
}

BOOL CMassRenameDialog::OnDestroy()
{
	DestroyIcon(m_hMoreIcon);
	DestroyIcon(m_hDialogIcon);
	return 0;
}

void CMassRenameDialog::OnApply()
{
	std::list<std::wstring>	NewFilenameList;
	std::list<CFileActionHandler::RenamedItem_t> RenamedItemList;
	int iItem=0;
	for each (auto strOldFilename in m_FullFilenameList)
	{
		TCHAR szOldName[MAX_PATH], szNewName[MAX_PATH];
		ListView_GetItemText(m_hListView,iItem,0,szOldName,SIZEOF_ARRAY(szOldName));
		ListView_GetItemText(m_hListView,iItem,1,szNewName,SIZEOF_ARRAY(szNewName));

		if (lstrcmp(szOldName,szNewName)!=0)
		{
			// Only rename files whose name has been changed
			TCHAR szFilename[MAX_PATH];
			StringCchCopy(szFilename,SIZEOF_ARRAY(szFilename),strOldFilename.c_str());
			PathRemoveFileSpec(szFilename);
			std::wstring strNewFilename=szFilename+std::wstring(_T("\\"))+szNewName;

			CFileActionHandler::RenamedItem_t RenamedItem;
			RenamedItem.strOldFilename=strOldFilename;
			RenamedItem.strNewFilename=strNewFilename;
			RenamedItemList.push_back(RenamedItem);
			NewFilenameList.push_back(strNewFilename);
			// Update the listview to reflect the new names
			LVITEM lvItem;
			lvItem.mask=LVIF_TEXT;
			lvItem.iItem=iItem;
			lvItem.iSubItem=0;
			lvItem.pszText=szNewName;
			ListView_SetItem(m_hListView,&lvItem);
		}
		else
		{
			NewFilenameList.push_back(strOldFilename);
		}
		iItem++;
	}
	m_pFileActionHandler->RenameFiles(RenamedItemList);
	// Needs to update m_FullFilenameList to work on the correct files
	m_FullFilenameList=NewFilenameList;
}

void CMassRenameDialog::OnOk()
{
	OnApply();
	EndDialog(m_hDlg,1);
}

void CMassRenameDialog::OnCancel()
{
	EndDialog(m_hDlg,0);
}

void CMassRenameDialog::SaveState()
{
	m_pmrdps->SaveDialogPosition(m_hDlg);

	if(IsDlgButtonChecked(m_hDlg,IDC_MRD_RB_STANDARD)==BST_CHECKED)
		m_pmrdps->m_iPatternType=MRD_STANDARD;
	else
		m_pmrdps->m_iPatternType=MRD_REGEX;
	m_pmrdps->m_iColumnWidth0=ListView_GetColumnWidth(m_hListView,0);
	m_pmrdps->m_iColumnWidth1=ListView_GetColumnWidth(m_hListView,1);

	m_pmrdps->m_bStateSaved=TRUE;
}

void CMassRenameDialog::ApplyStandardTarget(const std::wstring &strTarget, const std::wstring &strFilename,
																				int iFileIndex,std::wstring &strOutput)
{
	TCHAR szBaseName[MAX_PATH];
	StringCchCopy(szBaseName,MAX_PATH,strFilename.c_str());
	PathRemoveExtension(szBaseName);
	TCHAR *pExt=PathFindExtension(strFilename.c_str());

	size_t iPos;
	strOutput=strTarget;
	std::wregex rxPattern;
	rxPattern.assign(_T("/[0]*N"));
	bool bStop=false;
	while (!bStop)
	{
		std::match_results<std::wstring::const_iterator> mr;
		std::wstring::const_iterator itrStart=strOutput.begin();
		std::wstring::const_iterator itrEnd=strOutput.end();

		if(std::tr1::regex_search(itrStart,itrEnd,mr,rxPattern))
		{
			std::wstringstream ss;
			/* The minimum length is the number of zeros present plus one. */
			ss<<std::setfill(_T('0'))<<std::setw((mr.length()-2)+1)<<iFileIndex;
			strOutput.replace(mr.position(),mr.length(),ss.str());
		}
		else
			bStop=true;
	}

	while ((iPos=strOutput.find(_T("/F"))) !=std::wstring::npos)
	{
		strOutput.replace(iPos,2,strFilename);
	}
	while ((iPos=strOutput.find(_T("/B"))) !=std::wstring::npos)
	{
		strOutput.replace(iPos,2,szBaseName);
	}
	while ((iPos=strOutput.find(_T("/E"))) !=std::wstring::npos)
	{
		strOutput.replace(iPos,2,pExt);
	}
}

CMassRenameDialogPersistentSettings::CMassRenameDialogPersistentSettings() :
						CDialogSettings(SETTINGS_KEY)
{
	m_iColumnWidth0=DEFAULT_MASS_RENAME_COLUMN_WIDTH;
	m_iColumnWidth1=DEFAULT_MASS_RENAME_COLUMN_WIDTH;
	m_iPatternType=CMassRenameDialog::MRD_STANDARD;
}

CMassRenameDialogPersistentSettings::~CMassRenameDialogPersistentSettings()
{
}

CMassRenameDialogPersistentSettings& CMassRenameDialogPersistentSettings::GetInstance()
{
	static CMassRenameDialogPersistentSettings sfadps;
	return sfadps;
}

void CMassRenameDialogPersistentSettings::SaveExtraRegistrySettings(HKEY hKey)
{
	NRegistrySettings::SaveDwordToRegistry(hKey,REG_MRD_PATTERN_TYPE,m_iPatternType);
	NRegistrySettings::SaveDwordToRegistry(hKey,REG_MRD_COLUMN_WIDTH_0,m_iColumnWidth0);
	NRegistrySettings::SaveDwordToRegistry(hKey,REG_MRD_COLUMN_WIDTH_1,m_iColumnWidth1);
}

void CMassRenameDialogPersistentSettings::LoadExtraRegistrySettings(HKEY hKey)
{
	NRegistrySettings::ReadDwordFromRegistry(hKey,REG_MRD_PATTERN_TYPE,(DWORD*)(&m_iPatternType));
	NRegistrySettings::ReadDwordFromRegistry(hKey,REG_MRD_COLUMN_WIDTH_0,(DWORD*)(&m_iColumnWidth0));
	NRegistrySettings::ReadDwordFromRegistry(hKey,REG_MRD_COLUMN_WIDTH_1,(DWORD*)(&m_iColumnWidth1));
}

void CMassRenameDialogPersistentSettings::SaveExtraXMLSettings(MSXML2::IXMLDOMDocument *pXMLDom,
	MSXML2::IXMLDOMElement *pParentNode)
{
	NXMLSettings::AddAttributeToNode(pXMLDom,pParentNode,REG_MRD_PATTERN_TYPE,NXMLSettings::EncodeIntValue(m_iPatternType));
	NXMLSettings::AddAttributeToNode(pXMLDom,pParentNode,REG_MRD_COLUMN_WIDTH_0,NXMLSettings::EncodeIntValue(m_iColumnWidth0));
	NXMLSettings::AddAttributeToNode(pXMLDom,pParentNode,REG_MRD_COLUMN_WIDTH_1,NXMLSettings::EncodeIntValue(m_iColumnWidth1));
}

void CMassRenameDialogPersistentSettings::DecodeExtraXMLSettings(BSTR bstrName,BSTR bstrValue)
{
	if (lstrcmpi(bstrName,REG_MRD_PATTERN_TYPE)==0)
		m_iPatternType=NXMLSettings::DecodeIntValue(bstrValue);
	else if (lstrcmpi(bstrName,REG_MRD_COLUMN_WIDTH_0)==0)
		m_iColumnWidth0=NXMLSettings::DecodeIntValue(bstrValue);
	else if (lstrcmpi(bstrName,REG_MRD_COLUMN_WIDTH_1)==0)
		m_iColumnWidth1=NXMLSettings::DecodeIntValue(bstrValue);
}
 
void CMassRenameDialog::SetPatternTypeControls() const
{
	if(IsDlgButtonChecked(m_hDlg,IDC_MRD_RB_STANDARD)==BST_CHECKED)
	{
		m_pmrdps->m_iPatternType=MRD_STANDARD;
		EnableWindow(GetDlgItem(m_hDlg,IDC_MRD_LABEL_STANDARD_TARGET),true);
		EnableWindow(GetDlgItem(m_hDlg,IDC_MRD_STANDARD_TARGET),true);
		EnableWindow(GetDlgItem(m_hDlg,IDC_MRD_STANDARD_MORE),true);
		EnableWindow(GetDlgItem(m_hDlg,IDC_MRD_LABEL_REGEX_MATCH),false);
		EnableWindow(GetDlgItem(m_hDlg,IDC_MRD_REGEX_MATCH),false);
		EnableWindow(GetDlgItem(m_hDlg,IDC_MRD_LABEL_REGEX_REPLACE),false);
		EnableWindow(GetDlgItem(m_hDlg,IDC_MRD_REGEX_REPLACE),false);
	}
	else
	{
		m_pmrdps->m_iPatternType=MRD_REGEX;
		EnableWindow(GetDlgItem(m_hDlg,IDC_MRD_LABEL_STANDARD_TARGET),false);
		EnableWindow(GetDlgItem(m_hDlg,IDC_MRD_STANDARD_TARGET),false);
		EnableWindow(GetDlgItem(m_hDlg,IDC_MRD_STANDARD_MORE),false);
		EnableWindow(GetDlgItem(m_hDlg,IDC_MRD_LABEL_REGEX_MATCH),true);
		EnableWindow(GetDlgItem(m_hDlg,IDC_MRD_REGEX_MATCH),true);
		EnableWindow(GetDlgItem(m_hDlg,IDC_MRD_LABEL_REGEX_REPLACE),true);
		EnableWindow(GetDlgItem(m_hDlg,IDC_MRD_REGEX_REPLACE),true);
	}
}

void CMassRenameDialog::OnPatternChange()
{
	if (m_pmrdps->m_iPatternType==MRD_STANDARD)
	{
		TCHAR szStandardTarget[MAX_PATH];
		GetDlgItemText(m_hDlg,IDC_MRD_STANDARD_TARGET,szStandardTarget,SIZEOF_ARRAY(szStandardTarget));
		int iItem=0;
		for each (auto strFilename in m_FullFilenameList)
		{
			TCHAR szFilename[MAX_PATH];
			StringCchCopy(szFilename,SIZEOF_ARRAY(szFilename),strFilename.c_str());
			PathStripPath(szFilename);
			
			std::wstring strNewFilename;
			ApplyStandardTarget(szStandardTarget,szFilename,iItem,strNewFilename);
			TCHAR szNewFilename[MAX_PATH];
			StringCchCopy(szNewFilename,SIZEOF_ARRAY(szNewFilename),strNewFilename.c_str());
			
			LVITEM lvItem;
			lvItem.mask=LVIF_TEXT;
			lvItem.iItem=iItem;
			lvItem.iSubItem=1;
			lvItem.pszText=szNewFilename;
			ListView_SetItem(m_hListView,&lvItem);
			iItem++;
		}
	}
	else
	{
		try 
		{
			TCHAR szRegexMatch[MAX_PATH], szRegexReplace[MAX_PATH];
			GetDlgItemText(m_hDlg,IDC_MRD_REGEX_MATCH,szRegexMatch,SIZEOF_ARRAY(szRegexMatch));
			GetDlgItemText(m_hDlg,IDC_MRD_REGEX_REPLACE,szRegexReplace,SIZEOF_ARRAY(szRegexReplace));
			// Regex match is done on ANSI string
			char szAnsiRegexMatch[MAX_PATH],szAnsiRegexReplace[MAX_PATH];
			WideCharToMultiByte(CP_ACP,0,szRegexMatch,-1,szAnsiRegexMatch,SIZEOF_ARRAY(szAnsiRegexMatch),NULL,NULL);
			WideCharToMultiByte(CP_ACP,0,szRegexReplace,-1,szAnsiRegexReplace,SIZEOF_ARRAY(szAnsiRegexReplace),NULL,NULL);
			
			boost::regex rxMatch(szAnsiRegexMatch);
			int iItem=0;
			for each (auto strFilename in m_FullFilenameList)
			{
				TCHAR szFilename[MAX_PATH];
				StringCchCopy(szFilename,SIZEOF_ARRAY(szFilename),strFilename.c_str());
				PathStripPath(szFilename);
			
				// Regex match is done on ANSI string
				CHAR szAnsiFilename[MAX_PATH];
				WideCharToMultiByte(CP_ACP,0,szFilename,-1,szAnsiFilename,SIZEOF_ARRAY(szAnsiFilename),NULL,NULL);
				std::string strAnsiFilename(szAnsiFilename);
				std::string strAnsiNewFilename=boost::regex_replace(strAnsiFilename,rxMatch,szAnsiRegexReplace,boost::format_sed);
				TCHAR szNewFilename[MAX_PATH];
				MultiByteToWideChar(CP_ACP,MB_PRECOMPOSED,strAnsiNewFilename.c_str(),SIZEOF_ARRAY(strAnsiNewFilename),
														szNewFilename,SIZEOF_ARRAY(szNewFilename));
			
				LVITEM lvItem;
				lvItem.mask=LVIF_TEXT;
				lvItem.iItem=iItem;
				lvItem.iSubItem=1;
				lvItem.pszText=szNewFilename;
				ListView_SetItem(m_hListView,&lvItem);
				iItem++;
			}
		}
		catch (...)
		{
			// Do nothing. Only to prevent the program from crashing when still typing the expression in
		}
	}
}

void CMassRenameDialog::OnMoreButton()
{
	HMENU hMenu=GetSubMenu(LoadMenu(GetInstance(),MAKEINTRESOURCE(IDR_MASSRENAME_MENU)),0);
	RECT rc;
	GetWindowRect(GetDlgItem(m_hDlg,IDC_MRD_STANDARD_MORE),&rc);
	UINT uCmd=TrackPopupMenu(hMenu,TPM_LEFTALIGN|TPM_VERTICAL|TPM_RETURNCMD,rc.right,rc.top,0,m_hDlg,NULL);
	switch (uCmd)
	{
		case IDM_MASSRENAME_FILENAME:
			SendDlgItemMessage(m_hDlg,IDC_MRD_STANDARD_TARGET,EM_REPLACESEL,TRUE,(LPARAM)(_T("/F")));
			break;

		case IDM_MASSRENAME_BASENAME:
			SendDlgItemMessage(m_hDlg,IDC_MRD_STANDARD_TARGET,EM_REPLACESEL,TRUE,(LPARAM)(_T("/B")));
			break;

		case IDM_MASSRENAME_EXTENSION:
			SendDlgItemMessage(m_hDlg,IDC_MRD_STANDARD_TARGET,EM_REPLACESEL,TRUE,(LPARAM)(_T("/E")));
			break;

		case IDM_MASSRENAME_COUNTER:
			SendDlgItemMessage(m_hDlg,IDC_MRD_STANDARD_TARGET,EM_REPLACESEL,TRUE,(LPARAM)(_T("/N")));
			break;
	}
}
