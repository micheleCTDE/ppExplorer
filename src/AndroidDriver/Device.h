#ifndef ANDROIDDEVICE_INCLUDED
#define ANDROIDDEVICE_INCLUDED

#include "Worker.h"

/* A storage of a device (the internal memory or a card). */
struct Storage_t
{
	std::wstring	strName;		// Unique among the storages of the device
	std::wstring	strObjectId;
};

/* A phone that is connected through MTP, opened for reading. */
class CDevice
{
public:

	/* Returns S_FALSE, and no device, if the portable device does not use MTP (a USB drive or a camera, for example). */
	static HRESULT	Open(const std::wstring &strPnpId,std::shared_ptr<CDevice> *ppDevice);

	~CDevice();

	/* The serial number of the device, which stays the same when it is plugged in again. */
	const std::wstring	&GetSerialId() const { return m_strSerialId; }

	/* The name that the user sees. */
	const std::wstring	&GetName() const { return m_strName; }

	/* A locked phone, or one that only charges, has no storages. */
	HRESULT	GetStorages(std::vector<Storage_t> *pStorages);

private:

	CDevice() = default;

	HRESULT	OpenOnWorker();
	HRESULT	GetStoragesOnWorker(std::vector<Storage_t> *pStorages);

	std::wstring							m_strPnpId;
	std::wstring							m_strSerialId;
	std::wstring							m_strName;
	Microsoft::WRL::ComPtr<IPortableDevice>	m_pDevice;	// Only used on the worker thread
	CWorker									m_Worker;
};

/* A name as a part of a path, which cannot hold a '\'. */
std::wstring	ToPathPart(const std::wstring &strName);

/* Returns strName, or "strName (2)" and so on if it is taken already, and marks the result as taken. */
std::wstring	MakeUniqueName(const std::wstring &strName,std::vector<std::wstring> *pTaken);

#endif
