#include "stdafx.h"
#include <map>
#include <string>
#include <vector>
#include "Check.h"
#include "../Storage/Operations.h"
#include "../Storage/Paths.h"
#include "../Storage/ShellProvider.h"

using namespace NStorage;

namespace
{
	struct Names : public IItemSink
	{
		std::map<std::wstring,ItemInfo_t> Items;

		void OnItem(const ItemInfo_t &Item) override
		{
			Items[Item.pszName]=Item;
		}
	};

	struct String : public IStringSink
	{
		std::wstring str;

		void OnString(LPCWSTR pszString) override
		{
			str=pszString;
		}
	};

	struct Events : public IChangeSink
	{
		std::vector<ChangeType_t> Types;

		void OnChange(LPCWSTR,ChangeType_t Type,LPCWSTR,LPCWSTR) override
		{
			Types.push_back(Type);
		}
	};

	bool WriteNewFile(const std::wstring &strPath,const std::string &Data)
	{
		HANDLE hFile=CreateFileW(strPath.c_str(),GENERIC_WRITE,0,nullptr,CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);

		if (hFile==INVALID_HANDLE_VALUE)
			return false;

		DWORD dwWritten=0;
		BOOL bRes=WriteFile(hFile,Data.data(),static_cast<DWORD>(Data.size()),&dwWritten,nullptr);
		CloseHandle(hFile);

		return bRes && dwWritten==Data.size();
	}

	std::string ReadWholeFile(const std::wstring &strPath)
	{
		HANDLE hFile=CreateFileW(strPath.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);

		if (hFile==INVALID_HANDLE_VALUE)
			return "<missing>";

		char szData[256];
		DWORD dwRead=0;
		ReadFile(hFile,szData,sizeof(szData),&dwRead,nullptr);
		CloseHandle(hFile);

		return std::string(szData,dwRead);
	}

	bool Exists(const std::wstring &strPath)
	{
		return GetFileAttributesW(strPath.c_str())!=INVALID_FILE_ATTRIBUTES;
	}

	/* A folder with a few items in the temporary folder, removed when the object goes out of scope. */
	struct DiskFixture
	{
		DiskFixture()
		{
			WCHAR szTemp[MAX_PATH+1];
			WCHAR szLong[MAX_PATH*2];
			GUID Guid;
			WCHAR szGuid[64];

			GetTempPathW(ARRAYSIZE(szTemp),szTemp);
			GetLongPathNameW(szTemp,szLong,ARRAYSIZE(szLong));
			(void)CoCreateGuid(&Guid);
			StringFromGUID2(Guid,szGuid,ARRAYSIZE(szGuid));

			strRoot=std::wstring(szLong)+L"ppExplorerTest"+szGuid;
			CreateDirectoryW(strRoot.c_str(),nullptr);
			CreateDirectoryW(Path(L"docs").c_str(),nullptr);
			CreateDirectoryW(Path(L"docs\\sub").c_str(),nullptr);
			CreateDirectoryW(Path(L"out").c_str(),nullptr);
			WriteNewFile(Path(L"docs\\a.txt"),"alpha");
			WriteNewFile(Path(L"docs\\sub\\b.txt"),"beta");

			CreateShellProvider(nullptr,&pProvider);
		}

		~DiskFixture()
		{
			pProvider->Delete(strRoot.c_str(),DELETE_PERMANENT,nullptr);
			pProvider->Release();
		}

		std::wstring Path(const std::wstring &strRelative) const
		{
			return JoinPath(strRoot,strRelative);
		}

		std::wstring		strRoot;
		IStorageProvider	*pProvider=nullptr;
	};

