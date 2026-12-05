#ifndef HOLDERWINDOW_INCLUDED
#define HOLDERWINDOW_INCLUDED

#define WM_USER_HOLDERRESIZED		WM_APP+300

HWND	CreateHolderWindow(HWND hParent,UINT uStyle);

class CHolderWindow
{
public:

	CHolderWindow(HWND hHolder);
	~CHolderWindow();

	LRESULT CALLBACK	HolderWndProc(HWND hwnd,UINT msg,WPARAM wParam,LPARAM lParam);

private:

	void	OnHolderWindowLButtonDown(LPARAM lParam);
	void	OnHolderWindowLButtonUp();
	int		OnHolderWindowMouseMove(LPARAM lParam);


	HWND	m_hHolder;
	BOOL	m_bHolderResizing;
};

#endif