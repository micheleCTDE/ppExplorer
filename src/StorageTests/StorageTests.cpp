#include "stdafx.h"
#include <cstdio>
#include <string>
#include <vector>
#include "Check.h"
#include "FakeProvider.h"
#include "../Storage/ChangeHub.h"
#include "../Storage/Operations.h"

using namespace NStorage;

int g_iChecks=0;
int g_iFailures=0;

struct Resolver : public IConflictResolver
{
	explicit Resolver(ConflictAction_t InAction) : Action(InAction) {}

	ConflictAction_t Resolve(LPCWSTR,bool) override
	{
		return Action;
	}

	ConflictAction_t Action;
};

struct AlwaysCancel : public ICancel
{
	bool IsCancelled() override
	{
		return true;
	}
};

struct Recorder : public IChangeSink
{
	std::vector<std::wstring> Events;

	void OnChange(LPCWSTR pszProviderId,ChangeType_t Type,LPCWSTR pszPath,LPCWSTR pszNewPath) override
	{
		std::wstring strEvent=std::wstring(pszProviderId)+L" "+std::to_wstring(Type)+L" "+pszPath;

		if (pszNewPath)
			strEvent+=std::wstring(L" > ")+pszNewPath;

		Events.push_back(strEvent);
	}
};

/* A disk and a phone with a few items on each. */
struct Fixture
{
	Fixture() : Disk(L"disk"),Phone(L"phone")
	{
		Disk.AddFolder(L"C");
		Disk.AddFolder(L"C\\docs");
		Disk.AddFile(L"C\\docs\\a.txt","alpha");
		Disk.AddFolder(L"C\\docs\\sub");
		Disk.AddFile(L"C\\docs\\sub\\b.txt","beta");
		Disk.AddFolder(L"C\\out");

		Phone.m_dwProviderFlags=PROVIDER_SINGLE_STREAM;
		Phone.AddFolder(L"Pixel");
		Phone.AddFolder(L"Pixel\\DCIM");
		Phone.AddFile(L"Pixel\\DCIM\\photo.jpg",std::string(700000,'x'));
		Phone.AddFolder(L"Pixel\\Music");
	}

	CFakeProvider Disk;
	CFakeProvider Phone;
};

static TransferOptions_t Move(IConflictResolver *pResolver=nullptr)
{
	TransferOptions_t Options;
	Options.bMove=true;
	Options.pResolver=pResolver;
	return Options;
}

static TransferOptions_t Copy(IConflictResolver *pResolver=nullptr)
{
	TransferOptions_t Options;
	Options.pResolver=pResolver;
	return Options;
}

static void TestCopyBetweenProviders()
{
	Fixture f;
	CHECK(Transfer(&f.Disk,L"C\\docs",&f.Phone,L"Pixel\\Music",Copy())==S_OK);
	CHECK(f.Phone.Read(L"Pixel\\Music\\docs\\a.txt")=="alpha");
	CHECK(f.Phone.Read(L"Pixel\\Music\\docs\\sub\\b.txt")=="beta");
	CHECK(f.Disk.Exists(L"C\\docs\\a.txt"));

	/* Larger than the copy buffer. */
	CHECK(Transfer(&f.Phone,L"Pixel\\DCIM\\photo.jpg",&f.Disk,L"C\\out",Copy())==S_OK);
	CHECK(f.Disk.Read(L"C\\out\\photo.jpg")==std::string(700000,'x'));
	CHECK(f.Disk.m_iOpenStreams==0 && f.Phone.m_iOpenStreams==0);
}

static void TestMoveBetweenProviders()
{
	Fixture f;
	CHECK(Transfer(&f.Disk,L"C\\docs",&f.Phone,L"Pixel",Move())==S_OK);
	CHECK(f.Phone.Read(L"Pixel\\docs\\sub\\b.txt")=="beta");
	CHECK(!f.Disk.Exists(L"C\\docs"));
}

static void TestNativeCopyAndMove()
{
	Fixture f;
	CHECK(Transfer(&f.Disk,L"C\\docs\\a.txt",&f.Disk,L"C\\out",Copy())==S_OK);
	CHECK(Transfer(&f.Disk,L"C\\docs\\sub",&f.Disk,L"C\\out",Move())==S_OK);
	CHECK(f.Disk.m_iNativeCalls==2);
	CHECK(f.Disk.Read(L"C\\out\\sub\\b.txt")=="beta");
	CHECK(!f.Disk.Exists(L"C\\docs\\sub"));
}

/* A phone that cannot move by itself, and cannot read and write together. */
static void TestStagedMoveOnPhone()
{
	Fixture f;
	f.Phone.m_bNativeCopyMove=false;
	CHECK(Transfer(&f.Phone,L"Pixel\\DCIM\\photo.jpg",&f.Phone,L"Pixel\\Music",Move())==S_OK);
	CHECK(f.Phone.Read(L"Pixel\\Music\\photo.jpg")==std::string(700000,'x'));
	CHECK(!f.Phone.Exists(L"Pixel\\DCIM\\photo.jpg"));
	CHECK(f.Phone.m_iOpenStreams==0);
}

