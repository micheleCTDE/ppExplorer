#include "stdafx.h"
#include <atomic>
#include <cstdio>
#include <string>
#include <vector>
#include <shellapi.h>
#include "Check.h"
#include "../Storage/Driver.h"

using namespace NStorage;

namespace
{
	struct Found_t
	{
		std::wstring	strName;
		bool			bFolder;
		ULONGLONG		ullSize;
		bool			bSizeKnown;
		bool			bDateKnown;
		FILETIME		ftModified;
	};

	class CNames : public IItemSink
	{
	public:

		std::vector<std::wstring>	Names;
		std::vector<Found_t>		Items;

		void OnItem(const ItemInfo_t &Item) override
		{
			Names.push_back(Item.pszName);
			Items.push_back({Item.pszName,(Item.dwFlags & ITEM_FOLDER)!=0,Item.ullSize,Item.bSizeKnown!=FALSE,
				Item.bDateKnown!=FALSE,Item.ftModified});
		}
	};

	class CCancelAfter : public ICancel
	{
	public:

		bool bCancel=false;

		bool IsCancelled() override
		{
			return bCancel;
		}
	};

	class CString : public IStringSink
	{
	public:

		std::wstring str;

		void OnString(LPCWSTR pszString) override
		{
			str=pszString;
		}
	};

	/* The driver is built next to the application, which is beside the folder of the tests. */
	std::wstring GetDriverPath()
	{
		WCHAR szPath[MAX_PATH];
		GetModuleFileNameW(NULL,szPath,ARRAYSIZE(szPath));

		std::wstring strPath=szPath;
		strPath.erase(strPath.find_last_of(L'\\'));
		strPath.erase(strPath.find_last_of(L'\\'));

		return strPath+L"\\bin\\ppDriverAndroid.dll";
	}

	/* Reads a file to its end, and returns its length. */
	ULONGLONG ReadLength(IStorageProvider *pProvider,const std::wstring &strPath)
	{
		IStream *pStream=nullptr;
		CHECK(pProvider->OpenRead(strPath.c_str(),&pStream)==S_OK);

		if (!pStream)
			return 0;

		std::vector<BYTE> Buffer(1024*1024);
		ULONGLONG ullTotal=0;
		ULONG ulRead=0;

		while (SUCCEEDED(pStream->Read(Buffer.data(),static_cast<ULONG>(Buffer.size()),&ulRead)) && ulRead>0)
			ullTotal+=ulRead;

		pStream->Release();

		return ullTotal;
	}

	/* Lists a folder, and says how long it took. */
	CNames TimedList(IStorageProvider *pProvider,const std::wstring &strFolder)
	{
		CNames Listing;
		ULONGLONG ullStart=GetTickCount64();
		CHECK(pProvider->Enumerate(strFolder.c_str(),&Listing,nullptr)==S_OK);
		wprintf(L"  %zu items in %llu ms\n",Listing.Items.size(),GetTickCount64()-ullStart);

		return Listing;
	}

	/* Looks at the camera folder of a storage, which is usually the largest one. */
	void CheckBrowsing(IStorageProvider *pProvider,const std::wstring &strStorage,const std::wstring &strShownStorage)
	{
		Space_t Space={};
		CHECK(pProvider->GetSpace(strStorage.c_str(),&Space)==S_OK);
		CHECK(Space.ullTotal>0 && Space.ullFree<=Space.ullTotal);
		wprintf(L"  %llu MB free of %llu MB\n",Space.ullFree>>20,Space.ullTotal>>20);

		std::wstring strCamera=strStorage+L"\\DCIM\\Camera";
		CNames Info;

		if (FAILED(pProvider->GetItemInfo(strCamera.c_str(),&Info)))
		{
			wprintf(L"  no DCIM\\Camera folder, so browsing is not checked\n");
			return;
		}

		CHECK(Info.Items.size()==1 && Info.Items[0].bFolder);

		CNames Camera=TimedList(pProvider,strCamera);

		/* A second listing gives the same names. */
		CHECK(TimedList(pProvider,strCamera).Names==Camera.Names);

		/* The shown form, in any case, gives the stored path. */
		CString Parsed;
		CHECK(pProvider->Parse((strShownStorage+L"/dcim/camera/").c_str(),&Parsed)==S_OK);
		CHECK(Parsed.str==strCamera);
		CHECK(pProvider->Parse((strCamera+L"\\no such file").c_str(),&Parsed)==HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND));

