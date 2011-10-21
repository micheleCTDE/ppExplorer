#ifndef DRIVESTOOLBAR_INCLUDED
#define DRIVESTOOLBAR_INCLUDED

#include "++Explorer.h"

class CDrivesToolbar
{
public:

					CDrivesToolbar(HWND hParent,DWORD dwStyle,DWORD dwExStyle,int iIDStart,int iIDEnd,Explorerplusplus *pexpp);
				 ~CDrivesToolbar();

	void		InsertDrives();
	void		InsertDrive(const TCHAR *szDrive);
	void		RemoveDrive(const TCHAR *szDrive);
	LRESULT	OnCommand(WPARAM wParam,LPARAM lParam);
	void		OnGetInfoTip(NMTBGETINFOTIP *pnmtbgit);
	bool		HandleRClick(LPNMHDR pnmh,LPNMMOUSE pnmm);

	inline  const HWND GetHWND() const;

	friend LRESULT CALLBACK DrivesToolbarProcStub(HWND hwnd,UINT uMsg,WPARAM wParam,LPARAM lParam,UINT_PTR uIdSubclass,DWORD_PTR dwRefData);

	LRESULT CALLBACK DrivesToolbarProc(HWND hwnd,UINT uMsg,WPARAM wParam,LPARAM lParam);

private:

	HWND		m_hParent;
	HWND		m_hToolbar;
	int 		m_iIDStart;
	int 		m_iIDEnd;
	int			m_nDrivesInToolbar;
	Explorerplusplus *m_pexpp;
};


const HWND CDrivesToolbar::GetHWND() const
{
	return m_hToolbar;
}

#endif