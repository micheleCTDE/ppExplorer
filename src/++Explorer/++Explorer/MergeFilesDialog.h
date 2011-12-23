#ifndef MERGEFILESDIALOG_INCLUDED
#define MERGEFILESDIALOG_INCLUDED

#include "../Helper/BaseDialog.h"
#include "../Helper/DialogSettings.h"
#include "../Helper/ReferenceCount.h"

class CMergeFiles : public CReferenceCount
{
public:
	
	CMergeFiles(HWND hDlg,std::wstring strOutputFilename,std::list<std::wstring> FullFilenameList);
	~CMergeFiles();

	void StartMerging();
	void StopMerging();

private:

	HWND m_hDlg;
	std::wstring m_strOutputFilename;
	std::list<std::wstring>	m_FullFilenameList;
	CRITICAL_SECTION m_csStop;
	bool m_bstopMerging;
};

class CMergeFilesDialog : public CBaseDialog, public CDialogSettings
{
public:

	static CMergeFilesDialog& GetClassInstance();
	static CMergeFilesDialog& GetClassInstance(HINSTANCE hInstance,int iResource,HWND hParent,std::wstring strOutputDirectory,std::list<std::wstring> FullFilenameList);
	~CMergeFilesDialog();

protected:

	BOOL	OnInitDialog();
	BOOL	OnCommand(WPARAM wParam,LPARAM lParam);
	BOOL	OnDestroy();
	void	OnFinished();
	void	OnMove(bool bUp);
	void	OnOk();
	void	OnPrivateMessage(UINT uMsg,WPARAM wParam,LPARAM lParam);
	void	SaveState();
	void	GetResizableControlInformation(CBaseDialog::DialogSizeConstraint &dsc,std::list<CResizableDialog::Control_t> &ControlList);

private:

	CMergeFilesDialog();
	CMergeFilesDialog(const CMergeFilesDialog&);							// not defined
	CMergeFilesDialog& operator=(const CMergeFilesDialog&);		// not defined

	std::wstring m_strOutputDirectory;
	std::list<std::wstring>	m_FullFilenameList;

	CMergeFiles	*m_pMergeFiles;
	bool m_bMergingFiles;
	bool m_bStopMerging;
	HICON m_hDialogIcon;
};

#endif