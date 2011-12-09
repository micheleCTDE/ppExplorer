#include "StdAfx.h"
#include "AdvComboBox.h"
#include "Macros.h"


AdvComboBox::AdvComboBox(HWND hParent, int iId) : m_hParent(hParent), m_iID(iId)
{
	m_hCB=GetDlgItem(m_hParent,m_iID);
	m_hCBEdit=(HWND)(SendMessage(m_hCB,CBEM_GETEDITCONTROL,0,0));
	m_hCBList=(HWND)(SendMessage(m_hCB,CBEM_GETCOMBOCONTROL,0,0));
}

AdvComboBox::~AdvComboBox(void)
{
}

void AdvComboBox::GetEditText(TCHAR *pBuffer, const int iBufsize) const
{
	COMBOBOXEXITEM cbi;
	cbi.mask=CBEIF_TEXT;
	cbi.iItem=-1;
	cbi.pszText=pBuffer;
	cbi.cchTextMax=iBufsize;
	SendMessage(m_hCB,CBEM_GETITEM,0,(LPARAM)(&cbi));
}

void AdvComboBox::SetEditText(const TCHAR *pText) const
{
	COMBOBOXEXITEM cbi;
	cbi.mask=CBEIF_TEXT;
	cbi.iItem=-1;
	cbi.pszText=(TCHAR*)pText;
	SendMessage(m_hCB,CBEM_SETITEM,0,(LPARAM)(&cbi));
}

void AdvComboBox::AddItem(TCHAR *pItem, const int iPos) const
{
	COMBOBOXEXITEM cbi;
	cbi.mask=CBEIF_TEXT;
	cbi.iItem=iPos;
	cbi.pszText=pItem;
	SendMessage(m_hCB,CBEM_INSERTITEM,0,(LPARAM)(&cbi));
}

void AdvComboBox::AddItemList(const std::list<std::wstring> &items, const int iStartPos) const
{
	TCHAR szDirectory[MAX_PATH*2];
	COMBOBOXEXITEM cbi;
	cbi.mask=CBEIF_TEXT;
	cbi.pszText=szDirectory;
	int iItem=iStartPos;
	for each(auto item in items)
	{
		StringCchCopy(szDirectory,SIZEOF_ARRAY(szDirectory),item.c_str());
		cbi.iItem=iItem++;
		SendMessage(m_hCB,CBEM_INSERTITEM,0,(LPARAM)(&cbi));
	}
}

void AdvComboBox::SetSelectedItem(const int iId) const
{
	ComboBox_SetCurSel(m_hCBList,iId);
}

void AdvComboBox::DeleteAllEntries() const
{
	int nRes=(int)(SendMessage(m_hCBList,CBEM_DELETEITEM,0,0));
	while (nRes!=CB_ERR && nRes>0)
		nRes=(int)(SendMessage(m_hCBList,CBEM_DELETEITEM,0,0));
}

void AdvComboBox::DeleteEntry(const int iId) const
{
	SendMessage(m_hCBList,CBEM_DELETEITEM,iId,0);
}

void AdvComboBox::SetFocusOnControl() const
{
	SetFocus(m_hCB);
}