	void TestShellBrowsing()
	{
		DiskFixture f;
		SetFileAttributesW(f.Path(L"docs\\a.txt").c_str(),FILE_ATTRIBUTE_HIDDEN);

		Names Docs;
		CHECK(f.pProvider->Enumerate(f.Path(L"docs").c_str(),&Docs,nullptr)==S_OK);
		CHECK(Docs.Items.size()==2);
		CHECK(Docs.Items[L"a.txt"].ullSize==5 && Docs.Items[L"a.txt"].bSizeKnown);
		CHECK(Docs.Items[L"a.txt"].dwFlags==ITEM_HIDDEN);
		CHECK(Docs.Items[L"sub"].dwFlags==ITEM_FOLDER);
		CHECK((Docs.Items[L"sub"].dwCapabilities & (CAP_CREATE|CAP_DELETE))==(CAP_CREATE|CAP_DELETE));

		Names Drives;
		CHECK(f.pProvider->Enumerate(L"",&Drives,nullptr)==S_OK);
		CHECK(Drives.Items.count(f.strRoot.substr(0,2))==1);

		Names Drive;
		CHECK(f.pProvider->GetItemInfo(f.strRoot.substr(0,2).c_str(),&Drive)==S_OK);
		CHECK(!(Drive.Items.begin()->second.dwCapabilities & (CAP_DELETE|CAP_RENAME|CAP_MOVE)));

		CHECK(f.pProvider->Enumerate(f.Path(L"docs\\a.txt").c_str(),&Docs,nullptr)==HRESULT_FROM_WIN32(ERROR_DIRECTORY));
		CHECK(FAILED(f.pProvider->GetItemInfo(f.Path(L"nothing").c_str(),&Docs)));

		Space_t Space={};
		CHECK(f.pProvider->GetSpace(f.strRoot.c_str(),&Space)==S_OK);
		CHECK(Space.ullTotal>=Space.ullFree && Space.ullTotal>0);
	}

