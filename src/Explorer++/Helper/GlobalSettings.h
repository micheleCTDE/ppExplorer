#ifndef GLOBALSETTINGS_INCLUDED
#define GLOBALSETTINGS_INCLUDED

/* Singleton class which manages the settings which are global to all projects or all tabs

   NOTE: do not use get-set methods to allow slimmer code (members can be read using
         "ReadDwordFromRegistry" directly, without the need for local duplicate variables
         in "ExplorerPlusPlus: class) */

typedef enum
{
	INFOTIP_SYSTEM	= 0,
	INFOTIP_CUSTOM	= 1
} INFOTIP_TYPE;


class CGlobalSettings
{
public:

	// Options -> Files and folders
	BOOL	m_bDisableFolderSizesNetworkRemovable;
	BOOL	m_bForceSize;
	BOOL	m_bHandleZipFiles;
	BOOL	m_bHideLinkExtension;
	BOOL	m_bHideRecycleBin;
	BOOL	m_bHideSystemFiles;
	BOOL	m_bHideSysVolInfo;
	UINT	m_InfoTipType;
	BOOL	m_bInsertSorted;
	BOOL	m_bOneClickActivate;
	BOOL	m_bOverwriteExistingFilesConfirmation;
	BOOL	m_bPlayNavigationSound;
	BOOL	m_bShowExtensions;
	BOOL	m_bShowFolderSizes;
	BOOL    m_bShowFriendlyDates;
	BOOL	m_bShowInfoTips;
	
	// Options -> Window
	BOOL	m_bShowGridlines;

	// Options -> Default Settings
	BOOL	m_bAutoArrange;
	BOOL	m_bShowHiddenFiles;
	BOOL	m_bShowInGroups;
	BOOL	m_bSortAscending;
	DWORD	m_ViewMode;


	// For singleton pattern
	static CGlobalSettings* GetInstance(void);

private:

	// For singleton pattern
	CGlobalSettings(void);
	~CGlobalSettings(void);
	
	static CGlobalSettings *m_pInstance;
};

#endif
