#ifndef ADVCOMBOBOX
#define ADVCOMBOBOX

#include <list>

class AdvComboBox
{
public:
	AdvComboBox(HWND hParent, int iId);
	~AdvComboBox();

	void AddItem(TCHAR *pItem, const int iPos) const;
	void AddItemList(const std::list<std::wstring> &items, const int iStartPos) const;
	void DeleteAllEntries() const;
	void DeleteEntry(const int iId) const;
	void GetEditText(TCHAR *pBuffer, const int iBufsize) const;
	void SetEditText(const TCHAR *pText) const;
	void SetFocusOnControl() const;
	void SetSelectedItem(const int iId) const;

private:

	int  m_iID;
	HWND m_hParent;
	HWND m_hCB;
	HWND m_hCBEdit;
	HWND m_hCBList;

};

#endif