#ifndef ADVCOMBOBOX
#define ADVCOMBOBOX

#include <list>

class AdvComboBox
{
public:
			 AdvComboBox();
			~AdvComboBox();
	void InitGUIParameters(HWND hParent, int iId);
	void CancelGUIParameters();

	void AddItem(TCHAR *pItem, int iPos);
	void DeleteHistory();
	void DeleteItem(TCHAR *pItem);
	void GetEditText(TCHAR *pBuffer, const int iBufsize) const;
	void SetEditText(const TCHAR *pText) const;
	void SetFocusOnControl() const;
	void SetSelectedItem(const int iId) const;

	void LoadFromRegistry(HKEY hKey,const TCHAR *szKeyName,const TCHAR *szEntryName);
	void SaveToRegistry(HKEY hKey,const TCHAR *szKeyName,const TCHAR *szEntryName);

	// Persistent members
	std::list<std::wstring>	m_History;

private:

	void GUILoadList(const std::list<std::wstring> &items, const int iStartPos) const;

	// GUI parameters
	int  m_iID;
	HWND m_hParent;
	HWND m_hCB;
	HWND m_hCBEdit;
	HWND m_hCBList;

};

#endif