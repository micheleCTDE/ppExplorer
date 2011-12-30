#ifndef BASEDIALOG_INCLUDED
#define BASEDIALOG_INCLUDED

#include <list>

// Resize constraints and types
#define	RBIT_MX			0x0001
#define	RBIT_MY			0x0002
#define	RBIT_RX			0x0010
#define	RBIT_RY			0x0020
#define	RBIT_MOVE		0x0100
#define	RBIT_RESIZE 0x0200
#define RBIT_DLG_X  0x01
#define RBIT_DLG_Y  0x02

struct CResizableControl
{
	int	iID;
	int iConstraint;
	int	iMXMargin;
	int	iMYMargin;
	int	iRXMargin;
	int	iRYMargin;

	CResizableControl() {}
	CResizableControl(int ID, int Constraint);
};

class CBaseDialog
{
	friend INT_PTR CALLBACK BaseDialogProcStub(HWND hDlg,UINT uMsg,WPARAM wParam,LPARAM lParam);

public:

	CBaseDialog();
	~CBaseDialog();

	INT_PTR		ShowModalDialog();
	HWND			ShowModelessDialog();
	BOOL			m_bShowingModelessDialog;
	HWND			m_hDlg;

protected:

	HINSTANCE		GetInstance() const;

	virtual void InitDialogParameters(HINSTANCE hInstance,int iResource,HWND hParent,bool bResizable);
	virtual BOOL OnInitDialog();
	virtual BOOL OnAppCommand(HWND hwnd,UINT uCmd,UINT uDevice,DWORD dwKeys);
	virtual INT_PTR	OnCtlColorStatic(HWND hwnd,HDC hdc);
	virtual INT_PTR	OnCtlColorEdit(HWND hwnd,HDC hdc);
	virtual BOOL OnCommand(WPARAM wParam,LPARAM lParam);
	virtual BOOL OnClose();
	virtual BOOL OnDestroy();
	virtual BOOL OnNcDestroy();
	virtual BOOL OnNotify(NMHDR *pnmhdr);
	virtual BOOL OnGetMinMaxInfo(LPMINMAXINFO pmmi);
	virtual void OnPrivateMessage(UINT uMsg,WPARAM wParam,LPARAM lParam); // Private messages range WM_APP (0x8000) - 0xBFFF
	virtual BOOL OnSize(int iType,int iWidth,int iHeight);
	virtual BOOL OnTimer(int iTimerID);
	virtual void SaveState();

	virtual void GetResizeInformation(int &dsc,std::list<CResizableControl> &ControlList);
					void AddResizableControls();
					void UpdateControls(int iWidth,int iHeight);

	HWND	m_hParent;

private:

	INT_PTR CALLBACK	BaseDialogProc(HWND hDlg,UINT uMsg,WPARAM wParam,LPARAM lParam);

	HINSTANCE	m_hInstance;
	int				m_iResource;

	/* Used only with resizable dialogs. */
	bool			m_bResizable;
	int				m_dsc;
	int				m_iMinWidth;
	int				m_iMinHeight;
	std::list<CResizableControl> m_ResizableControls;
};

#endif