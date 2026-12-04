# ppExplorer

ppExplorer is a tabbed file manager for Windows, written in C++ against the Win32 and COM APIs. It is a fork of [Explorer++](https://explorerplusplus.com/).

## Features

- Tabbed browsing, with duplicate, close, reopen-closed, and drag-to-reorder tabs
- Details and thumbnail views, with sortable and configurable columns
- A folder tree pane that follows the active tab, and a drives toolbar
- Back and forward history
- Bookmarks organized in folders, with an optional bookmark toolbar
- An application toolbar for launching programs with parameters
- File-list filtering by pattern, with optional regex
- Mass rename, split file, merge file, and file attribute dialogs
- Automatic refresh when files change on disk

## Requirements

- Windows XP or later
- Visual Studio 2012 build tools (platform toolset `v110`)
- The Windows SDK
- [Boost](https://www.boost.org/), with the `BOOST` environment variable pointing at its root directory

## Repository layout

- `src/++Explorer/++Explorer/`: the application, including the main window, tabs, menus, dialogs, and settings
- `src/++Explorer/ShellBrowser/`: the file list shown in each tab
- `src/++Explorer/MyTreeView/`: the folder tree pane
- `src/++Explorer/Helper/`: shared utilities, such as bookmarks, menus, file operations, and directory monitoring

The solution file is `src/++Explorer/++Explorer__trunk__.sln`. It has Debug and Release configurations for Win32 and x64.

## Building

Open the solution in Visual Studio, or build it from a developer prompt:

```
msbuild "src\++Explorer\++Explorer__trunk__.sln" /p:Configuration=Release /p:Platform=x64
```

Each build generates `Version.h` from `Version.h.tmpl`, using git to supply the version string, so git must be on your `PATH`.

## Contributing

See [AGENTS.md](AGENTS.md) for the build details, code conventions, and known issues. [CLAUDE.md](CLAUDE.md) imports the same file for Claude Code.

## License

ppExplorer is licensed under the [GNU General Public License, version 2](https://www.gnu.org/licenses/old-licenses/gpl-2.0.html) (GPL-2.0).
