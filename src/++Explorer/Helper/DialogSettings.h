#ifndef DIALOGSETTINGS_INCLUDED
#define DIALOGSETTINGS_INCLUDED

#include <list>
#include <string>

#import <msxml3.dll> raw_interfaces_only

class CDialogSettings
{
public:

	CDialogSettings(const TCHAR *szSettingsKey);
	virtual ~CDialogSettings();

	void			SaveRegistrySettings(HKEY hParentKey);
	void			LoadRegistrySettings(HKEY hParentKey);

protected:

	virtual void	SaveExtraRegistrySettings(HKEY hKey);
	virtual void	LoadExtraRegistrySettings(HKEY hKey);

	void			SaveDialogPosition(HWND hDlg);
	void			RestoreDialogPosition(HWND hDlg,bool bRestoreSize);

	BOOL			m_bStateSaved;
	POINT			m_ptDialog;
	int				m_iWidth;
	int				m_iHeight;

private:

	TCHAR			m_szSettingsKey[256];
};

#endif