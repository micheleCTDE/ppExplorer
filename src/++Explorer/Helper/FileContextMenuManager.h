#ifndef FILECONTEXTMENUMANAGER_INCLUDED
#define FILECONTEXTMENUMANAGER_INCLUDED

#include <list>

#define	MIN_SHELL_MENU_ID						1
#define	MAX_SHELL_MENU_ID				 1000
#define CONTEXT_MENU_SUBCLASS_ID		1


__interface IFileContextMenuExternal
{
	// Allows the caller to add custom entries to the context menu before it is shown
	virtual void	AddMenuEntries(LPITEMIDLIST pidlParent,const std::list<LPITEMIDLIST> &pidlItemList,DWORD_PTR dwData,HMENU hMenu);

	// Allows the caller to handle the processing of a shell menu item. Returns TRUE if the item was processed, FALSE otherwise
	virtual BOOL	HandleShellMenuItem(LPITEMIDLIST pidlParent,const std::list<LPITEMIDLIST> &pidlItemList,DWORD_PTR dwData,TCHAR *szCmd);

	// Handles the processing for one of the menu	items that was added by the caller
	virtual void	HandleCustomMenuItem(LPITEMIDLIST pidlParent,const std::list<LPITEMIDLIST> &pidlItemList,int iCmd);
};

struct CFCMIdlList
{
	LPITEMIDLIST  pidlParent;
	std::list<LPITEMIDLIST> idlItems;
	IContextMenu  *pContext;
	IContextMenu  *pCM1;
	IContextMenu2 *pCM2;
	IContextMenu3 *pCM3;
};

class CFileContextMenuManager
{
public:

	 CFileContextMenuManager(HWND hwnd,LPITEMIDLIST pidlParent,std::list<LPITEMIDLIST> pidlItemList);
	~CFileContextMenuManager();

	HRESULT	ShowMenu(IFileContextMenuExternal *pfcme,int iMinID,int iMaxID,POINT *ppt,DWORD_PTR dwData,BOOL bRename,BOOL bExtended);

	LRESULT CALLBACK ShellMenuHookProc(HWND hwnd,UINT uMsg,WPARAM wParam,LPARAM lParam,DWORD_PTR dwRefData);

private:

	HWND m_hwnd;
	int	 m_iMinID, m_iMaxID;
	std::list<CFCMIdlList> m_idlLists;
};

#endif