static void TestCopyIntoSameFolder()
{
	Fixture f;
	CHECK(Transfer(&f.Disk,L"C\\docs\\a.txt",&f.Disk,L"C\\docs",Copy())==S_OK);
	CHECK(Transfer(&f.Disk,L"C\\docs\\a.txt",&f.Disk,L"C\\docs",Copy())==S_OK);
	CHECK(f.Disk.Read(L"C\\docs\\a - Copy.txt")=="alpha");
	CHECK(f.Disk.Read(L"C\\docs\\a - Copy (2).txt")=="alpha");

	/* A move onto itself changes nothing. */
	CHECK(Transfer(&f.Disk,L"C\\docs\\a.txt",&f.Disk,L"C\\docs",Move())==S_OK);
	CHECK(f.Disk.Exists(L"C\\docs\\a.txt"));
}

static void TestConflicts()
{
	Fixture f;
	f.Disk.AddFile(L"C\\out\\A.TXT","old");

	CHECK(Transfer(&f.Disk,L"C\\docs\\a.txt",&f.Disk,L"C\\out",Move())==S_FALSE);
	CHECK(f.Disk.Read(L"C\\out\\a.txt")=="old" && f.Disk.Exists(L"C\\docs\\a.txt"));

	Resolver Cancel(CONFLICT_CANCEL);
	CHECK(Transfer(&f.Disk,L"C\\docs\\a.txt",&f.Disk,L"C\\out",Copy(&Cancel))==HRESULT_FROM_WIN32(ERROR_CANCELLED));

	Resolver KeepBoth(CONFLICT_KEEP_BOTH);
	CHECK(Transfer(&f.Disk,L"C\\docs\\a.txt",&f.Disk,L"C\\out",Copy(&KeepBoth))==S_OK);
	CHECK(f.Disk.Read(L"C\\out\\a - Copy.txt")=="alpha");

	Resolver Replace(CONFLICT_REPLACE);
	CHECK(Transfer(&f.Disk,L"C\\docs\\a.txt",&f.Disk,L"C\\out",Copy(&Replace))==S_OK);
	CHECK(f.Disk.Read(L"C\\out\\a.txt")=="alpha");
	CHECK(f.Disk.CountChildren(L"C\\out")==2);
}

static void TestMergeKeepsSkippedSources()
{
	Fixture f;
	f.Phone.AddFolder(L"Pixel\\docs");
	f.Phone.AddFile(L"Pixel\\docs\\a.txt","old");

	struct FilesSkipFoldersMerge : public IConflictResolver
	{
		ConflictAction_t Resolve(LPCWSTR,bool bFolder) override
		{
			return bFolder ? CONFLICT_REPLACE : CONFLICT_SKIP;
		}
	} MergeResolver;

	CHECK(Transfer(&f.Disk,L"C\\docs",&f.Phone,L"Pixel",Move(&MergeResolver))==S_FALSE);
	CHECK(f.Disk.Read(L"C\\docs\\a.txt")=="alpha");
	CHECK(!f.Disk.Exists(L"C\\docs\\sub"));
	CHECK(f.Phone.Read(L"Pixel\\docs\\a.txt")=="old");
	CHECK(f.Phone.Read(L"Pixel\\docs\\sub\\b.txt")=="beta");
}

static void TestFailedTransfersLoseNothing()
{
	Fixture f;
	f.Phone.AddFile(L"Pixel\\Music\\a.txt","old");
	Resolver Replace(CONFLICT_REPLACE);

	f.Phone.m_bFailWrites=true;
	CHECK(FAILED(Transfer(&f.Disk,L"C\\docs\\a.txt",&f.Phone,L"Pixel\\Music",Move(&Replace))));
	CHECK(f.Disk.Read(L"C\\docs\\a.txt")=="alpha");
	CHECK(f.Phone.Read(L"Pixel\\Music\\a.txt")=="old");
	CHECK(f.Phone.CountChildren(L"Pixel\\Music")==1);
	f.Phone.m_bFailWrites=false;

	f.Disk.m_bTruncateReads=true;
	CHECK(FAILED(Transfer(&f.Disk,L"C\\docs\\a.txt",&f.Phone,L"Pixel\\DCIM",Move())));
	CHECK(f.Disk.Exists(L"C\\docs\\a.txt"));
	CHECK(!f.Phone.Exists(L"Pixel\\DCIM\\a.txt"));
	f.Disk.m_bTruncateReads=false;

	AlwaysCancel Cancel;
	TransferOptions_t Options=Move();
	Options.pCancel=&Cancel;
	CHECK(Transfer(&f.Disk,L"C\\docs",&f.Phone,L"Pixel",Options)==HRESULT_FROM_WIN32(ERROR_CANCELLED));
	CHECK(f.Disk.Exists(L"C\\docs\\sub\\b.txt"));
}

