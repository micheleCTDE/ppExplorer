#include "stdafx.h"
#include "++Explorer.h"
#include "../Helper/ShellHelper.h"
#include "../Helper/Helper.h"
#include "../Helper/ListViewHelper.h"
#include "../Helper/Macros.h"


#define NUM_DIALOG_OPTIONS_PAGES	2

INT_PTR CALLBACK	FilesFoldersProcStub(HWND,UINT,WPARAM,LPARAM);
INT_PTR CALLBACK	GeneralSettingsProcStub(HWND hDlg,UINT uMsg,WPARAM wParam,LPARAM lParam);

int CALLBACK PropSheetProcStub(HWND hDlg,UINT msg,LPARAM lParam);

static HWND g_hOptionsPropertyDialog=NULL;

void Explorerplusplus::OnShowOptions(void)
{
	PROPSHEETPAGE	psp[NUM_DIALOG_OPTIONS_PAGES];
	HPROPSHEETPAGE hpsp[NUM_DIALOG_OPTIONS_PAGES];
	PROPSHEETHEADER	psh;
	HIMAGELIST himl;
	HBITMAP	hBitmap;
	TCHAR	szTitle[64];
	unsigned int	nSheet=0;

	himl=ImageList_Create(16,16,ILC_COLOR32|ILC_MASK,0,48);

	/* Contains all images used on the menus. */
	hBitmap=LoadBitmap(GetModuleHandle(0),MAKEINTRESOURCE(IDB_SHELLIMAGES));
	ImageList_Add(himl,hBitmap,NULL);

	/* General options page. */
	psp[nSheet].dwSize=sizeof(PROPSHEETPAGE);
	psp[nSheet].dwFlags=PSP_DEFAULT;
	psp[nSheet].hInstance=g_hLanguageModule;
	psp[nSheet].pszTemplate=MAKEINTRESOURCE(IDD_OPTIONS_GENERAL);
	psp[nSheet].lParam=(LPARAM)this;
	psp[nSheet].pfnDlgProc=GeneralSettingsProcStub;

	hpsp[nSheet]=CreatePropertySheetPage(&psp[nSheet]);
	nSheet++;

	/* Files and Folders options page. */
	psp[nSheet].dwSize=sizeof(PROPSHEETPAGE);
	psp[nSheet].dwFlags=PSP_DEFAULT;
	psp[nSheet].hInstance=g_hLanguageModule;
	psp[nSheet].pszTemplate=MAKEINTRESOURCE(IDD_OPTIONS_FILESFOLDERS);
	psp[nSheet].lParam=(LPARAM)this;
	psp[nSheet].pfnDlgProc=FilesFoldersProcStub;

	hpsp[nSheet]=CreatePropertySheetPage(&psp[nSheet]);
	nSheet++;

	/* Load the main dialog title. */
	LoadString(g_hLanguageModule,IDS_OPTIONSDIALOG_TITLE,
		szTitle,SIZEOF_ARRAY(szTitle));

	psh.dwSize=sizeof(PROPSHEETHEADER);
	psh.dwFlags=PSH_DEFAULT|PSH_USECALLBACK|PSH_NOCONTEXTHELP|PSH_USEHICON|PSH_MODELESS;
	psh.hwndParent=m_hContainer;
	psh.pszCaption=szTitle;
	psh.nPages=nSheet;
	psh.nStartPage=0;

	psh.hIcon=ImageList_GetIcon(himl,SHELLIMAGES_OPTIONS,ILD_TRANSPARENT);

	psh.ppsp=psp;
	psh.phpage=hpsp;
	psh.pfnCallback=PropSheetProcStub;

	DeleteObject(hBitmap);
	ImageList_Destroy(himl);

	/* Create the property dialog itself, which
	will hold each of the above property pages. */
	g_hwndOptions=(HWND)PropertySheet(&psh);
}

int CALLBACK PropSheetProcStub(HWND hDlg,UINT msg,LPARAM lParam)
{
	switch (msg)
	{
		case PSCB_INITIALIZED:
			g_hOptionsPropertyDialog=hDlg;
			break;
	}

	return 0;
}

INT_PTR CALLBACK GeneralSettingsProcStub(HWND hDlg,UINT uMsg,WPARAM wParam,LPARAM lParam)
{
	static Explorerplusplus *pContainer;

	switch (uMsg)
	{
		case WM_INITDIALOG:
			{
				PROPSHEETPAGE *ppsp;

				ppsp=(PROPSHEETPAGE *)lParam;
				pContainer=(Explorerplusplus *)ppsp->lParam;
			}
			break;
	}

	return pContainer->GeneralSettingsProc(hDlg,uMsg,wParam,lParam);
}

