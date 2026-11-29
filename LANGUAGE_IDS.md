# Language ID contract

On GTA San Andreas 1.0 US Hoodlum (x86), integrations can read one byte from
`CMenuManager::m_nPrefsLanguage` at `0xBA67CC` while the game is running.
Codes describe the active language. The INI section ID identifies the
specific translation pack. LanguageSwitcher saves the pack ID in its INI. GTA saves the last stock code in `gta_sa.set`.

| Code | Language | Locale | INI name prefix |
| ---: | --- | --- | --- |
| 0 | English (US) | `en-US` | Stock |
| 1 | French | `fr` | Stock |
| 2 | German | `de` | Stock |
| 3 | Italian | `it` | Stock |
| 4 | Spanish | `es` | Stock |
| 5 | Russian | `ru` | `Russian` |
| 6 | Japanese | `ja` | `Japanese` |
| 7 | Polish | `pl` | `Polish` |
| 8 | Brazilian Portuguese | `pt-BR` | `BrazilianPortuguese` |
| 9 | Portuguese | `pt-PT` | `Portuguese` |
| 10 | Simplified Chinese | `zh-Hans` | `ChineseSimplified` |
| 11 | Traditional Chinese | `zh-Hant` | `ChineseTraditional` |
| 12 | Korean | `ko` | `Korean` |
| 13 | Turkish | `tr` | `Turkish` |
| 14 | Ukrainian | `uk` | `Ukrainian` |
| 15–63 | Reserved for future public assignments | | |
| 64–127 | Private assignments | | |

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
