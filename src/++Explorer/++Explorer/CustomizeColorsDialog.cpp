#include "stdafx.h"
#include "../Helper/Helper.h"
#include "../Helper/ListViewHelper.h"
#include "../Helper/Macros.h"
#include "CustomizeColorsDialog.h"
#include "MainResource.h"

#define REG_CUSTOMIZECOLORS_SETTINGS_KEY		_T("CustomizeColors")


CCustomizeColorsDialog& CCustomizeColorsDialog::GetClassInstance()
{
	static CCustomizeColorsDialog theInstance;
	return theInstance;
}

CCustomizeColorsDialog& CCustomizeColorsDialog::GetClassInstance(HINSTANCE hInstance,int iResource,HWND hParent,std::vector<ColorRule_t> *pColorRuleList)
{
	CCustomizeColorsDialog& ccd=CCustomizeColorsDialog::GetClassInstance();
	ccd.InitDialogParameters(hInstance,iResource,hParent,true);
	ccd.m_pColorRuleList=pColorRuleList;
	return ccd;
}

CCustomizeColorsDialog::CCustomizeColorsDialog() : CDialogSettings(REG_CUSTOMIZECOLORS_SETTINGS_KEY)
{
}

CCustomizeColorsDialog::~CCustomizeColorsDialog()
{
}

BOOL CCustomizeColorsDialog::OnInitDialog()
{
	HIMAGELIST himl=ImageList_Create(16,16,ILC_COLOR32|ILC_MASK,0,48);
	HBITMAP hBitmap=LoadBitmap(GetModuleHandle(0),MAKEINTRESOURCE(IDB_SHELLIMAGES));
	ImageList_Add(himl,hBitmap,NULL);
	m_hDialogIcon=ImageList_GetIcon(himl,SHELLIMAGES_CUSTOMIZECOLORS,ILD_NORMAL);
	SetClassLongPtr(m_hDlg,GCLP_HICONSM,reinterpret_cast<LONG_PTR>(m_hDialogIcon));
	DeleteObject(hBitmap);
	ImageList_Destroy(himl);

	HWND hListView=GetDlgItem(m_hDlg,IDC_LISTVIEW_COLORRULES);
	SetWindowTheme(hListView,_T("Explorer"),NULL);

	ListView_SetExtendedListViewStyleEx(hListView,LVS_EX_DOUBLEBUFFER|LVS_EX_FULLROWSELECT|LVS_EX_GRIDLINES,LVS_EX_DOUBLEBUFFER|LVS_EX_FULLROWSELECT|LVS_EX_GRIDLINES);
	LVCOLUMN lvColumn;
	lvColumn.mask=LVCF_TEXT;
	lvColumn.pszText=_T("Description");
	ListView_InsertColumn(hListView,0,&lvColumn);
	lvColumn.pszText=_T("Filename Pattern");
	ListView_InsertColumn(hListView,1,&lvColumn);
	lvColumn.pszText=_T("Attributes");
	ListView_InsertColumn(hListView,2,&lvColumn);

	RECT rc;
	GetClientRect(hListView,&rc);
	SendMessage(hListView,LVM_SETCOLUMNWIDTH,0,GetRectWidth(&rc)/3);
	SendMessage(hListView,LVM_SETCOLUMNWIDTH,1,GetRectWidth(&rc)/3);
	SendMessage(hListView,LVM_SETCOLUMNWIDTH,2,GetRectWidth(&rc)/3);

	int iItem=0;
	for each (auto ColorRule in *m_pColorRuleList)
		InsertColorRuleIntoListView(hListView,ColorRule,iItem++);
	SetFocus(hListView);
	RestoreDialogPosition(m_hDlg,true);
	return 0;
}

