#ifndef CONTEXTMENUMANAGER_INCLUDED
#define CONTEXTMENUMANAGER_INCLUDED

#include <list>
#include <ShObjIdl.h>
#include "ShellHelper.h"
#include "StatusBar.h"

enum ContextMenuTypes
{
	CMT_DIRECTORY_BACKGROUND_HANDLERS,
	CMT_DRAGDROP_HANDLERS
};

class CContextMenuManager
{
	friend LRESULT CALLBACK ContextMenuHookProc(HWND hwnd,UINT Msg,WPARAM wParam,
	LPARAM lParam,UINT_PTR uIdSubclass,DWORD_PTR dwRefData);

public:

	CContextMenuManager(ContextMenuTypes ContextMenuType,LPCITEMIDLIST pidlDirectory,IDataObject *pDataObject,IUnknown *pUnkSite);
	~CContextMenuManager();

	bool ShowMenu(HWND hwnd,HMENU hMenu,UINT uIDPrevious,UINT uMinID,UINT uMaxID,const POINT &pt,CStatusBar &StatusBar);

private:

	struct MenuHandler_t
	{
		// Note that only ONE of these should be used at any one time
		IContextMenu3	*pContextMenu3;
		IContextMenu2	*pContextMenu2;
		IContextMenu	*pContextMenu;
		IContextMenu	*pContextMenuActual;

		UINT			uStartID;
		UINT			uEndID;
	};

	static const int	CONTEXT_MENU_SUBCLASS_ID = 1;

	void	AddMenuEntries(HMENU hMenu,UINT uIDPrevious,int iMinID,int iMaxID);
	HRESULT	HandleMenuMessage(UINT uMsg,WPARAM wParam,LPARAM lParam,LRESULT &lRes);
	HRESULT	GetMenuHelperText(UINT uID,TCHAR *szText,UINT cchMax);
	void	InvokeMenuEntry(HWND hwnd,UINT uCmd);

	int		GetMenuItemPos(HMENU hMenu,UINT uID);

	std::list<ContextMenuHandler_t>	m_ContextMenuHandlers;
	std::list<MenuHandler_t>		m_MenuHandlers;

	UINT							m_uMinID;
	UINT							m_uMaxID;
	CStatusBar						*m_pStatusBar;
};

#endif