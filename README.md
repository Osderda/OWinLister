<p align="center">
  <img src=".github/assets/osderdadev-wordmark.svg" alt="OsderdaDev — Software" width="460" />
</p>

<p align="center">
  <strong>OWinLister</strong> · Windows window discovery and inspection
</p>

<p align="center">
  <a href="README.md">English</a> · <a href="README.tr.md">Türkçe</a>
</p>

<p align="center">
  <a href="https://osderdadev.com/windowlister"><img src="https://img.shields.io/badge/OsderdaDev-Web%20Page-8b5cf6?style=for-the-badge" alt="OsderdaDev Web Page" /></a>
</p>

<p align="center">
  <a href="https://github.com/Osderda/OWinLister/stargazers"><img src="https://img.shields.io/github/stars/Osderda/OWinLister?style=flat-square&color=8b5cf6" alt="GitHub stars" /></a>
  <a href="https://github.com/Osderda/OWinLister/network/members"><img src="https://img.shields.io/github/forks/Osderda/OWinLister?style=flat-square&color=64748b" alt="GitHub forks" /></a>
  <img src="https://hits.sh/github.com/Osderda/OWinLister.svg?style=flat-square&label=repo%20views&color=06b6d4" alt="Repository views" />
  <a href="LICENSE"><img src="https://img.shields.io/badge/license-MIT-22c55e?style=flat-square" alt="MIT License" /></a>
  <a href=".github/workflows/ci.yml"><img src="https://img.shields.io/github/actions/workflow/status/Osderda/OWinLister/ci.yml?style=flat-square&label=Windows%20build" alt="Windows CI build status" /></a>
  <img src="https://img.shields.io/badge/C%2B%2B-20-6b5ce7?style=flat-square" alt="C++20" />
  <img src="https://img.shields.io/badge/UI-WinUI%203-0078d4?style=flat-square" alt="WinUI 3" />
  <img src="https://img.shields.io/badge/platform-Windows%2010%20%2F%2011-475569?style=flat-square" alt="Windows 10 and 11" />
</p>

---
<img src="https://osderdadev.com/_next/image?url=%2Fimages%2Fowinlister-ui.png&w=1080&q=75"/>
<img src="https://osderdadev.com/_next/image?url=%2Fimages%2Fowinlister-details.png&w=1080&q=75"/>
---
OWinLister is a native Windows utility built with C++20 and WinUI 3. It helps you quickly find and inspect top-level windows, including hidden and tool windows, from one searchable list.

> **Web Page:** [osderdadev.com/windowlister](https://osderdadev.com/windowlister) · **Report an issue:** [GitHub Issues](https://github.com/OsderdaDev/OWinLister/issues)

## Features

- **Live discovery:** Scans windows on a background thread and applies changes without resetting the list or its scroll position.
- **Fast search:** Search by title, process name or path, PID, HWND, and window class.
- **Flexible filters:** Include hidden, zero-size, untitled, owned, and tool windows from Options.
- **Sorting:** Sort by title, process, PID, size, state, and style values in either direction. Bring new or recently closed windows to the top.
- **Detailed inspection:** View window class, position and size, owner and parent, state, style values, and decoded `WS_*` / `WS_EX_*` flags.
- **Selection and actions:** Select one row or use Ctrl-click for multiple rows. The context menu can show, hide, minimize, maximize, center, bring forward, or close selected windows.
- **Export and copy:** Export visible rows to CSV or copy selected window details.
- **Event highlighting:** Newly opened and recently closed windows receive a temporary status color that fades into the list background.
- **Diagnostics:** Debug builds log to the console; the app also keeps a user-local diagnostics file.

## Search examples

```text
pid:1234
name:chrome
title:"Settings"
class:CabinetWClass
path:windows
hwnd:0x123
state:hidden
-name:explorer
```

Separate terms with spaces to require all of them. Prefix a term with `-` to exclude matches. Use quotes for values containing spaces.

## Keyboard shortcuts

| Shortcut | Action |
| --- | --- |
| `F5` | Refresh the window list |
| `Ctrl+F` | Focus the search box |
| `Ctrl+E` | Export visible rows to CSV |

## Requirements

- Windows 10 22H2 or Windows 11, x64.
- Visual Studio 2026 with the **Desktop development with C++** workload.
- CMake, Ninja, and WinApp CLI.
- Windows App SDK 1.8 development packages on the build machine.

## Build

Restore the project dependencies first:

```powershell
winapp restore
```

Then open the repository folder in Visual Studio with **File → Open → Folder** and select the `x64-Debug` or `x64-Release` preset. You can also build from PowerShell:

```powershell
cmake --preset x64-Debug
cmake --build --preset x64-Debug

cmake --preset x64-Release
cmake --build --preset x64-Release
```

`x64-Debug` opens a console for scan and error logs. `x64-Release` builds as a regular desktop GUI app.

## Deployment

The MSVC C/C++ runtime is statically linked (`/MT`), so users do not need to install the VC++ Redistributable. The Windows App SDK bootstrap and other available helper DLLs are copied next to the executable under `runtimes/x64`.

**Windows App SDK Framework:** This CMake build does not currently bundle the Framework package. The target PC must have a compatible Windows App SDK Runtime/Framework installed for this WinUI 3 app to run. A fully install-free deployment also needs the self-contained Framework payload and the matching self-contained C++ / registration-free WinRT setup. See Microsoft's [self-contained deployment guide](https://learn.microsoft.com/windows/apps/package-and-deploy/self-contained-deploy/deploy-self-contained-apps).

## Security and scope

OWinLister uses `EnumWindows`, `GetWindowText`, `GetWindowRect`, `GetWindowLongPtr`, DWM window-state queries, and `QueryFullProcessImageName` with `PROCESS_QUERY_LIMITED_INFORMATION`. It does not inject code, read or write other processes' memory, use hooks or drivers, or require administrator privileges.

Protected processes may deny access to their image path; window scanning continues. Window commands run only after the user selects and invokes them. This design does not guarantee compatibility with every third-party anti-cheat policy.

Settings and diagnostics are stored under `%LOCALAPPDATA%\OWinLister`. Remove usernames, private paths, and window titles before sharing Debug logs.

## Contributing and security reports

See [CONTRIBUTING.md](CONTRIBUTING.md) for contribution guidance and [SECURITY.md](SECURITY.md) for vulnerability reports.

## License

OWinLister is distributed under the MIT License. See [LICENSE](LICENSE).

