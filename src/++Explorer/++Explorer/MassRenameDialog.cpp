#include "stdafx.h"
#include <iomanip>
#include <list>
#include <boost/regex.hpp>
#include "../Helper/Macros.h"
#include "../Helper/RegistrySettings.h"
#include "../Helper/XMLSettings.h"
#include "MassRenameDialog.h"
#include "++Explorer.h"

#define REG_MRD_SETTINGS_KEY			_T("MassRename")
#define REG_MRD_COLUMN_WIDTH_0		_T("ColumnWidth0")
#define REG_MRD_COLUMN_WIDTH_1		_T("ColumnWidth1")
#define REG_MRD_PATTERN_TYPE			_T("PatternType")
#define REG_MRD_STANDARD_KEY			_T("Standards")
#define REG_MRD_STANDARD_ENTRY		_T("Standard_")
#define REG_MRD_STANDARD					_T("Standard_*")
#define REG_MRD_MATCH_KEY					_T("Matches")
#define REG_MRD_MATCH_ENTRY				_T("Match_")
#define REG_MRD_MATCH							_T("Match_*")
#define REG_MRD_REPLACE_KEY				_T("Replaces")
#define REG_MRD_REPLACE_ENTRY			_T("Replace_")
#define REG_MRD_REPLACE						_T("Replace_*")

static enum
{
	MRD_STANDARD,
	MRD_REGEX
};


CMassRenameDialog& CMassRenameDialog::GetClassInstance()
{
	static CMassRenameDialog theInstance;
	return theInstance;
}

CMassRenameDialog& CMassRenameDialog::GetClassInstance(HINSTANCE hInstance,int iResource,HWND hParent,
																						std::list<std::wstring> FullFilenameList,CFileActionHandler *pFileActionHandler)
{
	CMassRenameDialog& mrd=CMassRenameDialog::GetClassInstance();
	mrd.InitDialogParameters(hInstance,iResource,hParent,true);
	mrd.m_FullFilenameList=FullFilenameList;
	mrd.m_pFileActionHandler=pFileActionHandler;
	mrd.m_hListView=NULL;
	mrd.m_ACBStandard.CancelGUIParameters();
	mrd.m_ACBMatch.CancelGUIParameters();
	mrd.m_ACBReplace.CancelGUIParameters();
	return mrd;
}

CMassRenameDialog::CMassRenameDialog() : CDialogSettings(REG_MRD_SETTINGS_KEY)
{
	m_iPatternType=MRD_STANDARD;
	m_iColumnWidth0=250;
	m_iColumnWidth1=250;
}

CMassRenameDialog::~CMassRenameDialog()
{
}