		const Found_t *pSmallest=nullptr;
		int iUnknown=0;

		for (const Found_t &Item : Camera.Items)
		{
			if (!Item.bDateKnown || (!Item.bFolder && !Item.bSizeKnown))
				iUnknown++;

			if (!Item.bFolder && (!pSmallest || Item.ullSize<pSmallest->ullSize))
				pSmallest=&Item;
		}

		wprintf(L"  %d items without a size or date\n",iUnknown);

		/* The pictures of the first few files that have one. */
		int iAsked=0;
		int iThumbnails=0;
		ULONGLONG ullStart=GetTickCount64();

		for (const Found_t &Item : Camera.Items)
		{
			if (Item.bFolder || iAsked==5)
				continue;

			iAsked++;

			HBITMAP hBitmap=NULL;
			HRESULT hr=pProvider->GetThumbnail((strCamera+L"\\"+Item.strName).c_str(),96,&hBitmap);
			CHECK(hr==S_OK || hr==E_NOTIMPL);

			if (hBitmap)
			{
				BITMAP Bitmap={};
				CHECK(GetObject(hBitmap,sizeof(Bitmap),&Bitmap)==sizeof(Bitmap));
				CHECK(Bitmap.bmWidth>0 && Bitmap.bmWidth<=96 && Bitmap.bmHeight>0 && Bitmap.bmHeight<=96);
				wprintf(L"  thumbnail %ldx%ld: %s\n",Bitmap.bmWidth,Bitmap.bmHeight,Item.strName.c_str());
				DeleteObject(hBitmap);
				iThumbnails++;
			}
		}

		wprintf(L"  %d thumbnails of %d files in %llu ms\n",iThumbnails,iAsked,GetTickCount64()-ullStart);

		if (pSmallest)
		{
			std::wstring strFile=strCamera+L"\\"+pSmallest->strName;
			CNames File;
			CHECK(pProvider->GetItemInfo(strFile.c_str(),&File)==S_OK);
			CHECK(File.Items.size()==1 && File.Items[0].ullSize==pSmallest->ullSize);
			CHECK(ReadLength(pProvider,strFile)==pSmallest->ullSize);
			CHECK(pProvider->Enumerate(strFile.c_str(),&File,nullptr)==HRESULT_FROM_WIN32(ERROR_DIRECTORY));
		}

