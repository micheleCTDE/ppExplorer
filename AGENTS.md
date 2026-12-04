# AGENTS.md

Guidance for AI coding agents working in this repository.

## Project overview

ppExplorer is a tabbed Windows file manager written in C++ against the Win32 and COM APIs. It does not use MFC or ATL. It is a fork of Explorer++ (the main class is `Explorerplusplus`). The code is Windows-only, with no cross-platform layer.

## Repository layout

The repository contains only `.git/` and `src/`. There is no README, LICENSE, `.gitignore`, test suite, or CI configuration.

All source lives under `src/++Explorer/`. The solution file is `src/++Explorer/++Explorer__trunk__.sln`, and it contains four projects:

- `++Explorer/` is the application. It holds `WinMain.cpp`, the main window class `Explorerplusplus` (`++Explorer.cpp` and `++Explorer.h`), tabs, toolbars, menus, dialogs, and settings. It also holds `GenerateVersion.ps1` and `Version.h.tmpl`.
- `ShellBrowser/` holds the per-tab file list (`CShellBrowser`): navigation, sorting, columns, filtering, thumbnails, and drag and drop.
- `MyTreeView/` holds the folder tree pane (`CMyTreeView`): drive monitoring and lazy loading of subfolders.
- `Helper/` holds shared utilities: the bookmark model, custom menus, the shell context menu, file operations and undo, `DirectoryMonitor`, drop handlers, registry helpers, and shell helpers.

Dependencies run in one direction. `++Explorer` depends on `ShellBrowser` and `MyTreeView`, and both of those depend on `Helper`.

## Build

- Requirements: Visual Studio 2012 build tools (platform toolset `v110`; the `.sln` is in VS 2010 format) and the Windows SDK. The code does not use Boost. The project files still reference `$(BOOST)`, which is no longer needed and can be removed in a follow-up.
- Configurations: `Debug|Win32`, `Debug|x64`, `Release|Win32`, `Release|x64`.
- Build from a developer prompt, for example: `msbuild "src\++Explorer\++Explorer__trunk__.sln" /p:Configuration=Release /p:Platform=x64`. This command has not been run against this repository.
- Every `++Explorer` configuration runs a pre-build step: `GenerateVersion.ps1` writes `Version.h` from `Version.h.tmpl`. The version string is derived from git (commit count and short hash), so git must be on `PATH`. `Version.h` is generated and is not in the repository. Edit `Version.h.tmpl` or `GenerateVersion.ps1`, never `Version.h`.
- Release builds set `TreatWarningAsError=true` at warning level 4, and they use whole-program optimization. New code must compile without warnings.
- Win32 builds target `MachineX86`. x64 builds define `WIN64`.

## Testing

There are no automated tests and no CI. To verify a change, build the affected configuration(s) and run `++Explorer.exe` manually against the feature you changed.

## Code conventions

Match the style of the file you are editing. These are the dominant patterns:

- Indent with tabs. Put braces on their own lines for functions and blocks.
- Most code has no spaces around `=` or comparison operators, for example `m_iCurrTabNum=-1` and `if (hFile!=INVALID_HANDLE_VALUE)`. The style varies between files, so follow the surrounding code.
- The build is Unicode. Use `TCHAR`, `_T()`, `StringCchCopy`, `StringCchPrintf`, and `lstrcmp`. Do not use `char`-based string functions.
- Each project has a `stdafx.h` and `stdafx.cpp` precompiled header. Include `stdafx.h` first in every `.cpp` file.
- Members are prefixed `m_` (`m_hListView`, `m_iCurrTabId`). Hungarian-style prefixes are used throughout: `h` for handles, `i` for ints, `sz` for strings, `p` for pointers, `b` for booleans, `dw` for DWORDs.
- Message handlers are named `OnXxx`. Dialog procedures are named `XxxProc`, and each has a free-function `XxxProcStub` that forwards to the object. The same stub pattern is used for subclass procedures.
- Shell PIDLs returned by shell APIs are freed with `CoTaskMemFree`. Copy them with `ILClone`.
- COM objects are reference-counted through `AddRef` and `Release`.
- Multiple memory styles coexist: raw `new`/`delete`, `malloc`/`free`, `std::list`, and `std::wstring`. Prefer the style already used in the function you are changing.
- Shared state touched by worker threads or directory-change callbacks is protected by existing critical sections: `g_csDirMonCallback`, `m_csDirectoryAltered`, `m_column_cs`, `m_folder_cs`, and `m_cs`. Use them when you touch that state.

## Where to make changes

- Command handlers and other message handling are declared in `++Explorer.h`. They are implemented in files named after their area, such as `TabHandler.cpp`, `TreeViewHandler.cpp`, `ListViewHandler.cpp`, `BookmarkHandler.cpp`, `ApplicationToolbarHandler.cpp`, and `ShellContextMenuHandler.cpp`.
- Settings loading and saving are declared in `++Explorer.h` (`LoadAllSettings`, `SaveAllSettings`, and related functions). Shared registry helpers are in `Helper/RegistrySettings.cpp`.
- Before adding a dialog, read `Helper/BaseDialog.h` and an existing dialog such as `SearchDialog.cpp` to match the pattern.
- Command and toolbar IDs live in `MainResource.h` and `resource.h`. Keep them within the ranges defined in `++Explorer_internal.h`. That header says all identifiers must stay below 70000.

## Architecture notes

- Each tab consists of one list view (`m_hListView[id]`), one `CShellBrowser` (`m_pShellBrowser[id]`), and one entry in the tab control. Tab IDs come from `GenerateUniqueTabId()` and are capped at `MAX_TABS` (100).
- A tab control item stores its internal tab ID in `TCITEM.lParam`. Do not assume the tab index equals the tab ID. Look the ID up with `TabCtrl_GetItem`.
- The active tab is tracked by `m_iCurrTabId`, `m_pActiveShellBrowser`, and `m_hActiveListView`.
- Directory changes are watched by `CDirectoryMonitor`, which uses `ReadDirectoryChangesW`. Callbacks reach `Explorerplusplus::DirectoryAlteredCallback` and the per-browser handlers. Closing a tab stops its monitor.
- Icons, columns, folder sizes, and thumbnails are filled in by worker threads, which deliver results through APCs (`FindThumbnailAPC`, `SetAllColumnDataAPC`).
- Two bookmark models coexist in `Helper/Bookmark.h`: the older `CBookmark` with `Bookmark_t`, which the application uses, and the `BookmarkFolder`/`Bookmark` classes, which derive from `BookmarkItem` and are not referenced outside `Bookmark.cpp`. Check which one the code you are changing uses.

## Known issues and gotchas

- Single-instance is not enforced. `WinMain` creates a named mutex called `++Explorer`, but it never checks whether the mutex already existed.
- Several `MICHELE` comments mark unfinished work. For example, `ToolbarStatus_t` in `++Explorer.h` is an empty struct with a note saying it still needs toolbar information and flags.
- `WinMain` checks for Windows XP or later at startup. Newer APIs need runtime checks.
- There is no `.gitignore`. Build output (`Debug\`, `Release\`, `x64\`, `*.obj`, `*.pdb`) will appear as untracked files, so do not commit it.
- This clone sets `core.symlinks=false` and `core.filemode=false`. Do not rely on symlinks in the repository, because they will not work on Windows.

## Git

- The `main` branch tracks `origin` at `https://github.com/micheleCTDE/ppExplorer.git`.
- Commit subjects are short and imperative, for example "Use git commit count and short hash for version string".
