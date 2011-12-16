#ifndef SPLITFILEDIALOG_INCLUDED
#define SPLITFILEDIALOG_INCLUDED

#include <list>
#include <string>
#include "../Helper/BaseDialog.h"
#include "../Helper/DialogSettings.h"
#include "../Helper/ReferenceCount.h"

class Explorerplusplus;		// To access the main application class 

class CSplitFileOperation : public CReferenceCount
{
public:
	
	CSplitFileOperation(HWND hDlg,std::wstring strFullFilename,std::wstring strOutputFilename,std::wstring strOutputDirectory,UINT uSplitSize);
	~CSplitFileOperation();

	void SplitFile();
	void StopSplitting();

private:

	void SplitFileInternal(HANDLE hInputFile,const LARGE_INTEGER &lFileSize);
	void ProcessFilename(int nSplitsMade,std::wstring &strOutputFullFilename);

	HWND m_hDlg;

	std::wstring m_strFullFilename;
	std::wstring m_strOutputFilename;
	std::wstring m_strOutputDirectory;
	UINT m_uSplitSize;

	CRITICAL_SECTION m_csStop;
	bool m_bStopSplitting;
};

class CSplitFileDialog : public CBaseDialog, public CDialogSettings
{
public:

	static CSplitFileDialog& GetClassInstance();
	static CSplitFileDialog& GetClassInstance(HINSTANCE hInstance,int iResource,HWND hParent,Explorerplusplus *pexpp,
																						std::wstring strFullFilename);
	~CSplitFileDialog();  

protected:

	BOOL OnInitDialog();
	BOOL OnTimer(int iTimerID);
	BOOL OnCommand(WPARAM wParam,LPARAM lParam);
	BOOL OnDestroy();
	void OnOk();
	void OnPrivateMessage(UINT uMsg,WPARAM wParam,LPARAM lParam);
	void OnSplitFinished();
	void SaveState();
	INT_PTR	OnCtlColorStatic(HWND hwnd,HDC hdc);

	// CDialogSettings members
	void SaveExtraRegistrySettings(HKEY hKey);
	void LoadExtraRegistrySettings(HKEY hKey);
	void SaveExtraXMLSettings(MSXML2::IXMLDOMDocument *pXMLDom,MSXML2::IXMLDOMElement *pParentNode);
	void DecodeExtraXMLSettings(BSTR bstrName,BSTR bstrValue);

private:

	CSplitFileDialog();
	CSplitFileDialog(const CSplitFileDialog&);							// not defined
	CSplitFileDialog& operator=(const CSplitFileDialog&);		// not defined

	std::wstring	m_strFullFilename;
	CSplitFileOperation *m_pSFOperation;
	HFONT	m_hHelperTextFont;
	TCHAR	m_szOk[32];
	UINT m_uElapsedTime;
	int m_CurrentError;
	bool m_bSplittingFile;
	bool m_bStopSplitting;

	// Persistent members
	std::wstring m_strSplitSize;
	std::wstring m_strSplitGroup;
};

#endif