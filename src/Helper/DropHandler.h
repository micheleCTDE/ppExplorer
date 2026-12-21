#ifndef DROPHANDLER_INCLUDED
#define DROPHANDLER_INCLUDED

#include <list>
#include "Helper.h"
#include "FileOperations.h"
#include "ReferenceCount.h"

enum DragTypes_t
{
	DRAG_TYPE_LEFTCLICK,
	DRAG_TYPE_RIGHTCLICK
};

__interface IDropFilesCallback
{
	void OnDropFile(const std::list<std::wstring> &PastedFileList,POINT *ppt);
};

class CDropSource : public IDropSource
{
public:

	CDropSource(DragTypes_t DragType);
	~CDropSource();

	HRESULT	__stdcall	QueryInterface(REFIID iid, void **ppvObject);
	ULONG	__stdcall	AddRef();
	ULONG	__stdcall	Release();

	HRESULT _stdcall	QueryContinueDrag(BOOL fEscapePressed,DWORD gfrKeyState);
	HRESULT _stdcall	GiveFeedback(DWORD dwEffect);

private:

	LONG		m_lRefCount;
	DragTypes_t	m_DragType;
};

class CDropHandler : public CReferenceCount
{
public:

	static CDropHandler	*CreateNew();

	static HRESULT		DropOnShellFolder(HWND hwndDrop,IDataObject *pDataObject,DWORD grfKeyState,POINTL ptl,DWORD *pdwEffect,LPCITEMIDLIST pidlDestination);

	static HRESULT		GetDropFormats(std::list<FORMATETC> &ftcList);

	void	Drop(IDataObject *pDataObject,DWORD grfKeyState,POINTL ptl,DWORD *pdwEffect,
		         HWND hwndDrop,DragTypes_t DragType,TCHAR *szDestDirectory,
				 IDropFilesCallback *pDropFilesCallback);
	void	CopyClipboardData(IDataObject *pDataObject,HWND hwndDrop,TCHAR *szDestDirectory,
		         IDropFilesCallback *pDropFilesCallback);

private:

	CDropHandler();
	~CDropHandler();

	void	HandleLeftClickDrop(IDataObject *pDataObject,POINTL *pptl);
	void	HandleRightClickDrop();

	BOOL	CheckDropFormatSupported(IDataObject *pDataObject,FORMATETC *pftc);

	HRESULT	CopyHDropData(IDataObject *pDataObject,BOOL bPrefferedEffect,DWORD dwEffect,std::list<std::wstring> &PastedFileList);
	HRESULT	CopyShellIDListData(IDataObject *pDataObject,std::list<std::wstring> &PastedFileList,DWORD dwDropEffect);
	HRESULT CopyAnsiFileDescriptorData(IDataObject *pDataObject,std::list<std::wstring> &PastedFileList);
	HRESULT CopyUnicodeFileDescriptorData(IDataObject *pDataObject,std::list<std::wstring> &PastedFileList);
	HRESULT CopyFileDescriptorData(IDataObject *pDataObject,FILEGROUPDESCRIPTORW *pfgd,std::list<std::wstring> &PastedFileList);
	HRESULT	CopyUnicodeTextData(IDataObject *pDataObject,std::list<std::wstring> &PastedFileList);
	HRESULT	CopyAnsiTextData(IDataObject *pDataObject,std::list<std::wstring> &PastedFileList);
	HRESULT	CopyDIBV5Data(IDataObject *pDataObject,std::list<std::wstring> &PastedFileList);

	void	CopyDroppedFiles(const HDROP &hd,BOOL bPreferredEffect,DWORD dwPreferredEffect);
	void	CopyDroppedFilesInternal(const std::list<std::wstring> &FullFilenameList,BOOL bCopy,BOOL bRenameOnCollision);
	void	CreateShortcutToDroppedFile(TCHAR *szFullFileName);
	HRESULT	CopyTextToFile(IN TCHAR *pszDestDirectory,IN WCHAR *pszText,OUT TCHAR *pszFullFileNameOut);
	BOOL	CheckItemLocations(int iDroppedItem);

	/* Holds the drop formats supported. */
	static FORMATETC	m_ftcHDrop;
	static FORMATETC	m_ftcFileDescriptorA;
	static FORMATETC	m_ftcFileDescriptorW;
	static FORMATETC	m_ftcShellIDList;
	static FORMATETC	m_ftcText;
	static FORMATETC	m_ftcUnicodeText;
	static FORMATETC	m_ftcDIBV5;

	IDataObject			*m_pDataObject;
	IDropFilesCallback	*m_pDropFilesCallback;
	DWORD				m_grfKeyState;
	POINTL				m_ptl;
	DWORD				m_dwEffect;
	BOOL				m_bFromDragDrop;
	HWND				m_hwndDrop;
	DragTypes_t			m_DragType;
	TCHAR				*m_szDestDirectory;
};

#endif