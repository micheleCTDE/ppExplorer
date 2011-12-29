#ifndef RESIZABLEDIALOG_INCLUDED
#define RESIZABLEDIALOG_INCLUDED

#include <list>

// Resize constraints and types
#define	RBIT_MX			0x0001
#define	RBIT_MY			0x0002
#define	RBIT_RX			0x0010
#define	RBIT_RY			0x0020
#define	RBIT_MOVE		0x0100
#define	RBIT_RESIZE 0x0200

class CResizableDialog
{
public:

	struct Control_t
	{
		int	iID;
		int iCostraint;
		int	iMXMargin;
		int	iMYMargin;
		int	iRXMargin;
		int	iRYMargin;
	};

	CResizableDialog(HWND hDlg,const std::list<Control_t> &ControlList);
	~CResizableDialog();

	void UpdateControls(int iWidth,int iHeight);

private:

	HWND m_hDlg;
	std::list<Control_t> m_Controls;
};

#endif