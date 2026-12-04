# Changelog

## 2026-12-04

- Restore the saved language before processing gameplay when `0fastload` skips the frontend.
- Add `UnlockStockLanguages=1` to show French, German, and Italian in the native language menu.
- Use the same short codes in translated FXT filenames and `GetCurrentLanguageName()`, with distinct codes for Portuguese and Chinese variants.
- Apply language-specific FXT strings to the frontend, including Mod Loader menu labels and help text. Missing keys use the existing text lookup.
- Keep Mod Loader setting values visible when a custom language is active.
- Apply localized FXT keys to SCM help text and standard script menus, including CLEO scripts that use those game commands.

## 1.0.1 — 2026-11-29

- Keep the selected translation in `LanguageSwitcher.ini`. GTA now writes the last stock language code (0–4) to `gta_sa.set` while a custom language is active.
- Keep the active language code and name available through the ASI API. The stock SCM opcode continues to receive a stock code for compatibility with shop menus.
- Remove the temporary migration for custom codes written to `gta_sa.set` by 1.0. If an old settings file still contains a custom code, see the recovery instructions in the README.