	void TestShellParse()
	{
		DiskFixture f;
		std::wstring strTyped=L" \""+f.Path(L"docs")+L"\\\" ";
		String Parsed;
		CHECK(f.pProvider->Parse(strTyped.c_str(),&Parsed)==S_OK);
		CHECK(Parsed.str==f.Path(L"docs"));
		CHECK(f.pProvider->Parse(L"docs\\a.txt",&Parsed)==E_INVALIDARG);
		CHECK(f.pProvider->Parse(f.Path(L"docs\\..\\out").c_str(),&Parsed)==E_INVALIDARG);
		CHECK(f.pProvider->Parse(f.Path(L"nothing").c_str(),&Parsed)==HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND));
	}

	void TestShellDisplayPathAndThumbnail()
	{
		DiskFixture f;
		String Shown;
		CHECK(f.pProvider->GetDisplayPath(f.Path(L"docs").c_str(),&Shown)==S_OK);
		CHECK(Shown.str==f.Path(L"docs"));

		/* What is shown can be typed back. */
		String Parsed;
		CHECK(f.pProvider->Parse(Shown.str.c_str(),&Parsed)==S_OK);
		CHECK(Parsed.str==f.Path(L"docs"));

		HBITMAP hBitmap=reinterpret_cast<HBITMAP>(1);
		CHECK(f.pProvider->GetThumbnail(f.Path(L"docs\\a.txt").c_str(),96,&hBitmap)==E_NOTIMPL);
		CHECK(hBitmap==NULL);
	}

	/* Nothing may be changed through a path that is relative, or that is a whole drive or share. */
	void TestShellRefusals()
	{
		DiskFixture f;
		CHECK(f.pProvider->Delete(L"docs",DELETE_PERMANENT,nullptr)==E_INVALIDARG);
		CHECK(f.pProvider->Delete(L"",DELETE_PERMANENT,nullptr)==E_INVALIDARG);
		CHECK(f.pProvider->Delete(f.strRoot.substr(0,2).c_str(),DELETE_PERMANENT,nullptr)==E_ACCESSDENIED);
		CHECK(f.pProvider->Delete(L"\\\\server\\share",DELETE_PERMANENT,nullptr)==E_ACCESSDENIED);
		CHECK(f.pProvider->CreateFolder(f.strRoot.c_str(),L"trailing.")==E_INVALIDARG);
		CHECK(f.pProvider->MoveWithin(f.Path(L"docs").c_str(),f.Path(L"docs\\sub").c_str())==E_INVALIDARG);
		CHECK(Exists(f.Path(L"docs\\a.txt")));
	}

	void TestShellChanges()
	{
		DiskFixture f;
		Events Listener;
		f.pProvider->Watch(&Listener);

		CHECK(f.pProvider->CreateFolder(f.strRoot.c_str(),L"new")==S_OK);
		CHECK(f.pProvider->CreateFolder(f.strRoot.c_str(),L"new")==HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS));
		CHECK(RenameItem(f.pProvider,f.Path(L"docs\\a.txt"),L"z.txt")==S_OK);
		CHECK(RenameItem(f.pProvider,f.Path(L"docs\\z.txt"),L"Z.txt")==S_OK);
		CHECK(RenameItem(f.pProvider,f.Path(L"docs\\Z.txt"),L"sub")==HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS));
		CHECK(f.pProvider->CopyWithin(f.Path(L"docs\\Z.txt").c_str(),f.Path(L"out").c_str())==S_OK);
		CHECK(f.pProvider->MoveWithin(f.Path(L"docs\\sub").c_str(),f.Path(L"out").c_str())==S_OK);
		CHECK(ReadWholeFile(f.Path(L"out\\Z.txt"))=="alpha");
		CHECK(ReadWholeFile(f.Path(L"out\\sub\\b.txt"))=="beta");
		CHECK(!Exists(f.Path(L"docs\\sub")));
		CHECK(f.pProvider->Delete(f.Path(L"out").c_str(),DELETE_PERMANENT,nullptr)==S_OK);
		CHECK(!Exists(f.Path(L"out")));

		std::vector<ChangeType_t> Expected={CHANGE_CREATED,CHANGE_RENAMED,CHANGE_RENAMED,CHANGE_CREATED,CHANGE_RENAMED,
			CHANGE_DELETED};
		CHECK(Listener.Types==Expected);
		f.pProvider->Unwatch(&Listener);
	}

	void TestShellStreams()
	{
		DiskFixture f;
		ItemInfo_t Item={};
		Item.pszName=L"new.txt";

		IStream *pStream=nullptr;
		CHECK(f.pProvider->Create(f.Path(L"out").c_str(),Item,&pStream)==S_OK);

		if (pStream)
		{
			ULONG ulWritten=0;
			pStream->Write("data",4,&ulWritten);
			CHECK(!Exists(f.Path(L"out\\new.txt")));
			pStream->Release();
		}

		/* Released without Commit(), so nothing is left. */
		Names Out;
		CHECK(f.pProvider->Enumerate(f.Path(L"out").c_str(),&Out,nullptr)==S_OK);
		CHECK(Out.Items.empty());

		Item.pszName=L"a.txt";
		CHECK(f.pProvider->Create(f.Path(L"docs").c_str(),Item,&pStream)==HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS));
	}

	/* The operations of the application, on real files. */
	void TestShellOperations()
	{
		DiskFixture f;
		TransferOptions_t Copy;
		CHECK(Transfer(f.pProvider,f.Path(L"docs"),f.pProvider,f.Path(L"out"),Copy)==S_OK);
		CHECK(ReadWholeFile(f.Path(L"out\\docs\\sub\\b.txt"))=="beta");

		CHECK(Transfer(f.pProvider,f.Path(L"docs\\a.txt"),f.pProvider,f.Path(L"docs"),Copy)==S_OK);
		CHECK(ReadWholeFile(f.Path(L"docs\\a - Copy.txt"))=="alpha");

		/* Between two providers, which goes through the streams. */
		IStorageProvider *pOther=nullptr;
		CreateShellProvider(nullptr,&pOther);
		TransferOptions_t Move;
		Move.bMove=true;
		CHECK(Transfer(f.pProvider,f.Path(L"docs\\sub"),pOther,f.strRoot,Move)==S_OK);
		CHECK(ReadWholeFile(f.Path(L"sub\\b.txt"))=="beta");
		CHECK(!Exists(f.Path(L"docs\\sub")));
		pOther->Release();
	}

	void TestShellRecycle()
	{
		DiskFixture f;
		CHECK(DeleteItem(f.pProvider,f.Path(L"docs\\a.txt"))==S_OK);
		CHECK(!Exists(f.Path(L"docs\\a.txt")));
	}
}

void RunShellProviderTests(bool bRecycleBin)
{
	TestShellBrowsing();
	TestShellParse();
	TestShellDisplayPathAndThumbnail();
	TestShellRefusals();
	TestShellChanges();
	TestShellStreams();
	TestShellOperations();

	if (bRecycleBin)
		TestShellRecycle();
}