INT_PTR CALLBACK Explorerplusplus::GeneralSettingsProc(HWND hDlg,UINT uMsg,WPARAM wParam,LPARAM lParam)
{
	switch (uMsg)
	{
		case WM_INITDIALOG:
			{
				int nIDButton;
				if (m_ReplaceExplorerMode==REPLACEEXPLORER_NONE)
					nIDButton=IDC_OPTION_REPLACEEXPLORER_NONE;
				else
					nIDButton=IDC_OPTION_REPLACEEXPLORER_FILESYSTEM;
				CheckDlgButton(hDlg,nIDButton,BST_CHECKED);
				CenterWindow(m_hContainer,g_hOptionsPropertyDialog);
			}
		break;

		case WM_COMMAND:
			if (HIWORD(wParam))
			{
				switch (HIWORD(wParam))
				{
					case EN_CHANGE:
						PropSheet_Changed(g_hOptionsPropertyDialog,hDlg);
						break;
				}
			}
			else
			{
				switch (LOWORD(wParam))
				{
					case IDC_OPTION_REPLACEEXPLORER_NONE:
					case IDC_OPTION_REPLACEEXPLORER_FILESYSTEM:
						PropSheet_Changed(g_hOptionsPropertyDialog,hDlg);
					break;
				}
			}
		break;

		case WM_NOTIFY:
		{
			NMHDR	*nmhdr=(NMHDR *)lParam;
			switch (nmhdr->code)
			{
				case PSN_APPLY:
				{
					ReplaceExplorerModes_t ReplaceExplorerMode;
					if (GetDlgButtonStatus(hDlg,IDC_OPTION_REPLACEEXPLORER_NONE))
						ReplaceExplorerMode=REPLACEEXPLORER_NONE;
					else 
						ReplaceExplorerMode=REPLACEEXPLORER_FILESYSTEM;
					if (m_ReplaceExplorerMode!=ReplaceExplorerMode)
					{
						m_ReplaceExplorerMode=ReplaceExplorerMode;
						if (m_ReplaceExplorerMode==REPLACEEXPLORER_NONE)
							RemoveAsDefaultFileManagerFileSystem();
						else
							SetAsDefaultFileManagerFileSystem();
					}
					SaveAllSettings();
				}
				break;
			}
		}
		break;

		case WM_CLOSE:
			EndDialog(hDlg,0);
			break;
	}

	return 0;
}

INT_PTR CALLBACK FilesFoldersProcStub(HWND hDlg,UINT uMsg,WPARAM wParam,LPARAM lParam)
{
	static Explorerplusplus *pContainer;

	switch (uMsg)
	{
		case WM_INITDIALOG:
			{
				PROPSHEETPAGE *ppsp;

				ppsp=(PROPSHEETPAGE *)lParam;
				pContainer=(Explorerplusplus *)ppsp->lParam;
			}
			break;
	}

	return pContainer->FilesFoldersProc(hDlg,uMsg,wParam,lParam);
}

INT_PTR CALLBACK Explorerplusplus::FilesFoldersProc(HWND hDlg,UINT uMsg,WPARAM wParam,LPARAM lParam)
{
	switch (uMsg)
	{
		case WM_INITDIALOG:
			{
				if (m_bSynchronizeTreeviewUNCPath)
					CheckDlgButton(hDlg,IDC_OPTION_SYNCTREEVIEW_UNC_PATH,BST_CHECKED);
			}
			break;

		case WM_COMMAND:
			switch (LOWORD(wParam))
			{
				case IDC_OPTION_SYNCTREEVIEW_UNC_PATH:
					PropSheet_Changed(g_hOptionsPropertyDialog,hDlg);
					break;
			}
			break;

		case WM_NOTIFY:
			{
				NMHDR	*nmhdr=NULL;
				nmhdr=(NMHDR *)lParam;

				switch (nmhdr->code)
				{
				case PSN_APPLY:
					{
						m_bSynchronizeTreeviewUNCPath=GetDlgButtonStatus(hDlg,IDC_OPTION_SYNCTREEVIEW_UNC_PATH);
						SaveAllSettings();
					}
					break;
				}
			}
			break;

		case WM_CLOSE:
			EndDialog(hDlg,0);
			break;
	}

	return 0;
}
