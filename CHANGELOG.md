# Changelog

## 2026-12-04

- Restore the saved language before processing gameplay when `0fastload` skips the frontend.

## 1.0.1 — 2026-11-29

- Keep the selected translation in `LanguageSwitcher.ini`. GTA now writes the last stock language code (0–4) to `gta_sa.set` while a custom language is active.
- Keep the active language code and name available through the ASI API. The stock SCM opcode continues to receive a stock code for compatibility with shop menus.
- Remove the temporary migration for custom codes written to `gta_sa.set` by 1.0. If an old settings file still contains a custom code, see the recovery instructions in the README.