BOOL CMassRenameDialog::OnInitDialog()
{
	SetWindowLong(m_hDlg,GWL_STYLE, GetWindowLong(m_hDlg,GWL_STYLE)|WS_MINIMIZEBOX|WS_MAXIMIZEBOX);

	HIMAGELIST himl=ImageList_Create(16,16,ILC_COLOR32|ILC_MASK,0,48);
	HBITMAP hBitmap=LoadBitmap(GetModuleHandle(0),MAKEINTRESOURCE(IDB_SHELLIMAGES));
	ImageList_Add(himl,hBitmap,NULL);

	m_hDialogIcon=ImageList_GetIcon(himl,SHELLIMAGES_RENAME,ILD_NORMAL);
	SetClassLongPtr(m_hDlg,GCLP_HICONSM,(LONG_PTR)(m_hDialogIcon));
	m_hDelHistoryIcon=ImageList_GetIcon(himl,SHELLIMAGES_DELETE,ILD_NORMAL);
	SendMessage(GetDlgItem(m_hDlg,IDC_MRD_CLEAR_STANDARD),BM_SETIMAGE,IMAGE_ICON,(LPARAM)(m_hDelHistoryIcon));
	SendMessage(GetDlgItem(m_hDlg,IDC_MRD_CLEAR_MATCH),BM_SETIMAGE,IMAGE_ICON,(LPARAM)(m_hDelHistoryIcon));
	SendMessage(GetDlgItem(m_hDlg,IDC_MRD_CLEAR_REPLACE),BM_SETIMAGE,IMAGE_ICON,(LPARAM)(m_hDelHistoryIcon));

	DeleteObject(hBitmap);
	ImageList_Destroy(himl);

	if (m_iPatternType==MRD_STANDARD)
		CheckDlgButton(m_hDlg,IDC_MRD_RB_STANDARD,BST_CHECKED);
	else
		CheckDlgButton(m_hDlg,IDC_MRD_RB_REGEX,BST_CHECKED);
	
	m_hListView=GetDlgItem(m_hDlg,IDC_MASSRENAME_FILELISTVIEW);
	LONG Style=GetWindowLong(m_hListView,GWL_STYLE);
	SetWindowLongPtr(m_hListView,GWL_STYLE,Style|LVS_SHAREIMAGELISTS);

	SetWindowTheme(m_hListView,_T("Explorer"),NULL);
	ListView_SetExtendedListViewStyleEx(m_hListView,
						LVS_EX_DOUBLEBUFFER|LVS_EX_SUBITEMIMAGES|LVS_EX_FULLROWSELECT|LVS_EX_GRIDLINES,
						LVS_EX_DOUBLEBUFFER|LVS_EX_SUBITEMIMAGES|LVS_EX_FULLROWSELECT|LVS_EX_GRIDLINES);

	HIMAGELIST himlSmall;
	Shell_GetImageLists(NULL,&himlSmall);
	ListView_SetImageList(m_hListView,himlSmall,LVSIL_SMALL);

	LVCOLUMN lvCol;
	lvCol.mask=LVCF_TEXT;
	lvCol.pszText=_T("Current Name");
	ListView_InsertColumn(m_hListView,0,&lvCol);

	lvCol.mask=LVCF_TEXT;
	lvCol.pszText=_T("Preview Name");
	ListView_InsertColumn(m_hListView,1,&lvCol);

	SendMessage(m_hListView,LVM_SETCOLUMNWIDTH,0,m_iColumnWidth0);
	SendMessage(m_hListView,LVM_SETCOLUMNWIDTH,1,m_iColumnWidth1);

	// Add each file to the listview, along with its icon
	int iItem=0;
	for each (auto strFilename in m_FullFilenameList)
	{
		LVITEM lvItem;
		SHFILEINFO shfi;
		TCHAR szFilename[MAX_PATH];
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

	m_ACBStandard.InitGUIParameters(m_hDlg,IDC_MRD_STANDARD_TARGET);
	m_ACBMatch.InitGUIParameters(m_hDlg,IDC_MRD_REGEX_MATCH);
	m_ACBReplace.InitGUIParameters(m_hDlg,IDC_MRD_REGEX_REPLACE);
	if (m_iPatternType==MRD_STANDARD)
		m_ACBStandard.SetFocusOnControl();
	else
		m_ACBMatch.SetFocusOnControl();

	SetPatternTypeControls();
	RestoreDialogPosition(m_hDlg,true);
	return 0;
}

void CMassRenameDialog::GetResizableControlInformation(CBaseDialog::DialogSizeConstraint &dsc,
																											 std::list<CResizableDialog::Control_t> &ControlList)
{
	dsc=CBaseDialog::DIALOG_SIZE_CONSTRAINT_NONE;

	CResizableDialog::Control_t Control;

	Control.iID=IDC_MRD_GROUPBOX;
	Control.Type=CResizableDialog::TYPE_RESIZE;
	Control.Constraint=CResizableDialog::CONSTRAINT_X;
	ControlList.push_back(Control);

	Control.iID=IDC_MRD_STANDARD_TARGET;
	Control.Type=CResizableDialog::TYPE_RESIZE;
	Control.Constraint=CResizableDialog::CONSTRAINT_X;
	ControlList.push_back(Control);

	Control.iID=IDC_MRD_CLEAR_STANDARD;
	Control.Type=CResizableDialog::TYPE_MOVE;
	Control.Constraint=CResizableDialog::CONSTRAINT_X;
	ControlList.push_back(Control);

	Control.iID=IDC_MRD_REGEX_MATCH;
	Control.Type=CResizableDialog::TYPE_RESIZE;
	Control.Constraint=CResizableDialog::CONSTRAINT_X;
	ControlList.push_back(Control);

	Control.iID=IDC_MRD_CLEAR_MATCH;
	Control.Type=CResizableDialog::TYPE_MOVE;
	Control.Constraint=CResizableDialog::CONSTRAINT_X;
	ControlList.push_back(Control);

	Control.iID=IDC_MRD_REGEX_REPLACE;
	Control.Type=CResizableDialog::TYPE_RESIZE;
	Control.Constraint=CResizableDialog::CONSTRAINT_X;
	ControlList.push_back(Control);

	Control.iID=IDC_MRD_CLEAR_REPLACE;
	Control.Type=CResizableDialog::TYPE_MOVE;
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
		if (HIWORD(wParam)==CBN_EDITCHANGE)
			OnPatternChange();
	}
	else
	{
		switch (LOWORD(wParam))
		{
			case IDC_MRD_CLEAR_STANDARD:
				if (!(GetKeyState(VK_CONTROL) & 0x80))
				{
					if (MessageBox(m_hDlg,_T("Are you sure you want\nto delete all history?"),NExplorerplusplus::WINDOW_NAME,MB_ICONQUESTION|MB_YESNOCANCEL)==IDYES)
						m_ACBStandard.DeleteHistory();
				}
				else
				{
					TCHAR szItem[MAX_PATH*2];
					m_ACBStandard.GetEditText(szItem,SIZEOF_ARRAY(szItem));
					m_ACBStandard.DeleteItem(szItem);
				}
			break;

			case IDC_MRD_CLEAR_MATCH:
				if (!(GetKeyState(VK_CONTROL) & 0x80))
				{
					if (MessageBox(m_hDlg,_T("Are you sure you want\nto delete all history?"),NExplorerplusplus::WINDOW_NAME,MB_ICONQUESTION|MB_YESNO)==IDYES)
						m_ACBMatch.DeleteHistory();
				}
				else
				{
					TCHAR szItem[MAX_PATH*2];
					m_ACBMatch.GetEditText(szItem,SIZEOF_ARRAY(szItem));
					m_ACBMatch.DeleteItem(szItem);
				}
			break;

			case IDC_MRD_CLEAR_REPLACE:
				if (!(GetKeyState(VK_CONTROL) & 0x80))
				{
					if (MessageBox(m_hDlg,_T("Are you sure you want\nto delete all history?"),NExplorerplusplus::WINDOW_NAME,MB_ICONQUESTION|MB_YESNO)==IDYES)
						m_ACBReplace.DeleteHistory();
				}
				else
				{
					TCHAR szItem[MAX_PATH*2];
					m_ACBReplace.GetEditText(szItem,SIZEOF_ARRAY(szItem));
					m_ACBReplace.DeleteItem(szItem);
				}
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
				OnApply();
				EndDialog(m_hDlg,1);
			break;

			case IDCANCEL:
				EndDialog(m_hDlg,0);
			break;
		}
	}
	return 0;
}

