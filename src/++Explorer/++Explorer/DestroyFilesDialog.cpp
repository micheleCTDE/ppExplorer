#include "stdafx.h"
#include "../Helper/Helper.h"
#include "../Helper/Macros.h"
#include "../Helper/RegistrySettings.h"
#include "../Helper/XMLSettings.h"
#include "DestroyFilesDialog.h"
#include "++Explorer_internal.h"

#define REG_DESTROYFILES_SETTINGS_KEY		_T("DestroyFiles")


CDestroyFilesDialog& CDestroyFilesDialog::GetClassInstance()
{
	static CDestroyFilesDialog theInstance;
	return theInstance;
}

CDestroyFilesDialog& CDestroyFilesDialog::GetClassInstance(HINSTANCE hInstance,int iResource,HWND hParent,std::list<std::wstring> FullFilenameList)
{
	CDestroyFilesDialog& dfd=CDestroyFilesDialog::GetClassInstance();
	dfd.InitDialogParameters(hInstance,iResource,hParent,true);
	dfd.m_FullFilenameList=FullFilenameList;
	return dfd;
}

CDestroyFilesDialog::CDestroyFilesDialog() : CDialogSettings(REG_DESTROYFILES_SETTINGS_KEY)
{
	m_uOverwriteMethod=NFileOperations::OVERWRITE_ONEPASS;
}

CDestroyFilesDialog::~CDestroyFilesDialog()
{
}

BOOL CDestroyFilesDialog::OnInitDialog()
{
	HIMAGELIST himlSmall;
	Shell_GetImageLists(NULL,&himlSmall);
	m_hDialogIcon=LoadIcon(GetModuleHandle(0),MAKEINTRESOURCE(IDI_MAIN_SMALL));
	SetClassLongPtr(m_hDlg,GCLP_HICONSM,reinterpret_cast<LONG_PTR>(m_hDialogIcon));

	HWND hListView=GetDlgItem(m_hDlg,IDC_DESTROYFILES_LISTVIEW);
	ListView_SetImageList(hListView,himlSmall,LVSIL_SMALL);
	SetWindowTheme(hListView,_T("Explorer"),NULL);
	ListView_SetExtendedListViewStyleEx(hListView,LVS_EX_DOUBLEBUFFER|LVS_EX_FULLROWSELECT|LVS_EX_GRIDLINES,LVS_EX_DOUBLEBUFFER|LVS_EX_FULLROWSELECT|LVS_EX_GRIDLINES);
	LVCOLUMN lvColumn;
	lvColumn.mask=LVCF_TEXT;
	lvColumn.pszText=_T("File");
	ListView_InsertColumn(hListView,0,&lvColumn);
	lvColumn.pszText=_T("Type");
	ListView_InsertColumn(hListView,1,&lvColumn);
	lvColumn.pszText=_T("Size");
	ListView_InsertColumn(hListView,2,&lvColumn);
	lvColumn.pszText=_T("Date Modified");
	ListView_InsertColumn(hListView,3,&lvColumn);

	int iItem=0;
	for each (auto strFullFilename in m_FullFilenameList)
	{
		TCHAR szFullFilename[MAX_PATH];
		StringCchCopy(szFullFilename,SIZEOF_ARRAY(szFullFilename),strFullFilename.c_str());

		/* TODO: Perform in background thread. */
		SHFILEINFO shfi;
		SHGetFileInfo(szFullFilename,0,&shfi,sizeof(shfi),SHGFI_SYSICONINDEX|SHGFI_TYPENAME);
		LVITEM lvItem;
		lvItem.mask=LVIF_TEXT|LVIF_IMAGE;
		lvItem.iItem=iItem;
		lvItem.iSubItem=0;
		lvItem.pszText=szFullFilename;
		lvItem.iImage=shfi.iIcon;
		ListView_InsertItem(hListView,&lvItem);
		ListView_SetItemText(hListView,iItem,1,shfi.szTypeName);

		TCHAR szFileSize[32];
		WIN32_FILE_ATTRIBUTE_DATA wfad;
		GetFileAttributesEx(szFullFilename,GetFileExInfoStandard,&wfad);
		ULARGE_INTEGER lFileSize={wfad.nFileSizeLow,wfad.nFileSizeHigh};
		FormatSizeString(lFileSize,szFileSize,SIZEOF_ARRAY(szFileSize));
		ListView_SetItemText(hListView,iItem,2,szFileSize);

		TCHAR szDateModified[32];
		CreateFileTimeString(&wfad.ftLastWriteTime,szDateModified,SIZEOF_ARRAY(szDateModified));
		ListView_SetItemText(hListView,iItem,3,szDateModified);

		iItem++;
	}

	ListView_SetColumnWidth(hListView,0,LVSCW_AUTOSIZE_USEHEADER);
	ListView_SetColumnWidth(hListView,1,LVSCW_AUTOSIZE_USEHEADER);
	ListView_SetColumnWidth(hListView,2,LVSCW_AUTOSIZE_USEHEADER);
	ListView_SetColumnWidth(hListView,3,LVSCW_AUTOSIZE_USEHEADER);

	switch (m_uOverwriteMethod)
	{
		case NFileOperations::OVERWRITE_ONEPASS:
			CheckDlgButton(m_hDlg,IDC_DESTROYFILES_RADIO_ONEPASS,BST_CHECKED);
		break;

		case NFileOperations::OVERWRITE_THREEPASS:
			CheckDlgButton(m_hDlg,IDC_DESTROYFILES_RADIO_THREEPASS,BST_CHECKED);
		break;
	}
	RestoreDialogPosition(m_hDlg,true);
	return 0;
}