void CCustomizeColorsDialog::GetResizeInformation(CBaseDialog::SizeConstraint &dsc,std::list<CResizableDialog::Control_t> &ControlList)
{
	dsc=CBaseDialog::SIZE_CONSTRAINT_NONE;
	CResizableDialog::Control_t Control;

	Control.iID=IDC_LISTVIEW_COLORRULES;
	Control.Type=CResizableDialog::TYPE_RESIZE;
	Control.Constraint=CResizableDialog::CONSTRAINT_NONE;
	ControlList.push_back(Control);

	Control.iID=IDC_BUTTON_DELETE;
	Control.Type=CResizableDialog::TYPE_MOVE;
	Control.Constraint=CResizableDialog::CONSTRAINT_X;
	ControlList.push_back(Control);

	Control.iID=IDC_BUTTON_MOVEDOWN;
	Control.Type=CResizableDialog::TYPE_MOVE;
	Control.Constraint=CResizableDialog::CONSTRAINT_X;
	ControlList.push_back(Control);

	Control.iID=IDC_BUTTON_MOVEUP;
	Control.Type=CResizableDialog::TYPE_MOVE;
	Control.Constraint=CResizableDialog::CONSTRAINT_X;
	ControlList.push_back(Control);

	Control.iID=IDC_BUTTON_EDIT;
	Control.Type=CResizableDialog::TYPE_MOVE;
	Control.Constraint=CResizableDialog::CONSTRAINT_X;
	ControlList.push_back(Control);

	Control.iID=IDC_BUTTON_NEW;
	Control.Type=CResizableDialog::TYPE_MOVE;
	Control.Constraint=CResizableDialog::CONSTRAINT_X;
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

void CCustomizeColorsDialog::InsertColorRuleIntoListView(HWND hListView,const ColorRule_t &ColorRule,int iIndex)
{
	TCHAR szTemp[512];
	StringCchCopy(szTemp,SIZEOF_ARRAY(szTemp),ColorRule.strDescription.c_str());
	LVITEM lvItem;
	lvItem.mask=LVIF_TEXT;
	lvItem.pszText=szTemp;
	lvItem.iItem=iIndex;
	lvItem.iSubItem=0;
	int iActualIndex=ListView_InsertItem(hListView,&lvItem);
	if(iActualIndex!=-1)
	{
		StringCchCopy(szTemp,SIZEOF_ARRAY(szTemp),ColorRule.strFilterPattern.c_str());
		ListView_SetItemText(hListView,iActualIndex,1,szTemp);
		BuildFileAttributeStringInternal(ColorRule.dwFilterAttributes,szTemp,SIZEOF_ARRAY(szTemp));
		ListView_SetItemText(hListView,iActualIndex,2,szTemp);
	}
}

BOOL CCustomizeColorsDialog::OnCommand(WPARAM wParam,LPARAM lParam)
{
	switch (LOWORD(wParam))
	{
		case IDC_BUTTON_NEW:
			OnNew();
		break;

		case IDC_BUTTON_EDIT:
			OnEdit();
		break;

		case IDC_BUTTON_MOVEUP:
			OnMove(TRUE);
		break;

		case IDC_BUTTON_MOVEDOWN:
			OnMove(FALSE);
		break;

		case IDC_BUTTON_DELETE:
			OnDelete();
		break;

		case IDOK:
			EndDialog(m_hDlg,1);
		break;

		case IDCANCEL:
			EndDialog(m_hDlg,0);
		break;
	}
	return 0;
}

BOOL CCustomizeColorsDialog::OnNotify(NMHDR *pnmhdr)
{
	switch (pnmhdr->code)
	{
		case NM_DBLCLK:
		{
			NMITEMACTIVATE *pnmItem=(NMITEMACTIVATE*)(pnmhdr);
			if (pnmItem->iItem!=-1)
				EditColorRule(pnmItem->iItem);
		}
		break;
	}
	return 0;
}

BOOL CCustomizeColorsDialog::OnDestroy()
{
	DestroyIcon(m_hDialogIcon);
	return 0;
}

void CCustomizeColorsDialog::SaveState()
{
	SaveDialogPosition(m_hDlg);
	m_bStateSaved=TRUE;
}

void CCustomizeColorsDialog::OnNew()
{
	HWND hListView=GetDlgItem(m_hDlg,IDC_LISTVIEW_COLORRULES);
	ColorRule_t ColorRule;
	INT_PTR iRet=CColorRuleDialog::GetClassInstance(GetInstance(),IDD_NEWCOLORRULE,m_hDlg,&ColorRule,FALSE).ShowModalDialog();
	if (iRet==1)
	{
		m_pColorRuleList->push_back(ColorRule);
		int nItems=ListView_GetItemCount(hListView);
		InsertColorRuleIntoListView(hListView,ColorRule,nItems);
	}
	SetFocus(m_hDlg);
}

void CCustomizeColorsDialog::OnEdit()
{
	HWND hListView=GetDlgItem(m_hDlg,IDC_LISTVIEW_COLORRULES);
	int iSelected=ListView_GetNextItem(hListView,-1,LVNI_ALL|LVNI_SELECTED);
	if (iSelected!=-1)
		EditColorRule(iSelected);
	SetFocus(m_hDlg);
}

void CCustomizeColorsDialog::EditColorRule(int iSelected)
{
	INT_PTR iRet=CColorRuleDialog::GetClassInstance(GetInstance(),IDD_NEWCOLORRULE,m_hDlg,&(*m_pColorRuleList)[iSelected],TRUE).ShowModalDialog();
	if (iRet==1)
	{
		HWND hListView=GetDlgItem(m_hDlg,IDC_LISTVIEW_COLORRULES);
		ListView_SetItemText(hListView,iSelected,0,(TCHAR*)((*m_pColorRuleList)[iSelected].strDescription.c_str()));
		ListView_SetItemText(hListView,iSelected,1,(TCHAR*)((*m_pColorRuleList)[iSelected].strFilterPattern.c_str()));
		TCHAR szTemp[512];
		BuildFileAttributeStringInternal((*m_pColorRuleList)[iSelected].dwFilterAttributes,szTemp,SIZEOF_ARRAY(szTemp));
		ListView_SetItemText(hListView,iSelected,2,(TCHAR*)((*m_pColorRuleList)[iSelected].dwFilterAttributes,szTemp,SIZEOF_ARRAY(szTemp)));
	}
}

void CCustomizeColorsDialog::OnMove(BOOL bUp)
{
	HWND hListView=GetDlgItem(m_hDlg,IDC_LISTVIEW_COLORRULES);
	int iSelected=ListView_GetNextItem(hListView,-1,LVNI_SELECTED);
	if (iSelected!=-1)
	{
		int iSwap;
		if (bUp)
		{
			if (iSelected==0)
				return;
			iSwap=iSelected-1;
		}
		else
		{
			if (iSelected==(int)(m_pColorRuleList->size()-1))
				return;
			iSwap=iSelected+1;
		}
		auto itrSelected=m_pColorRuleList->begin();
		std::advance(itrSelected,iSelected);
		auto itrSwap=m_pColorRuleList->begin();
		std::advance(itrSwap,iSwap);
		std::iter_swap(itrSelected,itrSwap);
		NListView::SwapItemsNolParam(hListView,iSelected,iSwap);
	}
}

void CCustomizeColorsDialog::OnDelete()
{
	HWND hListView=GetDlgItem(m_hDlg,IDC_LISTVIEW_COLORRULES);
	int iSelected=ListView_GetNextItem(hListView,-1,LVNI_SELECTED);
	if (iSelected!=-1)
	{
		int iRes=MessageBox(m_hDlg,_T("Are you sure you want to delete this color rule?"),NExplorerplusplus::WINDOW_NAME,MB_YESNO|MB_ICONINFORMATION|MB_DEFBUTTON2);
		if (iRes==IDYES)
		{
			int nItems=(int)(m_pColorRuleList->size());
			std::vector<ColorRule_t>::iterator itr=m_pColorRuleList->begin();
			std::advance(itr,iSelected);
			m_pColorRuleList->erase(itr);
			ListView_DeleteItem(hListView,iSelected);
			if (iSelected==nItems-1)
				iSelected--;
			NListView::SelectItem(hListView,iSelected,TRUE);
		}
		SetFocus(hListView);
	}
}