BOOL CMassRenameDialog::OnDestroy()
{
	m_ACBStandard.CancelGUIParameters();
	m_ACBMatch.CancelGUIParameters();
	m_ACBReplace.CancelGUIParameters();
	DestroyIcon(m_hDelHistoryIcon);
	DestroyIcon(m_hDialogIcon);
	return 0;
}

void CMassRenameDialog::OnApply()
{
	// Save search patterns
	TCHAR szPattern[MAX_PATH*2];
	if (m_iPatternType==MRD_STANDARD)
	{
		m_ACBStandard.GetEditText(szPattern,SIZEOF_ARRAY(szPattern));
		PathRemoveBlanks(szPattern);
		m_ACBStandard.AddItem(szPattern,0,true);  
	}
	else
	{
		m_ACBMatch.GetEditText(szPattern,SIZEOF_ARRAY(szPattern));
		PathRemoveBlanks(szPattern);
		m_ACBMatch.AddItem(szPattern,0,true);  

		m_ACBReplace.GetEditText(szPattern,SIZEOF_ARRAY(szPattern));
		PathRemoveBlanks(szPattern);
		m_ACBReplace.AddItem(szPattern,0,true);  
	}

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
			NewFilenameList.push_back(strOldFilename);

		iItem++;
	}
	m_pFileActionHandler->RenameFiles(RenamedItemList);
	// Needs to update m_FullFilenameList to work on the correct files
	m_FullFilenameList=NewFilenameList;
}

