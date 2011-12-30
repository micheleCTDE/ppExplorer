#include "stdafx.h"
#include <unordered_map>
#include "BaseDialog.h"
#include "Helper.h"


static std::tr1::unordered_map<HWND,CBaseDialog*>	g_WindowMap;

CResizableControl::CResizableControl(int ID, int Constraint) : 
					iID(ID),iConstraint(Constraint),iMXMargin(0),iMYMargin(0),iRXMargin(0),iRYMargin(0)
{
}

INT_PTR CALLBACK BaseDialogProcStub(HWND hDlg,UINT uMsg,WPARAM wParam,LPARAM lParam)
{
	switch(uMsg)
	{
		case WM_INITDIALOG:
		{
			/* Store a mapping between window handlesand objects. This must be done, as each
			dialog is managed by a separate object, but all window calls come through this function.
			Since two or more dialogs may beshown at once (as a dialog can be modeless), this function needs to be able
			to send the specified messages to thecorrect object. May also use thunks - see
			http://www.hackcraft.net/cpp/windowsThunk/ */
			g_WindowMap.insert(std::tr1::unordered_map<HWND,CBaseDialog *>::
				value_type(hDlg,reinterpret_cast<CBaseDialog *>(lParam)));
		}
		break;
	}

	auto itr=g_WindowMap.find(hDlg);
	if (itr!=g_WindowMap.end())
		return itr->second->BaseDialogProc(hDlg,uMsg,wParam,lParam);

	return 0;
}

INT_PTR CALLBACK CBaseDialog::BaseDialogProc(HWND hDlg,UINT uMsg,WPARAM wParam,LPARAM lParam)
{
	/* Private message? */
	if (uMsg>WM_APP && uMsg<0xBFFF)
	{
		OnPrivateMessage(uMsg,wParam,lParam);
		return 0;
	}

	switch(uMsg)
	{
		case WM_INITDIALOG:
			m_hDlg=hDlg;

			if (m_bResizable)
			{
				RECT rcMain;
				GetWindowRect(m_hDlg,&rcMain);

				/* Assume that the current width and height of the dialog are the minimum width and height.
				Note that at this point, the dialog has NOT been initialized in any way, so it will not
				have had a chance to be resized yet. */
				m_iMinWidth=GetRectWidth(&rcMain);
				m_iMinHeight=GetRectHeight(&rcMain);
				AddResizableControls();
			}
			return OnInitDialog();
			break;

		case WM_CTLCOLORSTATIC:
			return OnCtlColorStatic((HWND)(lParam),(HDC)(wParam));
			break;

		case WM_CTLCOLOREDIT:
			return OnCtlColorEdit((HWND)(lParam),(HDC)(wParam));
			break;

		case WM_APPCOMMAND:
			return OnAppCommand((HWND)(wParam),GET_APPCOMMAND_LPARAM(lParam),GET_DEVICE_LPARAM(lParam),GET_KEYSTATE_LPARAM(lParam));
			break;

		case WM_TIMER:
			return OnTimer((int)(wParam));
			break;

		case WM_COMMAND:
			return OnCommand(wParam,lParam);
			break;

		case WM_NOTIFY:
			if (((NMHDR*)(lParam))->code==LVN_ENDSCROLL)
			{	
				OSVERSIONINFO VersionInfo;
				VersionInfo.dwOSVersionInfoSize=sizeof(VersionInfo);
				GetVersionEx(&VersionInfo);

				/* Automatic fix for KB813791 (gridlines draw incorrectly on Windows XP). */
				if (VersionInfo.dwMajorVersion==WINDOWS_XP_MAJORVERSION)
				{
					InvalidateRect(((NMHDR*)lParam)->hwndFrom,NULL,TRUE);
					UpdateWindow(((NMHDR*)lParam)->hwndFrom);
				}
			}
			else
				return OnNotify((LPNMHDR)(lParam));
		break;

		case WM_GETMINMAXINFO:
			if (m_bResizable)
			{
				LPMINMAXINFO pmmi=(LPMINMAXINFO)(lParam);
				pmmi->ptMinTrackSize.x=m_iMinWidth;
				pmmi->ptMinTrackSize.y=m_iMinHeight;
				if (m_dsc & RBIT_DLG_X)
					pmmi->ptMaxTrackSize.x=m_iMinWidth;
				if (m_dsc & RBIT_DLG_Y)
					pmmi->ptMaxTrackSize.y=m_iMinHeight;
				return 0;
			}

			return OnGetMinMaxInfo((LPMINMAXINFO)(lParam));
			break;

		case WM_SIZE:
			if (m_bResizable)
			{
				UpdateControls(LOWORD(lParam),HIWORD(lParam));
				return 0;
			}
			return OnSize((int)(wParam),LOWORD(lParam),HIWORD(lParam));
			break;

		case WM_CLOSE:
			return OnClose();
			break;

		case WM_DESTROY:
			{
				BOOL bRes=OnDestroy();
				// Within WM_DESTROY, all child windows still exist
				SaveState();
				m_hDlg=NULL;
				return bRes;
			}
			break;

		case WM_NCDESTROY:
			g_WindowMap.erase(g_WindowMap.find(hDlg));
			return OnNcDestroy();
			break;
	}

	return 0;
}

