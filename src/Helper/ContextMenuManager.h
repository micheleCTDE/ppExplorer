#ifndef CONTEXTMENUMANAGER_INCLUDED
#define CONTEXTMENUMANAGER_INCLUDED

#include <list>
#include <ShObjIdl.h>
#include "ShellHelper.h"

#define CONTEXT_MENU_SUBCLASS_ID		1

class CContextMenuManager
{
	friend LRESULT CALLBACK ContextMenuHookProc(HWND hwnd,UINT Msg,WPARAM wParam,
	LPARAM lParam,UINT_PTR uIdSubclass,DWORD_PTR dwRefData);

public:

	enum ContextMenuType_t
	{
		CONTEXT_MENU_TYPE_BACKGROUND,
		CONTEXT_MENU_TYPE_DRAG_AND_DROP
	};

	CContextMenuManager(ContextMenuType_t ContextMenuType,LPCITEMIDLIST pidlDirectory,IDataObject *pDataObject,IUnknown *pUnkSite);
	~CContextMenuManager();

	bool ShowMenu(HWND hwnd,HMENU hMenu,UINT uIDPrevious,UINT uMinID,UINT uMaxID,const POINT &pt);

	/* The callback is called just before a command of the shell's "New" menu is invoked, since that command creates an item in the folder. */
	typedef void (*NewMenuCallback_t)(void *pData);
	void SetNewMenuCallback(NewMenuCallback_t pfnCallback,void *pData);

private:

	enum ItemType_t
	{
		ITEM_TYPE_FOLDER,
		ITEM_TYPE_DIRECTORY,
		ITEM_TYPE_FILE
	};

	struct MenuHandler_t
	{
		// Note that only ONE of these should be used at any one time
		IContextMenu3	*pContextMenu3;
		IContextMenu2	*pContextMenu2;
		IContextMenu	*pContextMenu;
		IContextMenu	*pContextMenuActual;

		UINT uStartID;
		UINT uEndID;

		bool bNewMenu;
	};

	/* Context menu handler registry entries. */
	static const TCHAR CMH_DIRECTORY_BACKGROUND[];
	static const TCHAR CMH_DIRECTORY_DRAG_AND_DROP[];
	static const TCHAR CMH_FOLDER_DRAG_AND_DROP[];

	void				AddMenuEntries(HMENU hMenu,UINT uIDPrevious,int iMinID,int iMaxID);
	HRESULT			HandleMenuMessage(UINT uMsg,WPARAM wParam,LPARAM lParam,LRESULT &lRes);
	void				InvokeMenuEntry(HWND hwnd,UINT uCmd);

	int					GetMenuItemPos(HMENU hMenu,UINT uID);
	ItemType_t	GetItemType(LPCITEMIDLIST pidl);

	std::list<ContextMenuHandler_t>	m_ContextMenuHandlers;
	std::list<MenuHandler_t>				m_MenuHandlers;

	UINT m_uMinID;
	UINT m_uMaxID;

	NewMenuCallback_t m_pfnNewMenuCallback;
	void *m_pNewMenuData;
};

#endif