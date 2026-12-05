# SA Language Hub

English · [Русский](README_RU.md)

**SA Language Hub** is a localization framework for **GTA San Andreas 1.0 US Hoodlum**. It brings the game's built-in languages, custom text and font packs, mod translations, and optional voice packs together under the native **Options → Language** menu.

- **Built-in languages.** Unlocks French, German, and Italian by default alongside English and Spanish.
- **Game translations.** Adds language packs with their own GXT text, font metrics, and textures. Text and fonts switch during the current session.
- **Mod translations (experimental).** Applies language-specific FXT files to frontend text, script help messages, and standard GTA script menus, including CLEO mods that use those paths.
- **Voice packs (experimental).** Selects audio archives for the saved language at startup when the feature is enabled.
- **Mod integration.** Exposes the active language ID and short code through the ASI API.

This repository contains the source and an INI template. Supply the translation and fonts separately.

## How it works

- The ASI inserts rows into GTA's active menu table. The game draws the entries at its normal spacing and handles navigation.
- When you select a pack, the game loads its GXT and the plugin applies the pack's metrics and textures to both stock font slots. Selecting a stock language restores the font set that was active before switching, including fonts supplied by another mod.
- Changes take effect immediately. The plugin saves the active pack ID in the INI's `[Selection]` section while `gta_sa.set` retains the last stock language. It restores the pack once the menu is initialized on the next launch.
- The menu can hold up to six additional languages. The number of available rows depends on the Language screen layout.

<img width="1919" height="1038" alt="image" src="https://github.com/user-attachments/assets/dbe45c04-a188-41a0-8ac5-7ef24ab3996d" />

## Install

When upgrading from an earlier release, remove the previous ASI and rename
your existing settings file to `LanguageHub.ini` to keep your selection and
configuration.

1. Put `LanguageHub.asi` and `LanguageHub.ini` together. With a regular ASI loader, install them in the game directory or `scripts`. With Mod Loader 0.3.10, use a dedicated folder under `modloader`. Install one copy of the ASI.
2. Set the paths to your GXT, DAT, and TXD in the INI. Each relative path is checked beside the ASI first, then in the game executable's directory. Absolute paths are also supported.
3. Start the game and select your language in **Options → Language**.

The INI template includes this Russian example:

```ini
[Language.Russian]
LanguageId=5
MenuLabel=Russian
NativeMenuLabel=Русский
TextFile=text\russian.gxt
FontMetricsFile=data\fonts_ru.dat
FontTextureFile=models\fonts_ru.txd
```

These paths expect files from the **SanLTD** or **MSLK** translation. The row reads **Russian** before activation and **Русский** once the Russian pack is active.

## Uninstall

1. Exit the game completely.
2. Remove `LanguageHub.asi`. You can also remove its INI and log, plus any language resources that were installed exclusively for this mod.

If an older build saved a custom language code and GTA fails to start, close GTA and rename the active `gta_sa.set` to `gta_sa.set.bak`. GTA will recreate its settings on the next launch. This resets game settings and controls. Save-game files are separate. The settings file usually lives in `Documents\GTA San Andreas User Files`, or in the location configured by a portable setup.

## Add another language

Create a `[Language.<ID>]` section with a unique, stable ID and point it to your pack. A Polish pack could use:

```ini
[Language.Polish]
LanguageId=7
MenuLabel=Polish
NativeMenuLabel=Polski
TextFile=text\polish.gxt
FontMetricsFile=data\fonts_pl.dat
FontTextureFile=models\fonts_pl.txd
```

| Setting | Requirements |
| --- | --- |
| `LanguageId` | Optional code exposed through the in-memory GTA language preference. Registered languages have a fixed code. Private packs can use 64–127. See [Language ID contract](LANGUAGE_IDS.md). |
| `MenuLabel` | Inactive label. Use printable ASCII so the current font can render it. |
| `NativeMenuLabel` | Active label. An empty value or unsupported glyphs fall back to `MenuLabel`. The plugin supports ASCII and the Cyrillic encoding used by the Russian pack in the template. Other alphabets do not have custom menu label encoding yet. |
| `TextFile` | A GTA SA PC GXT with 8-bit game text. The plugin checks the structure of its main and mission tables before loading. |
| `FontMetricsFile` | A DAT with `[FONT_ID]` sections 0 and 1. Each needs 208 `[PROP]` widths, `[UNPROP]`, and `[REPLACEMENT_SPACE_CHAR]`. |
| `FontTextureFile` | A TXD containing `font2` for slot 0 and `font1` for slot 1. The atlas glyph layout must match the GXT text bytes and DAT metrics. |

### What `LanguageId` means

`LanguageId` is the numeric language code. A section ID such as `Russian.SanLTD` identifies a particular translation and is saved in the INI. Two Russian translations can use different section IDs and share code `5`.

- **0–4** are the stock GTA codes. For stock English, the API returns `0` and `"english"`.
- **Registered languages** get their codes from the section ID prefix. For example, `LanguageId=5` is optional in both `[Language.Russian]` and `[Language.Russian.SanLTD]`. If specified, the value must match the [language code registry](LANGUAGE_IDS.md). Codes 15–63 are reserved for future assignments.
- **64–127** are private codes for unregistered packs. Choose an unused code such as `LanguageId=64`. Without a valid code, the API returns `-1` for the active pack and GTA retains the stock preference value.

