#ifndef CUSTOMIZECOLORSDIALOG_INCLUDED
#define CUSTOMIZECOLORSDIALOG_INCLUDED

#include <vector>
#include "../Helper/BaseDialog.h"
#include "../Helper/DialogSettings.h"
#include "ColorRuleDialog.h"


class CCustomizeColorsDialog : public CBaseDialog, public CDialogSettings
{
public:

	static CCustomizeColorsDialog& GetClassInstance();
	static CCustomizeColorsDialog& GetClassInstance(HINSTANCE hInstance,int iResource,HWND hParent,std::vector<ColorRule_t> *pColorRuleList);
	~CCustomizeColorsDialog();

protected:

	BOOL OnInitDialog();
	BOOL OnCommand(WPARAM wParam,LPARAM lParam);
	void OnDelete();
	BOOL OnDestroy();
	void OnEdit();
	void OnMove(BOOL bUp);
	void OnNew();
	BOOL OnNotify(NMHDR *pnmhdr);
	void SaveState();
	void GetResizeInformation(CBaseDialog::SizeConstraint &dsc,std::list<CResizableDialog::Control_t> &ControlList);
	void InsertColorRuleIntoListView(HWND hListView,const ColorRule_t &ColorRule,int iIndex);
	void EditColorRule(int iSelected);

private:

	CCustomizeColorsDialog();
	CCustomizeColorsDialog(const CCustomizeColorsDialog&);							// not defined
	CCustomizeColorsDialog& operator=(const CCustomizeColorsDialog&);		// not defined

	HICON	m_hDialogIcon;
	std::vector<ColorRule_t> *m_pColorRuleList;
};

#endif