CBaseDialog::CBaseDialog()
{
	m_hInstance=NULL;
	m_iResource=0;
	m_hParent=NULL;
	m_bResizable=true;
	m_bShowingModelessDialog=FALSE;
	m_hDlg=NULL;
}

CBaseDialog::~CBaseDialog()
{
}

void CBaseDialog::InitDialogParameters(HINSTANCE hInstance,int iResource,HWND hParent,bool bResizable)
{
	m_hInstance=hInstance;
	m_iResource=iResource;
	m_hParent=hParent;
	m_bResizable=bResizable;
}

HINSTANCE CBaseDialog::GetInstance() const
{
	return m_hInstance;
}

INT_PTR CBaseDialog::ShowModalDialog()
{
	// Explicitly disallow the creation of another dialog from this object while a modeless dialog is been shown
	if (m_bShowingModelessDialog)
		return -1;

	return DialogBoxParam(m_hInstance,MAKEINTRESOURCE(m_iResource),m_hParent,BaseDialogProcStub,(LPARAM)(this));
}

HWND CBaseDialog::ShowModelessDialog()
{
	if (m_bShowingModelessDialog)
		return NULL;

	HWND hDlg=CreateDialogParam(m_hInstance,MAKEINTRESOURCE(m_iResource),m_hParent,BaseDialogProcStub,(LPARAM)(this));
	if (hDlg)
		m_bShowingModelessDialog=TRUE;

	return hDlg;
}

BOOL CBaseDialog::OnInitDialog()
{
	return TRUE;
}

BOOL CBaseDialog::OnTimer(int iTimerID)
{
	return 0;
}

INT_PTR CBaseDialog::OnCtlColorStatic(HWND hwnd,HDC hdc)
{
	return 0;
}

INT_PTR CBaseDialog::OnCtlColorEdit(HWND hwnd,HDC hdc)
{
	return 0;
}

BOOL CBaseDialog::OnAppCommand(HWND hwnd,UINT uCmd,UINT uDevice,DWORD dwKeys)
{
	return 0;
}

BOOL CBaseDialog::OnCommand(WPARAM wParam,LPARAM lParam)
{
	return 1;
}

BOOL CBaseDialog::OnNotify(NMHDR *pnmhdr)
{
	return 0;
}

BOOL CBaseDialog::OnGetMinMaxInfo(LPMINMAXINFO pmmi)
{
	return 0;
}

BOOL CBaseDialog::OnSize(int iType,int iWidth,int iHeight)
{
	return 0;
}

BOOL CBaseDialog::OnClose()
{
	return 0;
}

BOOL CBaseDialog::OnDestroy()
{
	return 0;
}

BOOL CBaseDialog::OnNcDestroy()
{
	return 0;
}

void CBaseDialog::SaveState()
{
}

void CBaseDialog::OnPrivateMessage(UINT uMsg,WPARAM wParam,LPARAM lParam)
{

}

void CBaseDialog::GetResizeInformation(int &dsc,std::list<CResizableControl> &ControlList)
{

}

void CBaseDialog::AddResizableControls()
{
	std::list<CResizableControl> ControlList;
	m_dsc=0;
	GetResizeInformation(m_dsc,ControlList);

	RECT rcDlg;
	RECT rc;
	GetClientRect(m_hDlg,&rcDlg);
	for each (auto Control in ControlList)
	{
		HWND hwnd=GetDlgItem(m_hDlg,Control.iID);
		GetWindowRect(hwnd,&rc);
		MapWindowPoints(HWND_DESKTOP,m_hDlg,(LPPOINT)(&rc),sizeof(RECT)/sizeof(POINT));
		if (Control.iConstraint & RBIT_MOVE)
		{
			Control.iMXMargin=rcDlg.right-rc.left;
			Control.iMYMargin=rcDlg.bottom-rc.top;
		}
		if (Control.iConstraint & RBIT_RESIZE)
		{
			Control.iRXMargin=rcDlg.right-rc.right;
			Control.iRYMargin=rcDlg.bottom-rc.bottom;
		}
		m_ResizableControls.push_back(Control);
	}
}

void CBaseDialog::UpdateControls(int iWidth,int iHeight)
{
	for each (auto Control in m_ResizableControls)
	{
		HWND hCtrl=GetDlgItem(m_hDlg,Control.iID);
		RECT rc;
		GetWindowRect(hCtrl,&rc);
		MapWindowPoints(HWND_DESKTOP,m_hDlg,(LPPOINT)(&rc),sizeof(RECT)/sizeof(POINT));

		int xPos=(Control.iConstraint & RBIT_MX) ? (iWidth-Control.iMXMargin) : rc.left;
		int yPos=(Control.iConstraint & RBIT_MY) ? (iHeight-Control.iMYMargin) : rc.top;
		int xSize=(Control.iConstraint & RBIT_RX) ? (iWidth-Control.iRXMargin-rc.left) : (rc.right-rc.left);
		int ySize=(Control.iConstraint & RBIT_RY) ? (iHeight-Control.iRYMargin-rc.top) : (rc.bottom-rc.top);
		SetWindowPos(hCtrl,NULL,xPos,yPos,xSize,ySize,SWP_NOZORDER);
	}
}