With compatible hooks installed, the active code is exposed at `CMenuManager::m_nPrefsLanguage` (address `0xBA67CC` on 1.0 US Hoodlum) while the settings file uses the last stock code.

You can reorder the INI sections freely. If you rename a pack ID, select the language again in the game.

### Two translations for the same language

If `[Language.Russian]` already defines one translation, use a distinct pack ID for the second one. For example, to add SanLTD:

```ini
[Language.Russian.SanLTD]
LanguageId=5
MenuLabel=Russian (SanLTD)
TextFile=text\russian_sanltd.gxt
FontMetricsFile=data\fonts_sanltd.dat
FontTextureFile=models\fonts_sanltd.txd
```

Use the names of your own files. The GXT, DAT, and TXD must come from the same translation so that the text encoding and font layout match. After restarting, **Russian (SanLTD)** appears as a separate menu entry.

Both packs expose the Russian language code `5`. The INI stores the exact pack ID, such as `Russian.SanLTD`, so the ASI can restore the selected translation. Use an ASCII label for additional Russian sections. Cyrillic `NativeMenuLabel` encoding currently applies to `[Language.Russian]`.

## Translate mod text

Experimental FXT substitution is disabled by default. Set `EnableFxtTranslations=1`
under `[General]` in `LanguageHub.ini` and restart GTA to enable it.

Install Mod Loader and place `translations.dll` in
`modloader/.data/plugins/gta3/`. The DLL registers language-specific FXT
files from active mods. When you select the matching language, LanguageHub
can replace keyed frontend strings such as page titles, option labels, switch
values, and help text. The Mod Loader menu below is one example.

1. Find the keys in the mod's original FXT. Keep each key and translate the
   text after it. Preserve GTA formatting and control tags such as `~n~`.
2. Save the result as a UTF-8 file named `<name>.<language>.fxt`. For example,
   use `menu.ru.fxt` for Russian, `menu.ptb.fxt` for Brazilian Portuguese, or
   `menu.zht.fxt` for Traditional Chinese. See the [language codes](LANGUAGE_IDS.md).
3. Put the FXT in an active mod folder. You can distribute the translation
   as a separate mod, for example at
   `modloader/Modloader Russian Translation/text/menu.ru.fxt`. The `text`
   subfolder is optional.

An example for the Mod Loader menu:

```text
ML_FEO Настройки модов
ML_F0EL Ведение журнала
ML_H0E0 Включает или выключает это меню.~n~Требуется перезапуск игры.
```

You can translate only the keys you need. For other keys, the menu uses the
existing game or mod text. If multiple active mods translate the same key,
the translation from the mod with higher Mod Loader priority wins. Dynamic
entries such as `DYNAMIC` can be omitted. Switching languages in the menu
updates the active translations during the same game session.

The FXT integration covers frontend lookups, SCM help text, and standard
script menus, including CLEO mods that use those game commands. Keep the
original CLEO FXT in `cleo_text` and put the language-specific FXT in a
separate subfolder such as `translations`. The selected
language's GXT supplies the base game text, including mission and gameplay
strings. FXT values support printable ASCII and Russian Cyrillic with the
Russian Localization Support font atlas. Accented letters and other scripts
in FXT values require additional font encoding support.

## Voice packs

Voice pack switching is experimental and disabled by default.

Put each voice pack under `voicepacks/<language>/<pack>/audio/` in the GTA
San Andreas directory. Preserve the archive layout, including `SFX`,
`streams`, and any matching `CONFIG` files supplied with the pack.

```ini
[General]
EnableVoicePacks=1

[VoicePacks]
ru=akrobat
```

This example loads replacements from `voicepacks/ru/akrobat/audio/` when
the saved text language is Russian. Select the language in the game and
restart GTA to apply its audio. The flag defaults to `0`. A missing
mapping or replacement uses the existing audio path. The feature redirects
stock audio paths, so explicit audio replacements from other mods can take
priority. Use audio archives and lookup tables from the same pack.

See the [QA checklist](QA_CHECKLIST.md) for in-game verification.

## API for other mods

The ASI exports `GetCurrentLanguageId()` and `GetCurrentLanguageName()`. See
[the API reference](API.md) for return values and a `GetProcAddress` example.

## Compatibility and diagnostics

Set `UnlockStockLanguages=1` under `[General]` to show French, German, and Italian in the native language menu. These options use the game's existing GXT files. The default is `1`. Set it to `0` to hide them.

The target is **GTA San Andreas 1.0 US Hoodlum (x86)**. Without Mod Loader, the ASI uses the stock menu table. With Mod Loader 0.3.10, it finds the relocated table and preserves the existing GXT handling for stock languages. It applies to GTA's text and menus. SA-MP client chat and dialogs are outside its scope.

Set `Enabled=0` under `[General]` to disable the switcher. `EnableLogging=1` creates a fresh `LanguageHub.log` beside the ASI each session with the detected game version, resource errors, and hook addresses. The ASI leaves unsupported builds and incompatible hook sites unpatched.

## Build from source

See [BUILD.md](BUILD.md) for build instructions.

See [LICENSE](LICENSE) for the project license and [LICENSE.plugin-sdk.txt](LICENSE.plugin-sdk.txt) for the plugin-sdk notice.
