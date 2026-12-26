#ifndef STDAFX_INCLUDED
#define STDAFX_INCLUDED

#define WINVER			0x0A00
#define _WIN32_WINNT	0x0A00
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <windows.h>
#include <objbase.h>
#include <objidl.h>
#include <cfgmgr32.h>
#include <propvarutil.h>
#include <PortableDeviceApi.h>
#include <PortableDevice.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <functional>
#include <future>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#endif