void CMassRenameDialog::SaveState()
{
	SaveDialogPosition(m_hDlg);

	if(IsDlgButtonChecked(m_hDlg,IDC_MRD_RB_STANDARD)==BST_CHECKED)
		m_iPatternType=MRD_STANDARD;
	else
		m_iPatternType=MRD_REGEX;
	m_iColumnWidth0=ListView_GetColumnWidth(m_hListView,0);
	m_iColumnWidth1=ListView_GetColumnWidth(m_hListView,1);

	m_bStateSaved=TRUE;
}

void CMassRenameDialog::ApplyStandardTarget(const std::wstring &strTarget, const std::wstring &strFilename,int iFileIndex,
																						std::wstring &strOutput)
{
	TCHAR szBaseName[MAX_PATH];
	StringCchCopy(szBaseName,MAX_PATH,strFilename.c_str());
	PathRemoveExtension(szBaseName);
	TCHAR *pExt=PathFindExtension(strFilename.c_str());

	size_t iPos;
	strOutput=strTarget;
	std::wregex rxPattern;
	// Recognizes counter patterns in the form of: /N[(precision[(fillchar)][,start[,step]])]
	rxPattern.assign(_T("/N(\\((\\d+)(\\((\\D)\\))?(,(-?\\d+)(,(-?\\d+))?)?\\))?"),std::regex_constants::icase);  
	bool bStop=false;
	while (!bStop)
	{
		std::match_results<std::wstring::const_iterator> mr;
		std::wstring::const_iterator itrStart=strOutput.begin();
		std::wstring::const_iterator itrEnd=strOutput.end();

		if (std::tr1::regex_search(itrStart,itrEnd,mr,rxPattern))
		{
			int iCntPrec=0,iCntStart=1,iCntStep=1;
			std::wstring wFillChar(_T("0"));
			if (mr[2].matched)
				iCntPrec=_wtoi(std::wstring(mr[2]).c_str());
			if (mr[4].matched)
				wFillChar=mr[4];
			if (mr[6].matched)
				iCntStart=_wtoi(std::wstring(mr[6]).c_str());
			if (mr[8].matched)
				iCntStep=_wtoi(std::wstring(mr[8]).c_str());
			
			std::wstringstream ss;
			ss<<std::setfill(wFillChar[0])<<std::setw(iCntPrec)<<iCntStart+iFileIndex*iCntStep;
			strOutput.replace(mr.position(),mr.length(),ss.str());
		}
		else
			bStop=true;
	}

	while ((iPos=strOutput.find(_T("/F")))!=std::wstring::npos)
		strOutput.replace(iPos,2,strFilename);
	while ((iPos=strOutput.find(_T("/B")))!=std::wstring::npos)
		strOutput.replace(iPos,2,szBaseName);
	while ((iPos=strOutput.find(_T("/E")))!=std::wstring::npos)
		strOutput.replace(iPos,2,pExt);
}