void CDestroyFilesDialog::GetResizeInformation(CBaseDialog::SizeConstraint &dsc,std::list<CResizableDialog::Control_t> &ControlList)
{
	dsc=CBaseDialog::SIZE_CONSTRAINT_NONE;
	CResizableDialog::Control_t Control;

	Control.iID=IDC_DESTROYFILES_LISTVIEW;
	Control.Type=CResizableDialog::TYPE_RESIZE;
	Control.Constraint=CResizableDialog::CONSTRAINT_NONE;
	ControlList.push_back(Control);

	Control.iID=IDC_GROUP;
	Control.Type=CResizableDialog::TYPE_RESIZE;
	Control.Constraint=CResizableDialog::CONSTRAINT_X;
	ControlList.push_back(Control);

	Control.iID=IDC_GROUP;
	Control.Type=CResizableDialog::TYPE_MOVE;
	Control.Constraint=CResizableDialog::CONSTRAINT_Y;
	ControlList.push_back(Control);

	Control.iID=IDC_DESTROYFILES_RADIO_ONEPASS;
	Control.Type=CResizableDialog::TYPE_MOVE;
	Control.Constraint=CResizableDialog::CONSTRAINT_Y;
	ControlList.push_back(Control);

	Control.iID=IDC_DESTROYFILES_RADIO_THREEPASS;
	Control.Type=CResizableDialog::TYPE_MOVE;
	Control.Constraint=CResizableDialog::CONSTRAINT_Y;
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

BOOL CDestroyFilesDialog::OnCommand(WPARAM wParam,LPARAM lParam)
{
	switch(LOWORD(wParam))
	{
		case IDOK:
			OnOk();
		break;

		case IDCANCEL:
			EndDialog(m_hDlg,0);
		break;
	}
	return 0;
}

BOOL CDestroyFilesDialog::OnDestroy()
{
	DestroyIcon(m_hDialogIcon);
	return 0;
}

void CDestroyFilesDialog::SaveState()
{
	SaveDialogPosition(m_hDlg);
	if (GetDlgButtonStatus(m_hDlg,IDC_DESTROYFILES_RADIO_ONEPASS))
		m_uOverwriteMethod=NFileOperations::OVERWRITE_ONEPASS;
	else
		m_uOverwriteMethod=NFileOperations::OVERWRITE_THREEPASS;
	m_bStateSaved=TRUE;
}

void CDestroyFilesDialog::OnOk()
{
	if (MessageBox(m_hDlg,_T("Are you sure you want to destroy these files?"),NExplorerplusplus::WINDOW_NAME,MB_ICONWARNING|MB_YESNO|MB_DEFBUTTON2)==IDYES)
	{
		int iOverwriteMethod;
		if (GetDlgButtonStatus(m_hDlg,IDC_DESTROYFILES_RADIO_ONEPASS))
			iOverwriteMethod=NFileOperations::OVERWRITE_ONEPASS;
		else
			iOverwriteMethod=NFileOperations::OVERWRITE_THREEPASS;

		/* TODO: Perform in background thread. */
		for each (auto strFullFilename in m_FullFilenameList)
			NFileOperations::DeleteFileSecurely(strFullFilename,iOverwriteMethod);
		EndDialog(m_hDlg,1);	
	}
}

void CDestroyFilesDialog::SaveExtraRegistrySettings(HKEY hKey)
{
	NRegistrySettings::SaveDword(hKey,_T("OverwriteMethod"),m_uOverwriteMethod);
}

void CDestroyFilesDialog::LoadExtraRegistrySettings(HKEY hKey)
{
	NRegistrySettings::ReadDword(hKey,_T("OverwriteMethod"),(LPDWORD)(&m_uOverwriteMethod));
}

void CDestroyFilesDialog::SaveExtraXMLSettings(MSXML2::IXMLDOMDocument *pXMLDom,MSXML2::IXMLDOMElement *pParentNode)
{
	NXMLSettings::AddIntAttribute(pXMLDom,pParentNode,_T("OverwriteMethod"),m_uOverwriteMethod);
}

void CDestroyFilesDialog::DecodeExtraXMLSettings(BSTR bstrName,BSTR bstrValue)
{
	if (lstrcmpi(bstrName,_T("OverwriteMethod"))==0)
		m_uOverwriteMethod=(_wtoi(bstrValue));
}