#include "stdafx.h"
#include <iomanip>
#include <list>
#include <regex>
#include "../Helper/Helper.h"
#include "../Helper/ListViewHelper.h"
#include "../Helper/Macros.h"
#include "../Helper/RegistrySettings.h"
#include "MassRenameDialog.h"
#include "++Explorer_internal.h"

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
	CMassRenameDialog &mrd=CMassRenameDialog::GetClassInstance();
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

	AddResizableControl(CResizableControl(IDC_MRD_GROUPBOX,RBIT_RESIZE|RBIT_RX));
	AddResizableControl(CResizableControl(IDC_MRD_STANDARD_TARGET,RBIT_RESIZE|RBIT_RX));
	AddResizableControl(CResizableControl(IDC_MRD_CLEAR_STANDARD,RBIT_MOVE|RBIT_MX));
	AddResizableControl(CResizableControl(IDC_MRD_REGEX_MATCH,RBIT_RESIZE|RBIT_RX));
	AddResizableControl(CResizableControl(IDC_MRD_CLEAR_MATCH,RBIT_MOVE|RBIT_MX));
	AddResizableControl(CResizableControl(IDC_MRD_REGEX_REPLACE,RBIT_RESIZE|RBIT_RX));
	AddResizableControl(CResizableControl(IDC_MRD_CLEAR_REPLACE,RBIT_MOVE|RBIT_MX));
	AddResizableControl(CResizableControl(IDC_MASSRENAME_FILELISTVIEW,RBIT_RESIZE|RBIT_RX|RBIT_RY));
	AddResizableControl(CResizableControl(IDC_BUTTON_HIDE,RBIT_MOVE|RBIT_MY));
	AddResizableControl(CResizableControl(IDC_MRD_BUTTON_APPLY,RBIT_MOVE|RBIT_MX|RBIT_MY));
	AddResizableControl(CResizableControl(IDOK,RBIT_MOVE|RBIT_MX|RBIT_MY));
	AddResizableControl(CResizableControl(IDCANCEL,RBIT_MOVE|RBIT_MX|RBIT_MY));
	AddResizableControl(CResizableControl(IDC_GRIPPER,RBIT_MOVE|RBIT_MX|RBIT_MY));
	RestoreDialogPosition(m_hDlg,true);
	return 0;
}

