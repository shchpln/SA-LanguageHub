# Language ID contract

On GTA San Andreas 1.0 US Hoodlum (x86), integrations can read one byte from
`CMenuManager::m_nPrefsLanguage` at `0xBA67CC` while the game is running.
Codes describe the active language. The INI section ID identifies the
specific translation pack. LanguageSwitcher saves the pack ID in its INI. GTA saves the last stock code in `gta_sa.set`.

| Code | Language | Locale | Short code | INI name prefix |
| ---: | --- | --- | --- | --- |
| 0 | English (US) | `en-US` | `en` | Stock |
| 1 | French | `fr` | `fr` | Stock |
| 2 | German | `de` | `de` | Stock |
| 3 | Italian | `it` | `it` | Stock |
| 4 | Spanish | `es` | `es` | Stock |
| 5 | Russian | `ru` | `ru` | `Russian` |
| 6 | Japanese | `ja` | `ja` | `Japanese` |
| 7 | Polish | `pl` | `pl` | `Polish` |
| 8 | Brazilian Portuguese | `pt-BR` | `ptb` | `BrazilianPortuguese` |
| 9 | Portuguese | `pt-PT` | `pt` | `Portuguese` |
| 10 | Simplified Chinese | `zh-Hans` | `zhs` | `ChineseSimplified` |
| 11 | Traditional Chinese | `zh-Hant` | `zht` | `ChineseTraditional` |
| 12 | Korean | `ko` | `ko` | `Korean` |
| 13 | Turkish | `tr` | `tr` | `Turkish` |
| 14 | Ukrainian | `uk` | `uk` | `Ukrainian` |
| 15–63 | Reserved for future public assignments | | | |
| 64–127 | Private assignments | | | |

FXT filenames accept a short code from the table or a language name.
For example, use `menu.ru.fxt` or `menu.russian.fxt`. Brazilian Portuguese,
Simplified Chinese, and Traditional Chinese also accept `menu.brazilian.fxt`,
`menu.schinese.fxt`, and `menu.tchinese.fxt`, respectively.
Suffixes are case-insensitive.
Short codes follow ISO 639-1, with `ptb`, `zhs`, and `zht` assigned by
LanguageSwitcher to distinguish Brazilian Portuguese and the two Chinese scripts.
`pt` selects Portuguese (Portugal).
The same short codes are returned by `GetCurrentLanguageName()`.

With `translations.dll` installed, LanguageSwitcher reads UTF-8 FXT files
from active Mod Loader packages for frontend text, SCM help, and standard
script menus. The highest mod priority
wins for each key. Missing keys use the existing game and Mod Loader text.
Russian text uses the Russian Localization Support font encoding.

Public assignments are stable. An integration should handle unknown codes and
should avoid treating private codes as universal language identifiers.
Values 128–255 are outside this contract because the original executable
reads the field as a signed byte in some places.

The INI name prefix is case-insensitive. A registered pack gets the matching
code automatically. It can use an optional suffix to distinguish variants,
for example `[Language.Russian.SanLTD]` and `[Language.Russian.MSLK]` both
publish 5. An explicit `LanguageId` for a registered pack must match the table.
Unregistered packs can set an unused private code. A malformed, reserved, or
duplicate private value leaves that pack on the stock code. An invalid
override of a registered code keeps its registered value.

On startup, the ASI restores the selected pack from the INI after the menu is ready.

If a compatibility hook cannot be installed, the menu can still switch packs while retaining the stock code in memory and in the settings file.

Registered codes identify languages independently of the glyph encodings
supported by their individual GXT and font files.

The stock SCM opcode `09FB` (`GET_CURRENT_LANGUAGE`) returns the last stock
code while a language pack is active. Stock scripts use that value to select
shop menu layouts. Use the [ASI API](API.md) to read the active pack's code.
