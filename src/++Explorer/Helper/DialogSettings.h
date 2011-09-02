#ifndef DIALOGSETTINGS_INCLUDED
#define DIALOGSETTINGS_INCLUDED

#include <list>
#include <string>

#import <msxml3.dll> raw_interfaces_only

class CDialogSettings
{
public:

	CDialogSettings(const TCHAR *szSettingsKey,bool bSavePosition = true);
	virtual ~CDialogSettings();

	void			SaveRegistrySettings(HKEY hParentKey);
	void			LoadRegistrySettings(HKEY hParentKey);

	void			SaveXMLSettings(MSXML2::IXMLDOMDocument *pXMLDom,MSXML2::IXMLDOMElement *pe);
	void			LoadXMLSettings(MSXML2::IXMLDOMNode *pDialogNode);

protected:

	virtual void	SaveExtraRegistrySettings(HKEY hKey);
	virtual void	LoadExtraRegistrySettings(HKEY hKey);

	virtual void	SaveExtraXMLSettings(MSXML2::IXMLDOMDocument *pXMLDom,MSXML2::IXMLDOMElement *pParentNode);
	virtual void	DecodeXMLSettings(BSTR bstrName,BSTR bstrValue);
	virtual void	DecodeExtraXMLSettings(BSTR bstrName,BSTR bstrValue);
	virtual void	LoadChildrenXMLSettings(MSXML2::IXMLDOMNode *pNode);
	virtual void	DecodeNodeAttributes(MSXML2::IXMLDOMNode *pNode);

	void			SaveDialogPosition(HWND hDlg);
	void			RestoreDialogPosition(HWND hDlg,bool bRestoreSize);

	BOOL			m_bStateSaved;
	POINT			m_ptDialog;
	int				m_iWidth;
	int				m_iHeight;

private:

	TCHAR			m_szSettingsKey[256];

	bool			m_bSavePosition;
};

#endif