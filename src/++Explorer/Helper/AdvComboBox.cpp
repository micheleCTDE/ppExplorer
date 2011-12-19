#include "StdAfx.h"
#include "AdvComboBox.h"
#include "Macros.h"
#include <algorithm>

#define STR_NUMBER_OF_ENTRIES  _T("__Number_of_entries__")

AdvComboBox::AdvComboBox(void) : m_hParent(NULL), m_iID(0), m_hCB(NULL), m_hCBEdit(NULL), m_hCBList(NULL)
{
}

AdvComboBox::~AdvComboBox(void)
{
}

void AdvComboBox::InitGUIParameters(HWND hParent, int iId)
{
	m_hParent=hParent;
	m_iID=iId;
	m_hCB=GetDlgItem(m_hParent,m_iID);
	m_hCBEdit=(HWND)(SendMessage(m_hCB,CBEM_GETEDITCONTROL,0,0));
	m_hCBList=(HWND)(SendMessage(m_hCB,CBEM_GETCOMBOCONTROL,0,0));
	GUILoadList(m_History,0);
	SetSelectedItem(0);
	SetEditTextFromHistory(0);
}

void AdvComboBox::CancelGUIParameters()
{
	m_hParent=NULL;
	m_iID=0;
	m_hCB=NULL;
	m_hCBEdit=NULL;
	m_hCBList=NULL;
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

void AdvComboBox::SetEditTextFromHistory(const int iPos) const
{
	if (m_History.empty() || iPos<0 || iPos>=m_History.size())
		SetEditText(EMPTY_STRING);
	else
	{
		TCHAR szText[MAX_PATH*2];
		COMBOBOXEXITEM cbi;
		cbi.mask=CBEIF_TEXT;
		cbi.iItem=iPos;
		cbi.pszText=szText;
		cbi.cchTextMax=MAX_PATH*2;
		SendMessage(m_hCB,CBEM_GETITEM,0,(LPARAM)(&cbi));
		SetEditText(szText);
	}
}

void AdvComboBox::AddItemOnlyToHistory(TCHAR *pItem)
{
	auto itr=std::find(m_History.begin(),m_History.end(),pItem);
	if (itr==m_History.end())
		m_History.push_back(pItem);
}

void AdvComboBox::AddItem(TCHAR *pItem, int iPos, bool bSelect)
{
	if (lstrcmp(pItem,EMPTY_STRING)==0)
		return;

	DeleteItem(pItem); // Remove old entry if exists

	if (m_History.empty() || iPos<0)
	{
		iPos=0;
		m_History.push_front(pItem);
	}
	else
	{
		if (iPos>m_History.size())
			iPos=(int)m_History.size();

		auto itr=m_History.begin();
		for (int i=0; i<iPos; i++)
			itr++;
		m_History.insert(itr,pItem);
	}

	COMBOBOXEXITEM cbi;
	cbi.mask=CBEIF_TEXT;
	cbi.iItem=iPos;
	cbi.pszText=pItem;
	SendMessage(m_hCB,CBEM_INSERTITEM,0,(LPARAM)(&cbi));

	if (bSelect)
		SetSelectedItem(iPos);
}

void AdvComboBox::GUILoadList(const std::list<std::wstring> &items, const int iStartPos) const
{
	TCHAR szDirectory[MAX_PATH*2];
	COMBOBOXEXITEM cbi;
	cbi.mask=CBEIF_TEXT;
	cbi.pszText=szDirectory;
	int iItem=iStartPos;
	for each (auto item in items)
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

void AdvComboBox::DeleteHistory()
{
	m_History.clear();
	int nRes=(int)(SendMessage(m_hCBList,CBEM_DELETEITEM,0,0));
	while (nRes!=CB_ERR && nRes>0)
		nRes=(int)(SendMessage(m_hCBList,CBEM_DELETEITEM,0,0));
}

void AdvComboBox::DeleteItem(TCHAR *pItem)
{
	if (!m_History.empty())
	{
		int j=0;
		for (auto itr=m_History.begin(); itr!=m_History.end(); itr++)
		{
			if (lstrcmp(pItem,itr->c_str())==0)
			{
				m_History.erase(itr);
				SendMessage(m_hCBList,CBEM_DELETEITEM,j,0);
				break;
			}
			++j;
		}
	}
}

void AdvComboBox::EnableGUIControl(bool bEnable) const
{
	EnableWindow(m_hCB,bEnable);
}

void AdvComboBox::SetFocusOnControl() const
{
	SetFocus(m_hCB);
}

void AdvComboBox::SaveToRegistry(HKEY hKey,const TCHAR *szKeyName,const TCHAR *szEntryName)
{
	RegDeleteKey(hKey,szKeyName);  // Delete old entries

	HKEY hTempKey;
	if (RegCreateKeyEx(hKey,szKeyName,0,NULL,REG_OPTION_NON_VOLATILE,KEY_WRITE,NULL,&hTempKey,NULL)==ERROR_SUCCESS)
	{
		// Save history
		TCHAR szItemKey[128];
		int i=0;
		for each (auto entry in m_History)
		{
			StringCchPrintf(szItemKey,SIZEOF_ARRAY(szItemKey),_T("%s%03d"),szEntryName,i);
			if (RegSetValueEx(hTempKey,szItemKey,0,REG_SZ,(const BYTE*)(entry.c_str()),(DWORD)(entry.size())*sizeof(TCHAR))!=ERROR_SUCCESS)
				break;
			i++; 
		}
		// Save number of history elements
		DWORD iHistSize=(DWORD)(m_History.size());
		RegSetValueEx(hTempKey,STR_NUMBER_OF_ENTRIES,0,REG_DWORD,(const BYTE*)(&iHistSize),sizeof(iHistSize));
		RegCloseKey(hTempKey);
	}
}

void AdvComboBox::LoadFromRegistry(HKEY hKey,const TCHAR *szKeyName,const TCHAR *szEntryName)
{
	HKEY hTempKey;
	if (RegCreateKeyEx(hKey,szKeyName,0,NULL,REG_OPTION_NON_VOLATILE,KEY_READ,NULL,&hTempKey,NULL)==ERROR_SUCCESS)
	{
		// First read number of entries stored
		DWORD dwSize=sizeof(DWORD), dwNumEntries;
		if (RegQueryValueEx(hTempKey,STR_NUMBER_OF_ENTRIES,0,0,(LPBYTE)(&dwNumEntries),&dwSize)!=ERROR_SUCCESS)
			return;
		int iNumEntries=(int)(dwNumEntries);
		// Now read up to 'iNumEntries' entries
		TCHAR szItemKey[128];
		TCHAR szTemp[MAX_PATH*2*2];
		DWORD	dwType;
		for (int i=0; i<iNumEntries; i++)
		{
			StringCchPrintf(szItemKey,SIZEOF_ARRAY(szItemKey),_T("%s%03d"),szEntryName,i);
			dwSize=SIZEOF_ARRAY(szTemp);
			if (RegQueryValueEx(hTempKey,szItemKey,0,&dwType,(LPBYTE)(szTemp),&dwSize)==ERROR_SUCCESS)
				AddItemOnlyToHistory(szTemp);
		}
		RegCloseKey(hTempKey);
	}
}

void AdvComboBox::SaveToXML(MSXML2::IXMLDOMDocument *pXMLDom,MSXML2::IXMLDOMElement *pParentNode,TCHAR *szKeyName,TCHAR *szEntryName)
{
	NXMLSettings::AddStringListToNode(pXMLDom,pParentNode,szKeyName,szEntryName,m_History);
}