# Contributing

## Development setup

- Windows 10 22H2 or Windows 11
- Visual Studio with the Desktop development with C++ workload
- CMake and Ninja
- Windows App SDK 1.8 development packages restored with WinApp CLI

Open the repository folder in Visual Studio, choose `x64-Debug`, and build. Debug writes diagnostics to the console. Use `x64-Release` for the GUI build.

## Changes

- Keep the app read-only toward other processes except for explicit, user-triggered window commands.
- Avoid injecting code, opening process memory, installing drivers, or requesting administrator access.
- Keep UI work on the WinUI dispatcher and do window enumeration off the UI thread.
- Describe the behavior change and the Windows versions/configurations used to verify it in pull requests.

## Pull requests

Keep each change focused. Include the reason for the change, visible behavior changes, and build or manual verification results. Do not include `out/`, `.winapp/`, executable files, or local build archives.
