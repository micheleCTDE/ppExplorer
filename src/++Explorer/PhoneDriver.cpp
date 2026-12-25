#include "stdafx.h"
#include <memory>
#include "PhoneDriver.h"

using namespace NStorage;

CPhoneDriver::~CPhoneDriver()
{
	Stop();
}

HRESULT CPhoneDriver::Start(HWND hwnd,UINT uMessage)
{
	WCHAR szPath[MAX_PATH];
	DWORD dwLength=GetModuleFileNameW(NULL,szPath,ARRAYSIZE(szPath));

	if (dwLength==0 || dwLength==ARRAYSIZE(szPath))
		return E_FAIL;

	std::wstring strPath=szPath;
	strPath.erase(strPath.find_last_of(L'\\')+1);

	HRESULT hr=m_Driver.Load(strPath+L"ppDriverAndroid.dll");

	if (FAILED(hr))
		return hr;

	m_hwnd=hwnd;
	m_uMessage=uMessage;
	m_Hub.Subscribe(this);

	try
	{
		/* On a thread of its own, since it opens the phones that are plugged in, which can take a while. */
		IStorageProvider *pProvider=m_Driver.GetProvider();
		m_WatchThread=std::thread([this,pProvider]
		{
			HRESULT hrInit=CoInitializeEx(NULL,COINIT_MULTITHREADED);

			/* Nothing is lost if this fails, apart from the news of phones that come and go. */
			pProvider->Watch(&m_Hub);

			if (SUCCEEDED(hrInit))
				CoUninitialize();
		});
	}
	catch (...)
	{
		Stop();
		return E_FAIL;
	}

	return S_OK;
}

void CPhoneDriver::Stop()
{
	if (m_WatchThread.joinable())
		m_WatchThread.join();

	IStorageProvider *pProvider=m_Driver.GetProvider();

	if (!pProvider)
		return;

	/* No event arrives once this returns. */
	pProvider->Unwatch(&m_Hub);
	m_Hub.Unsubscribe(this);
	m_Driver.Unload();

	/* Those that are still waiting in the queue. */
	MSG msg;

	while (PeekMessage(&msg,m_hwnd,m_uMessage,m_uMessage,PM_REMOVE))
		delete reinterpret_cast<StorageChange_t *>(msg.lParam);
}

/* Called on a thread of the driver. */
void CPhoneDriver::OnChange(LPCWSTR pszProviderId,ChangeType_t Type,LPCWSTR pszPath,LPCWSTR pszNewPath)
{
	try
	{
		std::unique_ptr<StorageChange_t> pChange(new StorageChange_t{pszProviderId,Type,pszPath,
			pszNewPath ? pszNewPath : L""});

		/* Posted rather than sent, so that the driver never waits for the window. */
		if (PostMessage(m_hwnd,m_uMessage,0,reinterpret_cast<LPARAM>(pChange.get())))
			pChange.release();
	}
	catch (...)
	{
	}
}