void CMassRenameDialog::SetPatternTypeControls()
{
	if (IsDlgButtonChecked(m_hDlg,IDC_MRD_RB_STANDARD)==BST_CHECKED)
	{
		m_iPatternType=MRD_STANDARD;
		EnableWindow(GetDlgItem(m_hDlg,IDC_MRD_LABEL_STANDARD_TARGET),true);
		m_ACBStandard.EnableGUIControl(true);
		EnableWindow(GetDlgItem(m_hDlg,IDC_MRD_CLEAR_STANDARD),true);
		EnableWindow(GetDlgItem(m_hDlg,IDC_MRD_LABEL_REGEX_MATCH),false);
		m_ACBMatch.EnableGUIControl(false);
		EnableWindow(GetDlgItem(m_hDlg,IDC_MRD_CLEAR_MATCH),false);
		EnableWindow(GetDlgItem(m_hDlg,IDC_MRD_LABEL_REGEX_REPLACE),false);
		m_ACBReplace.EnableGUIControl(false);
		EnableWindow(GetDlgItem(m_hDlg,IDC_MRD_CLEAR_REPLACE),false);
	}
	else
	{
		m_iPatternType=MRD_REGEX;
		EnableWindow(GetDlgItem(m_hDlg,IDC_MRD_LABEL_STANDARD_TARGET),false);
		m_ACBStandard.EnableGUIControl(false);
		EnableWindow(GetDlgItem(m_hDlg,IDC_MRD_CLEAR_STANDARD),false);
		EnableWindow(GetDlgItem(m_hDlg,IDC_MRD_LABEL_REGEX_MATCH),true);
		m_ACBMatch.EnableGUIControl(true);
		EnableWindow(GetDlgItem(m_hDlg,IDC_MRD_CLEAR_MATCH),true);
		EnableWindow(GetDlgItem(m_hDlg,IDC_MRD_LABEL_REGEX_REPLACE),true);
		m_ACBReplace.EnableGUIControl(true);
		EnableWindow(GetDlgItem(m_hDlg,IDC_MRD_CLEAR_REPLACE),true);
	}
}