		if (!Camera.Items.empty())
		{
			CCancelAfter Cancel;
			Cancel.bCancel=true;
			CNames None;
			CHECK(pProvider->Enumerate(strCamera.c_str(),&None,&Cancel)==HRESULT_FROM_WIN32(ERROR_CANCELLED));
			CHECK(None.Items.empty());
		}
	}

	/* Prints the phones that come and go. */
	class CEvents : public IChangeSink
	{
	public:

		std::atomic<int>	iCreated{0};
		std::atomic<int>	iDeleted{0};

		void OnChange(LPCWSTR,ChangeType_t Type,LPCWSTR pszPath,LPCWSTR) override
		{
			SYSTEMTIME st;
			GetLocalTime(&st);
			wprintf(L"%02d:%02d:%02d %s: %s\n",st.wHour,st.wMinute,st.wSecond,
				Type==CHANGE_CREATED ? L"CREATED" : Type==CHANGE_DELETED ? L"DELETED" : L"OTHER",pszPath);
			fflush(stdout);

			if (Type==CHANGE_CREATED)
				iCreated++;
			else if (Type==CHANGE_DELETED)
				iDeleted++;
		}
	};

	/* Lists the camera folder of the first storage of each phone, over and over, so that a phone can be pulled out during a
	listing. */
	void ListCameras(IStorageProvider *pProvider)
	{
		CNames Devices;
		pProvider->Enumerate(L"",&Devices,nullptr);

		for (const std::wstring &strId : Devices.Names)
		{
			CNames Storages;

			if (FAILED(pProvider->Enumerate(strId.c_str(),&Storages,nullptr)) || Storages.Names.empty())
				continue;

			CNames Camera;
			ULONGLONG ullStart=GetTickCount64();
			HRESULT hr=pProvider->Enumerate((strId+L"\\"+Storages.Names[0]+L"\\DCIM\\Camera").c_str(),&Camera,nullptr);
			wprintf(L"  listing: %zu items, result 0x%08lX, %llu ms\n",Camera.Items.size(),static_cast<unsigned long>(hr),
				GetTickCount64()-ullStart);
			fflush(stdout);
		}
	}

	/* Waits until a phone has been reported as both plugged in and pulled out. */
	void WatchPhones(IStorageProvider *pProvider,int nSeconds)
	{
		CEvents Events;
		CHECK(pProvider->Watch(&Events)==S_OK);

		wprintf(L"Watching for %d seconds: pull the phone out and plug it in again (set to file transfer).\n",nSeconds);
		fflush(stdout);

		ULONGLONG ullEnd=GetTickCount64()+nSeconds*1000ULL;

		while (GetTickCount64()<ullEnd && !(Events.iCreated && Events.iDeleted))
		{
			ListCameras(pProvider);
			Sleep(1000);
		}

		CHECK(Events.iCreated>0);
		CHECK(Events.iDeleted>0);
		CHECK(pProvider->Unwatch(&Events)==S_OK);
	}

	/* Notes the changes that are reported. */
	class CChanges : public IChangeSink
	{
	public:

		std::vector<std::wstring>	Changes;

		void OnChange(LPCWSTR,ChangeType_t Type,LPCWSTR pszPath,LPCWSTR pszNewPath) override
		{
			const wchar_t *pszType=Type==CHANGE_CREATED ? L"+" : Type==CHANGE_DELETED ? L"-" :
				Type==CHANGE_RENAMED ? L">" : L"*";
			Changes.push_back(pszType+std::wstring(pszPath)+(pszNewPath ? L"|"+std::wstring(pszNewPath) : L""));
		}
	};

	bool Exists(IStorageProvider *pProvider,const std::wstring &strPath)
	{
		CNames Info;

		return SUCCEEDED(pProvider->GetItemInfo(strPath.c_str(),&Info));
	}

	void PrintResult(const wchar_t *pszStep,HRESULT hr)
	{
		wprintf(L"  %-28s 0x%08lX\n",pszStep,static_cast<unsigned long>(hr));
		fflush(stdout);
	}

	bool HasName(IStorageProvider *pProvider,const std::wstring &strFolder,const std::wstring &strName)
	{
		CNames Listing;
		pProvider->Enumerate(strFolder.c_str(),&Listing,nullptr);

		for (const std::wstring &strFound : Listing.Names)
		{
			if (strFound==strName) // The case counts
				return true;
		}

		return false;
	}

	std::string ReadAll(IStorageProvider *pProvider,const std::wstring &strPath)
	{
		std::string Data;
		IStream *pStream=nullptr;

		if (FAILED(pProvider->OpenRead(strPath.c_str(),&pStream)))
			return "<missing>";

		std::vector<char> Buffer(256*1024);
		ULONG ulRead=0;

		while (SUCCEEDED(pStream->Read(Buffer.data(),static_cast<ULONG>(Buffer.size()),&ulRead)) && ulRead>0)
			Data.append(Buffer.data(),ulRead);

		pStream->Release();

		return Data;
	}

	/* Starts a new file of uSize bytes and writes Data to it. */
	IStream *StartFile(IStorageProvider *pProvider,const std::wstring &strFolder,const wchar_t *pszName,size_t uSize,
		const std::string &Data)
	{
		ItemInfo_t Item={};
		Item.pszName=pszName;
		Item.ullSize=uSize;
		Item.bSizeKnown=TRUE;

		IStream *pStream=nullptr;
		HRESULT hr=pProvider->Create(strFolder.c_str(),Item,&pStream);
		CHECK(hr==S_OK);

		if (pStream && !Data.empty())
		{
			ULONG ulWritten=0;
			CHECK(pStream->Write(Data.data(),static_cast<ULONG>(Data.size()),&ulWritten)==S_OK && ulWritten==Data.size());
		}

		return pStream;
	}

	/* Writes, copies, moves and deletes files inside strTest, which the caller created and removes. */
	void CheckFiles(IStorageProvider *pProvider,const std::wstring &strTest)
	{
		std::string Data(3*1024*1024+123,'\0');

		for (size_t i=0; i<Data.size(); i++)
			Data[i]=static_cast<char>(i*31+i/4096);

		std::wstring strFile=strTest+L"\\data.bin";
		IStream *pStream=StartFile(pProvider,strTest,L"data.bin",Data.size(),Data);

		if (!pStream)
			return;

		HRESULT hr=pStream->Commit(STGC_DEFAULT);
		PrintResult(L"write file",hr);
		CHECK(hr==S_OK);
		pStream->Release();
		CHECK(ReadAll(pProvider,strFile)==Data);

		ItemInfo_t Item={};
		Item.pszName=L"data.bin";
		Item.bSizeKnown=TRUE;
		IStream *pNone=nullptr;
		CHECK(pProvider->Create(strTest.c_str(),Item,&pNone)==HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS) && !pNone);

		pStream=StartFile(pProvider,strTest,L"empty.txt",0,"");

		if (pStream)
		{
			hr=pStream->Commit(STGC_DEFAULT);
			PrintResult(L"write empty file",hr);
			CHECK(hr==S_OK);
			pStream->Release();
			CHECK(Exists(pProvider,strTest+L"\\empty.txt"));
		}

		/* Neither an abandoned file nor one that is short leaves anything behind. */
		pStream=StartFile(pProvider,strTest,L"abandoned.bin",Data.size(),Data.substr(0,1024*1024));

		if (pStream)
			pStream->Release();

		CHECK(!Exists(pProvider,strTest+L"\\abandoned.bin"));

		pStream=StartFile(pProvider,strTest,L"short.bin",100,"short");

		if (pStream)
		{
			CHECK(FAILED(pStream->Commit(STGC_DEFAULT)));
			pStream->Release();
		}

		CHECK(!Exists(pProvider,strTest+L"\\short.bin"));

		/* The phone still works after those. */
		CHECK(ReadAll(pProvider,strFile)==Data);

		std::wstring strRenamed=strTest+L"\\r \x00E9 \x6F22.bin";
		hr=pProvider->Rename(strFile.c_str(),L"r \x00E9 \x6F22.bin");
		PrintResult(L"rename file",hr);
		CHECK(hr==S_OK && ReadAll(pProvider,strRenamed)==Data);

		CHECK(pProvider->CreateFolder(strTest.c_str(),L"to")==S_OK);
		std::wstring strTo=strTest+L"\\to";

		hr=pProvider->CopyWithin(strRenamed.c_str(),strTo.c_str());
		PrintResult(L"copy file on the phone",hr);
		CHECK(hr==S_OK || hr==E_NOTIMPL);

		if (hr==S_OK)
		{
			CHECK(ReadAll(pProvider,strTo+L"\\r \x00E9 \x6F22.bin")==Data);
			CHECK(pProvider->CopyWithin(strRenamed.c_str(),strTo.c_str())==HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS));
			CHECK(pProvider->Delete((strTo+L"\\r \x00E9 \x6F22.bin").c_str(),0,nullptr)==S_OK);
		}

		hr=pProvider->MoveWithin(strRenamed.c_str(),strTo.c_str());
		PrintResult(L"move file on the phone",hr);
		CHECK(hr==S_OK || hr==E_NOTIMPL);

		if (hr==S_OK)
		{
			CHECK(!Exists(pProvider,strRenamed) && ReadAll(pProvider,strTo+L"\\r \x00E9 \x6F22.bin")==Data);

			CHECK(pProvider->CreateFolder(strTest.c_str(),L"other")==S_OK);
			hr=pProvider->MoveWithin(strTo.c_str(),(strTest+L"\\other").c_str());
			PrintResult(L"move folder on the phone",hr);
			CHECK(hr==S_OK || hr==E_NOTIMPL);

			if (hr==S_OK)
				CHECK(!Exists(pProvider,strTo) && ReadAll(pProvider,strTest+L"\\other\\to\\r \x00E9 \x6F22.bin")==Data);
		}

		hr=pProvider->Delete((strTest+L"\\empty.txt").c_str(),0,nullptr);
		PrintResult(L"delete file",hr);
		CHECK(hr==S_OK && !Exists(pProvider,strTest+L"\\empty.txt"));
	}

	/* Creates, renames, copies, moves and deletes items on a phone, all inside a folder that it creates and removes again.
	Nothing else is touched: if that folder is there already, nothing is done. */
	void CheckWriting(IStorageProvider *pProvider)
	{
		CNames Devices;
		CNames Storages;
		CHECK(pProvider->Enumerate(L"",&Devices,nullptr)==S_OK);

		if (!Devices.Names.empty())
			CHECK(pProvider->Enumerate(Devices.Names[0].c_str(),&Storages,nullptr)==S_OK);

		CHECK(!Storages.Names.empty());

		if (Storages.Names.empty())
			return;

		std::wstring strStorage=Devices.Names[0]+L"\\"+Storages.Names[0];
		std::wstring strTest=strStorage+L"\\ppExplorerTest";

		if (Exists(pProvider,strTest))
		{
			wprintf(L"  ppExplorerTest is on the phone already. Delete it there first.\n");
			CHECK(false);
			return;
		}

		const HRESULT hrExists=HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS);
		CChanges Changes;
		CHECK(pProvider->Watch(&Changes)==S_OK);

		HRESULT hr=pProvider->CreateFolder(strStorage.c_str(),L"ppExplorerTest");
		PrintResult(L"create test folder",hr);
		CHECK(hr==S_OK);

		if (SUCCEEDED(hr))
		{
			CHECK(Changes.Changes.size()==1 && Changes.Changes.back()==L"+"+strTest);
			CHECK(pProvider->CreateFolder(strStorage.c_str(),L"PPEXPLORERTEST")==hrExists);

			std::wstring strA=strTest+L"\\a";
			CHECK(pProvider->CreateFolder(strTest.c_str(),L"a")==S_OK);
			CHECK(pProvider->CreateFolder(strTest.c_str(),L"b")==S_OK);
			CHECK(pProvider->CreateFolder(strA.c_str(),L"inner")==S_OK);
			CHECK(pProvider->CreateFolder(strTest.c_str(),L"a")==hrExists);
			CHECK(pProvider->Rename(strA.c_str(),L"b")==hrExists);
			CHECK(pProvider->Rename(strA.c_str(),L"x?y")==E_INVALIDARG);

			/* Not plain ASCII: "c e-acute" and a Chinese character. */
			std::wstring strRenamed=strTest+L"\\c \x00E9 \x6F22";
			hr=pProvider->Rename(strA.c_str(),L"c \x00E9 \x6F22");
			PrintResult(L"rename folder",hr);
			CHECK(hr==S_OK);
			CHECK(Changes.Changes.back()==L">"+strA+L"|"+strRenamed);
			CHECK(!Exists(pProvider,strA) && Exists(pProvider,strRenamed+L"\\inner"));

			hr=pProvider->Rename((strTest+L"\\b").c_str(),L"B");
			PrintResult(L"change of case",hr);
			CHECK(hr==S_OK && HasName(pProvider,strTest,L"B"));

			hr=pProvider->Delete((strTest+L"\\b").c_str(),0,nullptr);
			PrintResult(L"delete empty folder",hr);
			CHECK(hr==S_OK && !Exists(pProvider,strTest+L"\\b"));
			CHECK(pProvider->Delete((strTest+L"\\b").c_str(),0,nullptr)==HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND));

			CheckFiles(pProvider,strTest);

			CCancelAfter Cancel;
			Cancel.bCancel=true;
			CHECK(pProvider->Delete(strTest.c_str(),0,&Cancel)==HRESULT_FROM_WIN32(ERROR_CANCELLED));
			CHECK(Exists(pProvider,strRenamed));

			hr=pProvider->Delete(strTest.c_str(),DELETE_PERMANENT,nullptr);
			PrintResult(L"delete full folder",hr);
			CHECK(hr==S_OK && !Exists(pProvider,strTest));
			CHECK(Changes.Changes.back()==L"-"+strTest);
		}

		CHECK(pProvider->Unwatch(&Changes)==S_OK);
	}

	void ListPhones(IStorageProvider *pProvider)
	{
		CNames Devices;
		CHECK(pProvider->Enumerate(L"",&Devices,nullptr)==S_OK);

		wprintf(L"%zu phone(s) found\n",Devices.Names.size());

		for (const std::wstring &strId : Devices.Names)
		{
			CString Name;
			CHECK(pProvider->GetDisplayPath(strId.c_str(),&Name)==S_OK);
			wprintf(L"%s (ID %s)\n",Name.str.c_str(),strId.c_str());

			CNames Storages;
			HRESULT hr=pProvider->Enumerate(strId.c_str(),&Storages,nullptr);
			CHECK(hr==S_OK);

			if (Storages.Names.empty())
				wprintf(L"  no storages (is the phone unlocked and set to file transfer?)\n");

			for (const std::wstring &strStorage : Storages.Names)
			{
				wprintf(L"  %s\n",strStorage.c_str());
				CheckBrowsing(pProvider,strId+L"\\"+strStorage,Name.str+L"\\"+strStorage);
			}
		}
	}
}

