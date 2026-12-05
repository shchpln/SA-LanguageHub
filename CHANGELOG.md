# Changelog

## 2026-12-05

- **FXT translations (experimental).** Apply language-specific translations to frontend text, including Mod Loader menu labels, setting values, and help text, as well as SCM help and standard script menus used by CLEO mods. Missing keys use the existing text lookup. Set `EnableFxtTranslations=1` and restart GTA to enable substitution and its hooks.
- **Voice packs (experimental).** Set `EnableVoicePacks=1` to load matching SFX archives, streams, and audio lookup files from the configured pack for the saved language. Files absent from the pack use the existing audio path. Restart GTA to apply a different pack.
- Restore the saved language before processing gameplay when `0fastload` skips the frontend.
- Add `UnlockStockLanguages=1` to show French, German, and Italian in the native language menu.
- Use the same short codes in translated FXT filenames and `GetCurrentLanguageName()`, with distinct codes for Portuguese and Chinese variants.

## 1.0.1 — 2026-11-29

- Keep the selected translation in `LanguageSwitcher.ini`. GTA now writes the last stock language code (0–4) to `gta_sa.set` while a custom language is active.
- Keep the active language code and name available through the ASI API. The stock SCM opcode continues to receive a stock code for compatibility with shop menus.
- Remove the temporary migration for custom codes written to `gta_sa.set` by 1.0. If an old settings file still contains a custom code, see the recovery instructions in the README.
