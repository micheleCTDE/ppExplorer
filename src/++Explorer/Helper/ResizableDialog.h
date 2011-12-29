#ifndef RESIZABLEDIALOG_INCLUDED
#define RESIZABLEDIALOG_INCLUDED

#include <list>

class CResizableDialog
{
public:

	enum ControlType
	{
		TYPE_MOVE,
		TYPE_RESIZE
	};

	enum ControlConstraint
	{
		CONSTRAINT_NONE,
		CONSTRAINT_X,
		CONSTRAINT_Y
	};

	struct Control_t
	{
		int					iID;
		ControlType			Type;
		ControlConstraint	Constraint;
	};

	CResizableDialog(HWND hDlg,const std::list<Control_t> &ControlList);
	~CResizableDialog();

	void	UpdateControls(int iWidth,int iHeight);

private:

	struct ControlInternal_t
	{
		int					iID;
		ControlType			Type;
		ControlConstraint	Constraint;

		int					iWidthDelta;
		int					iHeightDelta;
	};

	HWND	m_hDlg;
	std::list<ControlInternal_t> m_ControlList;
};

#endif