/* Prints the items of a folder as "name|size|date", in UTF-8, to compare with what Windows shows. */
static void PrintFolder(IStorageProvider *pProvider,const wchar_t *pszPath)
{
	CString Parsed;
	CNames Listing;
	CHECK(pProvider->Parse(pszPath,&Parsed)==S_OK);
	CHECK(pProvider->Enumerate(Parsed.str.c_str(),&Listing,nullptr)==S_OK);

	for (const Found_t &Item : Listing.Items)
	{
		SYSTEMTIME stUtc={};
		SYSTEMTIME stLocal={};
		FileTimeToSystemTime(&Item.ftModified,&stUtc);
		SystemTimeToTzSpecificLocalTime(nullptr,&stUtc,&stLocal);

		WCHAR szLine[1024];
		swprintf_s(szLine,L"%s|%llu|%04d-%02d-%02d %02d:%02d",Item.strName.c_str(),Item.ullSize,stLocal.wYear,stLocal.wMonth,
			stLocal.wDay,stLocal.wHour,stLocal.wMinute);

		char szUtf8[4096];
		WideCharToMultiByte(CP_UTF8,0,szLine,-1,szUtf8,sizeof(szUtf8),nullptr,nullptr);
		printf("%s\n",szUtf8);
	}
}

/* Loads the Android driver and lists what is connected. It needs no phone to pass, but only shows something with one. */
void RunAndroidTests()
{
	CDriver Driver;

	/* A DLL that is missing, is not a driver or is out of date is not used. */
	CHECK(FAILED(Driver.Load(GetDriverPath()+L".missing")) && !Driver.GetProvider());
	CHECK(Driver.Load(L"kernel32.dll")==HRESULT_FROM_WIN32(ERROR_PROC_NOT_FOUND) && !Driver.GetProvider());
	CHECK(Driver.Load(GetDriverPath(),INTERFACE_VERSION-1)==HRESULT_FROM_WIN32(ERROR_REVISION_MISMATCH) &&
		!Driver.GetProvider());

	CHECK(Driver.Load(GetDriverPath())==S_OK);
	IStorageProvider *pProvider=Driver.GetProvider();

	if (pProvider)
	{
		CHECK(std::wstring(pProvider->GetId())==L"android");

		CNames None;
		CHECK(pProvider->Enumerate(L"no such phone",&None,nullptr)==HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND));
		CHECK(pProvider->Delete(L"a",0,nullptr)==E_ACCESSDENIED);
		CHECK(pProvider->CreateFolder(L"a",L"b")==E_ACCESSDENIED);
		CHECK(pProvider->CreateFolder(L"a\\b",L"c:d")==E_INVALIDARG);
		CHECK(pProvider->CopyWithin(L"a",L"a\\b")==E_ACCESSDENIED);

		CEvents Events;
		CHECK(pProvider->Watch(nullptr)==E_INVALIDARG);
		CHECK(pProvider->Watch(&Events)==S_OK);
		CHECK(pProvider->Unwatch(&Events)==S_OK);

		int nArguments=0;
		LPWSTR *pArguments=CommandLineToArgvW(GetCommandLineW(),&nArguments);

		if (pArguments && nArguments>1 && wcscmp(pArguments[1],L"--android-watch")==0)
			WatchPhones(pProvider,nArguments>2 ? _wtoi(pArguments[2]) : 60);
		else if (pArguments && nArguments>1 && wcscmp(pArguments[1],L"--android-write")==0)
			CheckWriting(pProvider);
		else if (pArguments && nArguments>2)
			PrintFolder(pProvider,pArguments[2]);
		else
			ListPhones(pProvider);

		LocalFree(pArguments);

		/* Nothing else holds the provider. */
		pProvider->AddRef();
		CHECK(pProvider->Release()==1);
	}

	Driver.Unload();
	CHECK(!Driver.GetProvider());
}
