# Building from source

Install Visual Studio 2022 Build Tools with MSVC v143 x86 tools and the Windows SDK.

- `src/language-switcher/` contains the ASI source and export definitions.
- `src/translations/` contains the Mod Loader adapter and its interface.
- `modloader/` contains the [Mod Loader 0.3.10 C API header](https://github.com/thelink2012/modloader/blob/v0.3.10/include/modloader/modloader.h).
- `build/msvc-x86/` contains compiler output. Keep release archives in `releases/`.

## LanguageSwitcher.asi

Run these commands from the repository root.

```powershell
git clone https://github.com/DK22Pac/plugin-sdk.git
git -C plugin-sdk checkout 15f15b60bbf74c106e1b496ff92c98764abf4605
.\build.ps1 -PluginSdk .\plugin-sdk
```

Use `-PluginSdk` to specify an existing SDK checkout. The default location is a sibling directory named `plugin-sdk`.

## translations.dll

The adapter builds with the included Mod Loader header.

```powershell
.\build.ps1 -Translations
```

Both targets build for Win32 and use `dumpbin` to verify the architecture and inspect exports and dependencies.
