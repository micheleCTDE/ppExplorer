#ifndef STATUSBAR_INCLUDED
#define STATUSBAR_INCLUDED

#include <list>
#include <string>

class CStatusBar
{
public:

	CStatusBar(HWND hwnd);
	~CStatusBar();

private:

	HWND			m_hwnd;
};

#endif