void CMassRenameDialog::OnPatternChange()
{
	if (m_iPatternType==MRD_STANDARD)
	{
		TCHAR szStandardTarget[MAX_PATH];
		m_ACBStandard.GetEditText(szStandardTarget,SIZEOF_ARRAY(szStandardTarget));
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
			m_ACBMatch.GetEditText(szRegexMatch,SIZEOF_ARRAY(szRegexMatch));
			m_ACBReplace.GetEditText(szRegexReplace,SIZEOF_ARRAY(szRegexReplace));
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
				MultiByteToWideChar(CP_ACP,0,strAnsiNewFilename.c_str(),(int)strAnsiNewFilename.length()+1,szNewFilename,SIZEOF_ARRAY(szNewFilename));
			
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

void CMassRenameDialog::SaveExtraRegistrySettings(HKEY hKey)
{
	NRegistrySettings::SaveDwordToRegistry(hKey,REG_MRD_PATTERN_TYPE,m_iPatternType);
	NRegistrySettings::SaveDwordToRegistry(hKey,REG_MRD_COLUMN_WIDTH_0,m_iColumnWidth0);
	NRegistrySettings::SaveDwordToRegistry(hKey,REG_MRD_COLUMN_WIDTH_1,m_iColumnWidth1);
	m_ACBStandard.SaveToRegistry(hKey,REG_MRD_STANDARD_KEY,REG_MRD_STANDARD_ENTRY);
	m_ACBMatch.SaveToRegistry(hKey,REG_MRD_MATCH_KEY,REG_MRD_MATCH_ENTRY);
	m_ACBReplace.SaveToRegistry(hKey,REG_MRD_REPLACE_KEY,REG_MRD_REPLACE_ENTRY);
}

void CMassRenameDialog::LoadExtraRegistrySettings(HKEY hKey)
{
	NRegistrySettings::ReadDwordFromRegistry(hKey,REG_MRD_PATTERN_TYPE,(DWORD*)(&m_iPatternType));
	NRegistrySettings::ReadDwordFromRegistry(hKey,REG_MRD_COLUMN_WIDTH_0,(DWORD*)(&m_iColumnWidth0));
	NRegistrySettings::ReadDwordFromRegistry(hKey,REG_MRD_COLUMN_WIDTH_1,(DWORD*)(&m_iColumnWidth1));
	m_ACBStandard.LoadFromRegistry(hKey,REG_MRD_STANDARD_KEY,REG_MRD_STANDARD_ENTRY);
	m_ACBMatch.LoadFromRegistry(hKey,REG_MRD_MATCH_KEY,REG_MRD_MATCH_ENTRY);
	m_ACBReplace.LoadFromRegistry(hKey,REG_MRD_REPLACE_KEY,REG_MRD_REPLACE_ENTRY);
}

void CMassRenameDialog::SaveExtraXMLSettings(MSXML2::IXMLDOMDocument *pXMLDom,MSXML2::IXMLDOMElement *pParentNode)
{
	NXMLSettings::AddAttributeToNode(pXMLDom,pParentNode,REG_MRD_PATTERN_TYPE,NXMLSettings::EncodeIntValue(m_iPatternType));
	NXMLSettings::AddAttributeToNode(pXMLDom,pParentNode,REG_MRD_COLUMN_WIDTH_0,NXMLSettings::EncodeIntValue(m_iColumnWidth0));
	NXMLSettings::AddAttributeToNode(pXMLDom,pParentNode,REG_MRD_COLUMN_WIDTH_1,NXMLSettings::EncodeIntValue(m_iColumnWidth1));
	m_ACBStandard.SaveToXML(pXMLDom,pParentNode,REG_MRD_STANDARD_KEY,REG_MRD_STANDARD_ENTRY);
	m_ACBMatch.SaveToXML(pXMLDom,pParentNode,REG_MRD_MATCH_KEY,REG_MRD_MATCH_ENTRY);
	m_ACBReplace.SaveToXML(pXMLDom,pParentNode,REG_MRD_REPLACE_KEY,REG_MRD_REPLACE_ENTRY);
}

void CMassRenameDialog::DecodeExtraXMLSettings(BSTR bstrName,BSTR bstrValue)
{
	if (lstrcmpi(bstrName,REG_MRD_PATTERN_TYPE)==0)
		m_iPatternType=NXMLSettings::DecodeIntValue(bstrValue);
	else if (lstrcmpi(bstrName,REG_MRD_COLUMN_WIDTH_0)==0)
		m_iColumnWidth0=NXMLSettings::DecodeIntValue(bstrValue);
	else if (lstrcmpi(bstrName,REG_MRD_COLUMN_WIDTH_1)==0)
		m_iColumnWidth1=NXMLSettings::DecodeIntValue(bstrValue);
	else if (CheckWildcardMatch(REG_MRD_STANDARD,bstrName,true,false))
		m_ACBStandard.AddItemOnlyToHistory(bstrValue);
	else if (CheckWildcardMatch(REG_MRD_MATCH,bstrName,true,false))
		m_ACBMatch.AddItemOnlyToHistory(bstrValue);
	else if (CheckWildcardMatch(REG_MRD_REPLACE,bstrName,true,false))
		m_ACBReplace.AddItemOnlyToHistory(bstrValue);
}
 
void CMassRenameDialog::LoadChildrenXMLSettings(MSXML2::IXMLDOMNode *pNode)
{
	BSTR bNodeName;
	pNode->get_nodeName(&bNodeName);
	if (lstrcmpi(bNodeName,REG_MRD_STANDARD_KEY)==0 || lstrcmpi(bNodeName,REG_MRD_MATCH_KEY)==0 || 
			lstrcmpi(bNodeName,REG_MRD_REPLACE_KEY)==0)
		DecodeNodeAttributes(pNode);
}