static void TestRefusedTransfers()
{
	Fixture f;
	CHECK(Transfer(&f.Disk,L"C\\docs",&f.Disk,L"C\\docs\\sub",Copy())==E_INVALIDARG);
	CHECK(Transfer(&f.Disk,L"C\\nothing",&f.Disk,L"C\\out",Copy())==HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND));

	f.Phone.SetCapabilities(L"Pixel\\DCIM\\photo.jpg",CAP_COPY);
	CHECK(Transfer(&f.Phone,L"Pixel\\DCIM\\photo.jpg",&f.Disk,L"C\\out",Move())==E_ACCESSDENIED);
	CHECK(!f.Disk.Exists(L"C\\out\\photo.jpg"));
	CHECK(DeleteItem(&f.Phone,L"Pixel\\DCIM\\photo.jpg")==E_ACCESSDENIED);
	CHECK(RenameItem(&f.Phone,L"Pixel\\DCIM\\photo.jpg",L"x.jpg")==E_ACCESSDENIED);

	f.Phone.SetCapabilities(L"Pixel\\Music",CAP_COPY);
	CHECK(Transfer(&f.Disk,L"C\\docs\\a.txt",&f.Phone,L"Pixel\\Music",Copy())==E_ACCESSDENIED);
}

static void TestRenameDeleteNewFolder()
{
	Fixture f;
	CHECK(RenameItem(&f.Disk,L"C\\docs\\a.txt",L"z.txt")==S_OK);
	CHECK(f.Disk.Read(L"C\\docs\\z.txt")=="alpha");
	CHECK(RenameItem(&f.Disk,L"C\\docs\\z.txt",L"Z.txt")==S_OK);
	CHECK(RenameItem(&f.Disk,L"C\\docs\\z.txt",L"sub")==HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS));
	CHECK(RenameItem(&f.Disk,L"C\\docs\\z.txt",L"a\\b")==E_INVALIDARG);

	CHECK(DeleteItem(&f.Disk,L"C\\docs")==S_OK);
	CHECK(!f.Disk.Exists(L"C\\docs"));
	CHECK(DeleteItem(&f.Disk,L"")==E_INVALIDARG);

	std::wstring strFirst;
	std::wstring strSecond;
	CHECK(NewFolder(&f.Disk,L"C\\out",&strFirst)==S_OK);
	CHECK(NewFolder(&f.Disk,L"C\\out",&strSecond)==S_OK);
	CHECK(strFirst==L"C\\out\\New Folder");
	CHECK(strSecond==L"C\\out\\New Folder (2)");
}

/* Merging a folder into one that contains it would move items into the folder that is deleted afterwards. */
static void TestMergeIntoOwnAncestor()
{
	Fixture f;
	f.Disk.AddFolder(L"C\\a");
	f.Disk.AddFolder(L"C\\a\\a");
	f.Disk.AddFolder(L"C\\a\\a\\a");
	f.Disk.AddFile(L"C\\a\\a\\a\\x.txt","keep");
	Resolver Replace(CONFLICT_REPLACE);

	CHECK(Transfer(&f.Disk,L"C\\a\\a",&f.Disk,L"C",Move(&Replace))==E_INVALIDARG);
	CHECK(f.Disk.Read(L"C\\a\\a\\a\\x.txt")=="keep");
}

static void TestChangeEvents()
{
	Fixture f;
	CChangeHub Hub;
	Recorder Listener;
	Hub.Subscribe(&Listener);
	f.Disk.Watch(&Hub);
	f.Phone.Watch(&Hub);

	Transfer(&f.Disk,L"C\\docs\\a.txt",&f.Phone,L"Pixel\\Music",Move());
	RenameItem(&f.Phone,L"Pixel\\Music\\a.txt",L"c.txt");

	std::vector<std::wstring> Expected={
		L"phone 0 Pixel\\Music\\a.txt",
		L"disk 1 C\\docs\\a.txt",
		L"phone 2 Pixel\\Music\\a.txt > Pixel\\Music\\c.txt"};
	CHECK(Listener.Events==Expected);

	Hub.Unsubscribe(&Listener);
	DeleteItem(&f.Disk,L"C\\out");
	CHECK(Listener.Events.size()==3);
}

int main(int argc,char *argv[])
{
	if (FAILED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED)))
		return 1;

	TestCopyBetweenProviders();
	TestMoveBetweenProviders();
	TestNativeCopyAndMove();
	TestStagedMoveOnPhone();
	TestCopyIntoSameFolder();
	TestConflicts();
	TestMergeKeepsSkippedSources();
	TestFailedTransfersLoseNothing();
	TestRefusedTransfers();
	TestRenameDeleteNewFolder();
	TestMergeIntoOwnAncestor();
	TestChangeEvents();
	RunShellProviderTests(argc>1 && strcmp(argv[1],"--recycle")==0);

	/* --android-list "Phone\Storage\folder" also prints the items of that folder, and --android-watch [seconds] waits for a
	phone to be pulled out and plugged in. */
	if (argc>1 && (strcmp(argv[1],"--android")==0 || strcmp(argv[1],"--android-list")==0 ||
		strcmp(argv[1],"--android-watch")==0 || strcmp(argv[1],"--android-write")==0))
		RunAndroidTests();

	CoUninitialize();

	printf("%d checks, %d failed\n",g_iChecks,g_iFailures);

	return g_iFailures ? 1 : 0;
}
