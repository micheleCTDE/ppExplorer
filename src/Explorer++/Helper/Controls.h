#ifndef CONTROLS_INCLUDED
#define CONTROLS_INCLUDED

#include <windows.h>

void	AddPathsToComboBoxEx(HWND,TCHAR *);
HWND	CreateButton(HWND,DWORD);
HWND	CreateComboBox(HWND,DWORD);
HWND	CreateListView(HWND,DWORD);
HWND	CreateStatusBar(HWND,DWORD);
HWND	CreateTabControl(HWND,UINT Style);
HWND	CreateToolbar(HWND hParent,DWORD dwStyle,DWORD dwExStyle);
HFONT	CreateTreeViewLabelFont(void);
HWND	CreateTreeViewLabel(const HWND Parent,const TCHAR *Text,const HFONT hFont);
HWND	CreateTreeView(HWND,DWORD);
BOOL	InitControlClasses(DWORD);
int		ResizeStatusBar(HWND,int,int);
void	SetComboBoxExTitleString(HWND CbEx,TCHAR *Path);
void	ListView_AddRemoveExtendedStyle(HWND hListView,DWORD dwStyle,BOOL bAdd);

#endif