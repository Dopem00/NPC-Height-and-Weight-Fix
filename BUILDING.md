# Building NPC-Height-and-Weight-Fix

Windows 10 or 11, 64 bit. You do not need the game.

## 1. Programs

- [Visual Studio 2022](https://visualstudio.microsoft.com/) or its Build Tools, with "Desktop development with C++". It
  brings CMake and Ninja.
- [Git](https://git-scm.com/)
- [PowerShell 7](https://github.com/PowerShell/PowerShell)

## 2. Libraries

The folders can be anywhere. Keep the paths short and without spaces.

```powershell
git clone https://github.com/microsoft/vcpkg C:\src\vcpkg
C:\src\vcpkg\bootstrap-vcpkg.bat -disableMetrics
git clone --branch v12.1.0 --depth 1 --recurse-submodules https://github.com/alandtse/CommonLibVR C:\src\CommonLibVR
```

Clone vcpkg in full, without `--depth`: `vcpkg.json` names the exact versions of the other libraries, and vcpkg finds them
in its history. It gets and builds them in the first build, so the first one takes longer.

## 3. Build

In PowerShell 7, in the folder of this repository:

```powershell
.\scripts\build.ps1 -CommonLib C:\src\CommonLibVR -Vcpkg C:\src\vcpkg
```

The zip is in `dist\`. Only the tests:

```powershell
.\scripts\test.ps1
```