BOOL CMassRenameDialog::OnCommand(WPARAM wParam,LPARAM lParam)
{
	if (HIWORD(wParam))
	{
		switch (HIWORD(wParam))
		{
			case CBN_EDITCHANGE:
				OnPatternChange();
			break;

			case CBN_SETFOCUS:
				switch (LOWORD(wParam))
				{
					case IDC_MRD_STANDARD_TARGET:
						m_iPatternType=MRD_STANDARD;
						CheckDlgButton(m_hDlg,IDC_MRD_RB_STANDARD,BST_CHECKED);
						CheckDlgButton(m_hDlg,IDC_MRD_RB_REGEX,BST_UNCHECKED);
						OnPatternChange();
					break;

					case IDC_MRD_REGEX_MATCH:
					case IDC_MRD_REGEX_REPLACE:
						m_iPatternType=MRD_REGEX;
						CheckDlgButton(m_hDlg,IDC_MRD_RB_STANDARD,BST_UNCHECKED);
						CheckDlgButton(m_hDlg,IDC_MRD_RB_REGEX,BST_CHECKED);
						OnPatternChange();
					break;
				}
			break;
		}
	}
	else
	{
		switch (LOWORD(wParam))
		{
			case IDC_MRD_CLEAR_STANDARD:
				if (!CtrlIsPressed())
				{
					if (MessageBox(m_hDlg,_T("Are you sure you want\nto delete all history?"),PPE_PROGRAM_NAME,MB_ICONQUESTION|MB_YESNO)==IDYES)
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
				if (!CtrlIsPressed())
				{
					if (MessageBox(m_hDlg,_T("Are you sure you want\nto delete all history?"),PPE_PROGRAM_NAME,MB_ICONQUESTION|MB_YESNO)==IDYES)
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
				if (!CtrlIsPressed())
				{
					if (MessageBox(m_hDlg,_T("Are you sure you want\nto delete all history?"),PPE_PROGRAM_NAME,MB_ICONQUESTION|MB_YESNO)==IDYES)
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
				if (GetDlgButtonStatus(m_hDlg,IDC_MRD_RB_STANDARD))
					m_iPatternType=MRD_STANDARD;
				else
					m_iPatternType=MRD_REGEX;
				OnPatternChange();
			break;

		  case IDC_BUTTON_HIDE:
			  ShowWindow(m_hDlg,SW_HIDE);
		  break;

			case IDC_MRD_BUTTON_APPLY:
				OnApply();
				OnPatternChange();
			break;

			case IDOK:
				OnApply();
  			DestroyWindow(m_hDlg);
			break;

			case IDCANCEL:
  			DestroyWindow(m_hDlg);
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

  m_bShowingModelessDialog=FALSE;
  return 0;
}

BOOL CMassRenameDialog::OnNotify(NMHDR *pnmhdr)
{
	switch (pnmhdr->code)
	{
		case CBEN_BEGINEDIT:
		{
			switch (pnmhdr->idFrom)
			{
				case IDC_MRD_STANDARD_TARGET:
					m_iPatternType=MRD_STANDARD;
					CheckDlgButton(m_hDlg,IDC_MRD_RB_STANDARD,BST_CHECKED);
					CheckDlgButton(m_hDlg,IDC_MRD_RB_REGEX,BST_UNCHECKED);
					OnPatternChange();
				break;

				case IDC_MRD_REGEX_MATCH:
				case IDC_MRD_REGEX_REPLACE:
					m_iPatternType=MRD_REGEX;
					CheckDlgButton(m_hDlg,IDC_MRD_RB_STANDARD,BST_UNCHECKED);
					CheckDlgButton(m_hDlg,IDC_MRD_RB_REGEX,BST_CHECKED);
					OnPatternChange();
				break;
			}
		}
		break;

    case NM_CLICK:    // Left and ...
    case NM_RCLICK:   // ... right click inside the listview
       OnPatternChange();
    break;

		case LVN_KEYDOWN:
		{
			NMLVKEYDOWN *lv_key=lv_key=(NMLVKEYDOWN*)pnmhdr;
			if (lv_key->wVKey=='A')
			{
				if (CtrlIsPressed() && !ShiftIsPressed())
					NListView::SelectAllItems(m_hListView,true);
				else if (CtrlIsPressed() && ShiftIsPressed())
					NListView::SelectAllItems(m_hListView,false);

        OnPatternChange();
      }
		}
		break;
  }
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
		m_ACBMatch.AddItem(szPattern,0,true);  

		m_ACBReplace.GetEditText(szPattern,SIZEOF_ARRAY(szPattern));
		m_ACBReplace.AddItem(szPattern,0,true);  
	}

	// If only some items are selected, only rename those ones. Otherwise rename all items.
	bool bRenameAll=true;
	int nSelected=ListView_GetSelectedCount(m_hListView);
	if (nSelected && nSelected!=ListView_GetItemCount(m_hListView))
		bRenameAll=false;

	std::list<std::wstring>	NewFilenameList;
	std::list<CFileActionHandler::RenamedItem_t> RenamedItemList;
	int iItem=0;
	for each (auto strOldFilename in m_FullFilenameList)
	{
		TCHAR szOldName[MAX_PATH], szNewName[MAX_PATH];
		ListView_GetItemText(m_hListView,iItem,0,szOldName,SIZEOF_ARRAY(szOldName));
		ListView_GetItemText(m_hListView,iItem,1,szNewName,SIZEOF_ARRAY(szNewName));

		if (lstrcmp(szOldName,szNewName)!=0 && (bRenameAll || NListView::IsItemSelected(m_hListView,iItem)))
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

	if (GetDlgButtonStatus(m_hDlg,IDC_MRD_RB_STANDARD))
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
			int iCntPrec=0, iCntStart=1, iCntStep=1;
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

/* Replaces every match of rx in input. The replacement uses sed-style syntax:
\n inserts capture group n, & inserts the whole match, and \& or \\ insert a
literal character. This keeps the replacement syntax the regex mode has always
used, which std::regex_replace would otherwise interpret differently. */
static std::string SedStyleRegexReplace(const std::string &input,const std::regex &rx,const std::string &format)
{
	std::string result;
	std::string::const_iterator last=input.begin();

	std::sregex_iterator itr(input.begin(),input.end(),rx);
	std::sregex_iterator itrEnd;

	for (; itr!=itrEnd; ++itr)
	{
		const std::smatch &match=*itr;
		result.append(last,match[0].first);

		for (size_t i=0; i<format.length(); i++)
		{
			char ch=format[i];

			if (ch=='&')
			{
				result.append(match[0].first,match[0].second);
			}
			else if (ch=='\\' && i+1<format.length())
			{
				char next=format[++i];

				if (next>='0' && next<='9')
				{
					size_t group=next-'0';

					if (group<match.size())
						result.append(match[group].first,match[group].second);
				}
				else
				{
					result.push_back(next);
				}
			}
			else
			{
				result.push_back(ch);
			}
		}

		last=match[0].second;
	}

	result.append(last,input.end());
	return result;
}

void CMassRenameDialog::OnPatternChange()
{
	// If only some items are selected, only rename those ones. Otherwise rename all items.
	bool bRenameAll=true;
	int nSelected=ListView_GetSelectedCount(m_hListView);
  int nItems=ListView_GetItemCount(m_hListView);
	if (nSelected && nSelected!=nItems)
		bRenameAll=false;

  if (m_iPatternType==MRD_STANDARD)
	{
    TCHAR szStandardTarget[MAX_PATH];
		m_ACBStandard.GetEditText(szStandardTarget,SIZEOF_ARRAY(szStandardTarget));

    int iCounter=0;
    for (int iItem=0; iItem<nItems; ++iItem)
    {
			TCHAR szFilename[MAX_PATH];
      ListView_GetItemText(m_hListView,iItem,0,szFilename,SIZEOF_ARRAY(szFilename));
			PathStripPath(szFilename);

		  TCHAR szNewFilename[MAX_PATH];
      if (bRenameAll || NListView::IsItemSelected(m_hListView,iItem))
      {    
  		  std::wstring strNewFilename;
			  ApplyStandardTarget(szStandardTarget,szFilename,iCounter,strNewFilename);
			  StringCchCopy(szNewFilename,SIZEOF_ARRAY(szNewFilename),strNewFilename.c_str());
        ++iCounter;
      }
      else
			  StringCchCopy(szNewFilename,SIZEOF_ARRAY(szNewFilename),szFilename);

			LVITEM lvItem;
			lvItem.mask=LVIF_TEXT;
			lvItem.iItem=iItem;
			lvItem.iSubItem=1;
			lvItem.pszText=szNewFilename;
			ListView_SetItem(m_hListView,&lvItem);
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
			
			std::regex rxMatch(szAnsiRegexMatch);
      int iCounter=0;
      for (int iItem=0; iItem<nItems; ++iItem)
			{
			  TCHAR szFilename[MAX_PATH];
        ListView_GetItemText(m_hListView,iItem,0,szFilename,SIZEOF_ARRAY(szFilename));
			  PathStripPath(szFilename);
				
			  TCHAR szNewFilename[MAX_PATH];
        if (bRenameAll || NListView::IsItemSelected(m_hListView,iItem))
        {    
				  // Regex match is done on ANSI string
				  CHAR szAnsiFilename[MAX_PATH];
				  WideCharToMultiByte(CP_ACP,0,szFilename,-1,szAnsiFilename,SIZEOF_ARRAY(szAnsiFilename),NULL,NULL);
				  std::string strAnsiFilename(szAnsiFilename);
				  std::string strAnsiNewFilename=SedStyleRegexReplace(strAnsiFilename,rxMatch,szAnsiRegexReplace);
				  MultiByteToWideChar(CP_ACP,0,strAnsiNewFilename.c_str(),(int)strAnsiNewFilename.length()+1,szNewFilename,SIZEOF_ARRAY(szNewFilename));
          ++iCounter;
        }
        else
			    StringCchCopy(szNewFilename,SIZEOF_ARRAY(szNewFilename),szFilename);
			
				LVITEM lvItem;
				lvItem.mask=LVIF_TEXT;
				lvItem.iItem=iItem;
				lvItem.iSubItem=1;
				lvItem.pszText=szNewFilename;
				ListView_SetItem(m_hListView,&lvItem);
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
	NRegistrySettings::SaveDword(hKey,REG_MRD_PATTERN_TYPE,m_iPatternType);
	NRegistrySettings::SaveDword(hKey,REG_MRD_COLUMN_WIDTH_0,m_iColumnWidth0);
	NRegistrySettings::SaveDword(hKey,REG_MRD_COLUMN_WIDTH_1,m_iColumnWidth1);
	m_ACBStandard.Save(hKey,REG_MRD_STANDARD_KEY,REG_MRD_STANDARD_ENTRY);
	m_ACBMatch.Save(hKey,REG_MRD_MATCH_KEY,REG_MRD_MATCH_ENTRY);
	m_ACBReplace.Save(hKey,REG_MRD_REPLACE_KEY,REG_MRD_REPLACE_ENTRY);
}

void CMassRenameDialog::LoadExtraRegistrySettings(HKEY hKey)
{
	NRegistrySettings::ReadDword(hKey,REG_MRD_PATTERN_TYPE,(DWORD*)(&m_iPatternType));
	NRegistrySettings::ReadDword(hKey,REG_MRD_COLUMN_WIDTH_0,(DWORD*)(&m_iColumnWidth0));
	NRegistrySettings::ReadDword(hKey,REG_MRD_COLUMN_WIDTH_1,(DWORD*)(&m_iColumnWidth1));
	m_ACBStandard.Load(hKey,REG_MRD_STANDARD_KEY,REG_MRD_STANDARD_ENTRY);
	m_ACBMatch.Load(hKey,REG_MRD_MATCH_KEY,REG_MRD_MATCH_ENTRY);
	m_ACBReplace.Load(hKey,REG_MRD_REPLACE_KEY,REG_MRD_REPLACE_ENTRY);
}