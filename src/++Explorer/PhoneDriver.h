#ifndef PHONEDRIVER_INCLUDED
#define PHONEDRIVER_INCLUDED

#include <string>
#include <thread>
#include "../Storage/ChangeHub.h"
#include "../Storage/Driver.h"

/* A change in a storage provider, as it is passed to the thread of the window. */
struct StorageChange_t
{
	std::wstring			strProviderId;
	NStorage::ChangeType_t	Type;
	std::wstring			strPath;
	std::wstring			strNewPath;	// Only for CHANGE_RENAMED
};

/* The Android driver, as used by the application. Its change events are posted to a window, since the views may only be touched
from the thread of that window. */
class CPhoneDriver : private NStorage::IChangeSink
{
public:

	CPhoneDriver() = default;
	~CPhoneDriver();

	CPhoneDriver(const CPhoneDriver &) = delete;
	CPhoneDriver &operator=(const CPhoneDriver &) = delete;

	/* Loads ppDriverAndroid.dll from beside the application. Each change is then posted to the window as uMessage, with a
	StorageChange_t in lParam that the receiver deletes. */
	HRESULT	Start(HWND hwnd,UINT uMessage);

	/* Must be called from the thread of the window, while the window still exists. */
	void	Stop();

	/* NULL if the driver is not in use. */
	NStorage::IStorageProvider	*GetProvider() const { return m_Driver.GetProvider(); }

private:

	void	OnChange(LPCWSTR pszProviderId,NStorage::ChangeType_t Type,LPCWSTR pszPath,LPCWSTR pszNewPath) override;

	NStorage::CDriver		m_Driver;
	NStorage::CChangeHub	m_Hub;
	std::thread				m_WatchThread;
	HWND					m_hwnd=NULL;
	UINT					m_uMessage=0;
};

#endif
