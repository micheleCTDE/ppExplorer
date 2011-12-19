#ifndef ADVCOMBOBOX
#define ADVCOMBOBOX

#include <list>
#include "../Helper/XMLSettings.h"

class AdvComboBox
{
public:
			 AdvComboBox();
			~AdvComboBox();

	void CancelGUIParameters();
	void InitGUIParameters(HWND hParent, int iId);
	void EnableGUIControl(bool bEnable) const;

	void AddItem(TCHAR *pItem, int iPos, bool bSelect);
	void AddItemOnlyToHistory(TCHAR *pItem);
	void DeleteHistory();
	void DeleteItem(TCHAR *pItem);
	void GetEditText(TCHAR *pBuffer, const int iBufsize) const;
	void SetEditText(const TCHAR *pText) const;
	void SetEditTextFromHistory(const int iPos) const;
	void SetFocusOnControl() const;
	void SetSelectedItem(const int iId) const;

	void LoadFromRegistry(HKEY hKey,const TCHAR *szKeyName,const TCHAR *szEntryName);
	void SaveToRegistry(HKEY hKey,const TCHAR *szKeyName,const TCHAR *szEntryName);
	void LoadFromXML(MSXML2::IXMLDOMDocument *pXMLDom,MSXML2::IXMLDOMElement *pParentNode,TCHAR *szKeyName,TCHAR *szEntryName);
	void SaveToXML(MSXML2::IXMLDOMDocument *pXMLDom,MSXML2::IXMLDOMElement *pParentNode,TCHAR *szKeyName,TCHAR *szEntryName);

private:

	void GUILoadList(const std::list<std::wstring> &items, const int iStartPos) const;

	// GUI parameters
	int  m_iID;
	HWND m_hParent;
	HWND m_hCB;
	HWND m_hCBEdit;
	HWND m_hCBList;

	// Persistent members
	std::list<std::wstring>	m_History;
};

#endif