#include "stdafx.h"
#include "ResizableDialog.h"


CResizableDialog::CResizableDialog(HWND hDlg,const std::list<Control_t> &ControlList)
{
	m_hDlg=hDlg;
	RECT rcDlg;
	RECT rc;
	GetClientRect(m_hDlg,&rcDlg);
	for each (auto Control in ControlList)
	{
		HWND hwnd=GetDlgItem(m_hDlg,Control.iID);
		GetWindowRect(hwnd,&rc);
		MapWindowPoints(HWND_DESKTOP,m_hDlg,(LPPOINT)(&rc),sizeof(RECT)/sizeof(POINT));
		if (Control.iCostraint & RBIT_MOVE)
		{
			Control.iMXMargin=rcDlg.right-rc.left;
			Control.iMYMargin=rcDlg.bottom-rc.top;
		}
		if (Control.iCostraint & RBIT_RESIZE)
		{
			Control.iRXMargin=rcDlg.right-rc.right;
			Control.iRYMargin=rcDlg.bottom-rc.bottom;
		}
		m_Controls.push_back(Control);
	}
}

CResizableDialog::~CResizableDialog()
{
}

void CResizableDialog::UpdateControls(int iWidth,int iHeight)
{
	for each (auto Control in m_Controls)
	{
		HWND hCtrl=GetDlgItem(m_hDlg,Control.iID);
		RECT rc;
		GetWindowRect(hCtrl,&rc);
		MapWindowPoints(HWND_DESKTOP,m_hDlg,(LPPOINT)(&rc),sizeof(RECT)/sizeof(POINT));

		int xPos=(Control.iCostraint & RBIT_MX) ? (iWidth-Control.iMXMargin) : rc.left;
		int yPos=(Control.iCostraint & RBIT_MY) ? (iHeight-Control.iMYMargin) : rc.top;
		int xSize=(Control.iCostraint & RBIT_RX) ? (iWidth-Control.iRXMargin-rc.left) : (rc.right-rc.left);
		int ySize=(Control.iCostraint & RBIT_RY) ? (iHeight-Control.iRYMargin-rc.top) : (rc.bottom-rc.top);
		SetWindowPos(hCtrl,NULL,xPos,yPos,xSize,ySize,SWP_NOZORDER);
	}
}