#include <Windows.h>
#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <span>
#include <sstream>
#include <string>
#include <string_view>
#include <vector>
#include "CFont.h"
#include "CMenuManager.h"
#include "CText.h"
#include "CTxdStore.h"
#include "GameVersion.h"
#include "GxtValidation.h"
#include "VoicePacks.h"
#include "../LanguageIdentity.h"
#include "../translations/LanguageFiles.h"

namespace {
namespace fs = std::filesystem;
using FontPair = std::array<tFontData, 2>;
using Textures = std::array<RwTexture*, 2>;

struct Language {
    std::string id, label, nativeLabel, gxt, key, txd;
    char languageCode = 0;
    FontPair metrics{};
    Textures textures{};
};

fs::path directory, gameRoot, ini;
std::ofstream logFile;
std::vector<Language> languages;
Language* active = nullptr;
char stockLanguage = 0;
uintptr_t mainGxtOpen = 0;
uintptr_t missionGxtOpen = 0;
uintptr_t gameProcess = 0;
uintptr_t menuStateText = 0;
FontPair originalMetrics{};
Textures originalTextures{};
int firstCustom = 0;
bool initialized = false;
bool publishLanguageCodes = false;
bool supportedGame = false;
bool unlockStockLanguages = false;
bool enableVoicePacks = false;
bool enableFxtTranslations = false;
constexpr auto languagePage = MENUPAGE_LANGUAGE_SETTINGS;

std::wstring Read(const wchar_t* section, const wchar_t* key, const wchar_t* fallback) {
    wchar_t value[1024]{};
    GetPrivateProfileStringW(section, key, fallback, value, 1024, ini.c_str());
    return value;
}

void ConfigureVoicePack() {
    const auto saved = Read(L"Selection", L"Language", L"");
    std::wstring code;
    if (saved.empty()) {
        code = Read(L"Selection", L"StockVoiceLanguage", L"en");
        if (!std::any_of(languageIdentities, languageIdentities + 5, [&](const auto& identity) {
            return code == fs::path(identity.shortCode).wstring();
        })) code = L"en";
    } else {
        const auto pack = std::ranges::find_if(languages, [&](const auto& language) {
            return fs::path(language.id).wstring() == saved;
        });
        if (pack == languages.end() || pack->languageCode <= 0 ||
            static_cast<size_t>(pack->languageCode) >= std::size(languageIdentities)) return;
        code = fs::path(languageIdentities[pack->languageCode].shortCode).wstring();
    }

    const auto pack = Read(L"VoicePacks", code.c_str(), L"");
    if (pack.empty()) return;
    if (pack == L"." || pack == L".." || pack.find_first_of(L"\\/:") != std::wstring::npos ||
        pack.back() == L'.' || pack.back() == L' ') {
        if (logFile) logFile << "Invalid folder name for voice pack " << fs::path(pack) << std::endl;
        return;
    }
    InstallVoicePack(gameRoot, gameRoot / L"voicepacks" / code / pack / L"audio", logFile);
}

void RememberStockVoiceLanguage() {
    if (!enableVoicePacks || active) return;
    const auto code = static_cast<unsigned char>(FrontEndMenuManager.m_nPrefsLanguage);
    if (code >= 5) return;
    const auto name = fs::path(languageIdentities[code].shortCode).wstring();
    if (Read(L"Selection", L"StockVoiceLanguage", L"en") != name)
        WritePrivateProfileStringW(L"Selection", L"StockVoiceLanguage", name.c_str(), ini.c_str());
}

char RegisteredLanguageCode(std::wstring_view packageId) {
    // A suffix distinguishes translations of the same registered language.
    const auto language = packageId.substr(0, packageId.find(L'.'));
    for (size_t code = 5; code < std::size(languageIdentities); ++code) {
        const auto name = languageIdentities[code].sectionPrefix;
        if (language.size() == name.size() && _wcsnicmp(language.data(), name.data(), name.size()) == 0)
            return static_cast<char>(code);
    }
    return 0;
}

fs::path ResolveResource(const fs::path& configuredPath) {
    if (configuredPath.empty() || configuredPath.is_absolute()) return configuredPath;
    const auto local = (directory / configuredPath).lexically_normal();
    std::error_code error;
    if (fs::is_regular_file(local, error)) return local;
    return (gameRoot / configuredPath).lexically_normal();
}

std::string EncodeMenuLabel(std::wstring_view label, bool russianAtlas) {
    // Russian Localization Support uses Latin lookalikes and custom GXT bytes.
    // The contiguous Cyrillic glyphs are documented in the package's fonts.dat.
    constexpr std::wstring_view cyrillic = L"БФГДЖИЙЛЗЦЩВПЧШТЪЫЬЭЮЯМбфгджийлзцщвпчштъыьэюяНнм";
    constexpr std::wstring_view lookalikes = L"АЕКОРСУХаеокрсух";
    constexpr std::string_view latin = "AEKOPCYXaeokpcyx";
    std::string result;
    for (const auto character : label) {
        if (character >= 32 && character < 127) {
            result.push_back(static_cast<char>(character));
            continue;
        }
        if (!russianAtlas) return {};
        const auto latinIndex = lookalikes.find(character);
        if (latinIndex != std::wstring_view::npos) {
            result.push_back(latin[latinIndex]);
            continue;
        }
        const auto glyph = cyrillic.find(character);
        // The first atlas leaves these three uppercase glyphs empty.
        if (glyph == std::wstring_view::npos || (glyph >= 16 && glyph <= 18)) return {};
        result.push_back(static_cast<char>(0x80 + glyph));
    }
    return result;
}

bool ReadMetrics(const fs::path& path, int id, tFontData& result) {
    // Read this language's table without changing the file used by the stock loader.
    std::ifstream file(path);
    std::string line, tokens;
    while (std::getline(file, line)) {
        const auto comment = line.find('#');
        tokens += line.substr(0, comment) + ' ';
    }
    std::istringstream input(tokens);
    std::string token;
    while (input >> token) {
        if (token != "[FONT_ID]") continue;
        int sectionId = -1;
        if (!(input >> sectionId) || sectionId != id) continue;
        const auto readByte = [&](char& byte) {
            int number = -1;
            if (!(input >> number) || number < 0 || number > 255) return false;
            byte = static_cast<char>(number);
            return true;
        };
        if (!(input >> token) || token != "[PROP]") return false;
        for (auto& width : result.m_propValues)
            if (!readByte(width)) return false;
        return (input >> token) && token == "[UNPROP]" && readByte(result.m_unpropValue)
            && (input >> token) && token == "[REPLACEMENT_SPACE_CHAR]" && readByte(result.m_spaceValue);
    }
    return false;
}

void ReadLanguages() {
    // The ASI loader can call DllMain on a thread with a small stack.
    std::vector<wchar_t> sections(32768);
    GetPrivateProfileSectionNamesW(sections.data(), static_cast<DWORD>(sections.size()), ini.c_str());
    std::vector<std::wstring> names;
    for (const auto* ptr = sections.data(); *ptr; ptr += wcslen(ptr) + 1) {
        if (std::wstring_view(ptr).starts_with(L"Language.") && wcslen(ptr) > 9)
            names.emplace_back(ptr);
    }
    if (names.empty()) names.emplace_back(L"Language.Russian");
    for (const auto& section : names) {
        const bool russian = section == L"Language.Russian";
        Language lang;
        lang.id = fs::path(section.substr(9)).string();
        const auto menuLabel = Read(section.c_str(), L"MenuLabel", section.c_str() + 9);
        lang.label = EncodeMenuLabel(menuLabel, false);
        if (lang.label.empty()) lang.label = lang.id;
        lang.nativeLabel = EncodeMenuLabel(
            Read(section.c_str(), L"NativeMenuLabel", russian ? L"Русский" : L""), russian);
        const auto registered = RegisteredLanguageCode(std::wstring_view(section).substr(9));
        const auto code = Read(section.c_str(), L"LanguageId", L"");
        lang.languageCode = registered;
        if (!code.empty()) {
            wchar_t* end = nullptr;
            const auto number = wcstol(code.c_str(), &end, 10);
            const bool privateCode = number >= 64 && number <= 127
                && std::ranges::none_of(languages, [number](const Language& other) {
                    return other.languageCode == number;
                });
            if (*end == L'\0' && (registered ? number == registered : privateCode)) {
                lang.languageCode = static_cast<char>(number);
            } else if (logFile) {
                logFile << "LanguageId does not match the registry or available private codes for "
                        << lang.id << ": "
                        << fs::path(code) << std::endl;
            }
        }

        const auto metricsPath = ResolveResource(
            Read(section.c_str(), L"FontMetricsFile", russian ? L"data\\fonts_ru.dat" : L""));
        const auto txdPath = ResolveResource(
            Read(section.c_str(), L"FontTextureFile", russian ? L"models\\fonts_ru.txd" : L""));
        std::error_code fileError;
        if (!fs::is_regular_file(txdPath, fileError)) {
            if (logFile) logFile << "Missing TXD for " << lang.id << ": " << txdPath << std::endl;
            continue;
        }
        lang.txd = txdPath.string();
        const auto path = Read(section.c_str(), L"TextFile", russian ? L"text\\russian.gxt" : L"");
        const auto gxtPath = ResolveResource(path);
        if (!gxt::IsValidPcFile(gxtPath)
            || !ReadMetrics(metricsPath, 0, lang.metrics[0]) || !ReadMetrics(metricsPath, 1, lang.metrics[1])) {
            if (logFile) logFile << "Invalid GXT or font metrics for " << lang.id
                                 << ": " << gxtPath << ", " << metricsPath << std::endl;
            continue;
        }
        lang.gxt = gxtPath.string();
        languages.push_back(std::move(lang));
    }
}

void SwitchTo(Language* language) {
    if (active == language) return;
    // On first activation save the live atlas and metrics, including Mod Loader overrides.
    if (!active) {
        const auto preference = static_cast<unsigned char>(FrontEndMenuManager.m_nPrefsLanguage);
        stockLanguage = preference <= 4 ? static_cast<char>(preference) : 0;
        for (size_t i = 0; i < 2; ++i) {
            originalMetrics[i] = gFontData[i];
            originalTextures[i] = CFont::Sprite[i].m_pTexture;
        }
    }
    CFont::DrawFonts();
    const auto* previous = active;
    active = language;
    if (logFile) logFile << '[' << GetTickCount64() << " ms] Applying "
                         << (language ? language->id : "stock language") << std::endl;
    if (publishLanguageCodes)
        FrontEndMenuManager.m_nPrefsLanguage = language && language->languageCode
            ? language->languageCode : stockLanguage;
    for (size_t i = 0; i < 2; ++i) {
        // Each live sprite owns one reference, independently of the retained TXD.
        if (language) (void)RwTextureAddRef(language->textures[i]);
        gFontData[i] = language ? language->metrics[i] : originalMetrics[i];
        CFont::Sprite[i].m_pTexture = language ? language->textures[i] : originalTextures[i];
        if (previous) RwTextureDestroy(previous->textures[i]);
    }
    // The stock loader continues to use the native preferences and mission-table machinery.
    auto load = reinterpret_cast<void(__thiscall*)(CText*, bool)>(0x6A01A0);
    char missionName[16]{};
    TheText.getMissionTableName(missionName);
    load(&TheText, false);
    if (missionName[0]) TheText.LoadMissionTable(missionName);
    if (logFile) logFile << '[' << GetTickCount64() << " ms] Language text reload finished" << std::endl;
    const auto selection = language ? fs::path(language->id).wstring() : std::wstring{};
    WritePrivateProfileStringW(L"Selection", L"Language", selection.c_str(), ini.c_str());
}

// At Hoodlum 0x57C7E7 SaveSettings writes only the preference byte through
// CFileMgr::Write. Substitute the stock byte without changing live memory.
int __cdecl WriteStockLanguage(void* file, char* value, int size) {
    auto write = reinterpret_cast<int(__cdecl*)(void*, char*, int)>(0x538970);
    return write(file, active && size == 1 ? &stockLanguage : value, size);
}

// These Hoodlum readers originally load m_nPrefsLanguage into EAX. GTA's
// GXT name tables and font scaling retain the stock language while a pack
// exposes its custom code through the public preference byte.
__declspec(naked) void ReadStockLanguage() {
    __asm {
        cmp dword ptr [active], 0
        je readPreference
        movsx eax, byte ptr [stockLanguage]
        ret
    readPreference:
        movsx eax, byte ptr ds:[0BA67CCh]
        ret
    }
}

// Hoodlum's state column rejects codes above four immediately after this read
// at 0x579DEE. Mod Loader routes custom settings through the same branch.
__declspec(naked) void ReadMenuStateLanguage() {
    __asm {
        pushfd
        cmp dword ptr [active], 0
        je readPreference
        movsx eax, byte ptr [stockLanguage]
        popfd
        ret
    readPreference:
        movsx eax, byte ptr [ebp+84h]
        popfd
        ret
    }
}

// Hoodlum's SCM opcode 09FB loads the preference into ECX at 0x47B4EC.
// Stock shop scripts branch on codes 0–4 before creating their menu panels.
// Give them the stock code while keeping the extended code visible to mods.
__declspec(naked) void ReadScriptStockLanguage() {
    __asm {
        pushfd
        cmp dword ptr [active], 0
        je readPreference
        movsx ecx, byte ptr [stockLanguage]
        popfd
        ret
    readPreference:
        movsx ecx, byte ptr ds:[0BA67CCh]
        popfd
        ret
    }
}

// Both main and mission GXT opens call CFileMgr::OpenFile in the verified Hoodlum executable.
void* __cdecl OpenGxt(const char* path, const char* mode) {
    auto open = reinterpret_cast<void*(__cdecl*)(const char*, const char*)>(0x538900);
    if (active) {
        if (auto* file = open(active->gxt.c_str(), mode)) {
            if (logFile) logFile << "GXT " << path << " -> " << active->gxt << std::endl;
            return file;
        }
        if (logFile) logFile << "GXT fallback to " << path
                             << " after failure opening " << active->gxt << std::endl;
    }
    return open(path, mode);
}

// Preserve the game return address when forwarding stock opens. Mod Loader
// can use that return address to identify the resource being opened.
__declspec(naked) void* __cdecl OpenMainGxt(const char*, const char*) {
    __asm {
        cmp dword ptr [active], 0
        jne useCustom
        jmp dword ptr [mainGxtOpen]
    useCustom:
        jmp OpenGxt
    }
}

__declspec(naked) void* __cdecl OpenMissionGxt(const char*, const char*) {
    __asm {
        cmp dword ptr [active], 0
        jne useCustom
        jmp dword ptr [missionGxtOpen]
    useCustom:
        jmp OpenGxt
    }
}

struct MenuTranslationFile {
    std::string path;
    uint32_t priority;
};

struct MenuTranslationScan {
    std::string_view language;
    std::vector<MenuTranslationFile> files;
};

void __cdecl CollectMenuTranslation(void* context, const char* language,
                                    const char* path, uint64_t, uint32_t priority) {
    auto& scan = *static_cast<MenuTranslationScan*>(context);
    if (scan.language == language) scan.files.push_back({path, priority});
}

std::string UppercaseFxtKey(std::string_view key) {
    std::string result(key);
    for (auto& ch : result)
        if (ch >= 'a' && ch <= 'z') ch = static_cast<char>(ch - 'a' + 'A');
    return result;
}

std::string EncodeFxtValue(std::string_view value, bool russianAtlas) {
    const int length = static_cast<int>(value.size());
    const int count = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), length, nullptr, 0);
    if (count <= 0) return {};
    std::wstring text(count, L'\0');
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, value.data(), length, text.data(), count))
        return {};
    if (russianAtlas) {
        // These letters have no dedicated glyph in one of the Russian menu fonts.
        for (auto& ch : text) {
            switch (ch) {
                case L'Ё': ch = L'Е'; break;
                case L'ё': ch = L'е'; break;
                case L'Ъ': ch = L'ъ'; break;
                case L'Ы': ch = L'ы'; break;
                case L'Ь': ch = L'ь'; break;
            }
        }
    }
    return EncodeMenuLabel(text, russianAtlas);
}

const char* FindMenuTranslation(const char* key) {
    const int code = active ? (active->languageCode ? active->languageCode : -1)
                            : static_cast<unsigned char>(FrontEndMenuManager.m_nPrefsLanguage);
    if (!key || code < 0 || code >= static_cast<int>(std::size(languageIdentities))) return nullptr;

    const auto module = GetModuleHandleW(L"translations.dll");
    if (!module) return nullptr;
    const auto visit = reinterpret_cast<VisitLanguageFilesV1Fn>(GetProcAddress(module, "VisitLanguageFilesV1"));
    if (!visit) return nullptr;

    static HMODULE lastModule = nullptr;
    static int lastCode = -1;
    static uint64_t lastRevision = 0;
    // GTA can retain a returned pointer across reloads. Intern text for the ASI's lifetime.
    static std::set<std::string, std::less<>> textStorage;
    static std::map<std::string, const char*, std::less<>> current;
    const auto revision = visit(nullptr, nullptr);
    if (module != lastModule || code != lastCode || revision != lastRevision) {
        MenuTranslationScan scan{languageIdentities[code].filenameName};
        visit(CollectMenuTranslation, &scan);
        // The first valid value wins. Resolve equal priorities by file path.
        std::ranges::sort(scan.files, [](const auto& a, const auto& b) {
            return a.priority != b.priority ? a.priority > b.priority : a.path < b.path;
        });
        decltype(current) next;
        for (const auto& file : scan.files) {
            std::ifstream stream(file.path, std::ios::binary);
            if (!stream) {
                if (logFile) logFile << "Could not open menu FXT: " << file.path << std::endl;
                continue;
            }
            std::string line;
            bool first = true;
            while (std::getline(stream, line)) {
                std::string_view entry(line);
                if (first && entry.starts_with("\xEF\xBB\xBF")) entry.remove_prefix(3);
                first = false;
                entry = entry.substr(0, entry.find('#'));
                const auto start = entry.find_first_not_of(" \t\r");
                if (start == std::string_view::npos) continue;
                entry.remove_prefix(start);
                const auto separator = entry.find_first_of(" \t");
                if (separator == std::string_view::npos) continue;
                auto label = UppercaseFxtKey(entry.substr(0, separator));
                const auto valueStart = entry.find_first_not_of(" \t", separator);
                if (valueStart == std::string_view::npos || next.contains(label)) continue;
                const auto end = entry.find_last_not_of(" \t\r");
                if (end < valueStart) continue;
                const auto value = entry.substr(valueStart, end - valueStart + 1);
                if (value == "DYNAMIC") continue;
                auto encoded = EncodeFxtValue(value, active && code == 5);
                if (!encoded.empty())
                    next.emplace(std::move(label), textStorage.emplace(std::move(encoded)).first->c_str());
            }
        }
        current.swap(next);
        lastModule = module;
        lastCode = code;
        lastRevision = revision;
        if (logFile) logFile << "Menu FXT " << languageIdentities[code].shortCode
                             << ": " << current.size() << " translated keys" << std::endl;
    }
    if (auto match = current.find(UppercaseFxtKey(key)); match != current.end()) return match->second;
    return nullptr;
}

const char* __fastcall GetTranslatedText(CText* text, void*, const char* key) {
    try {
        if (const auto* translated = FindMenuTranslation(key)) return translated;
    } catch (...) {
        if (logFile) logFile << "Menu FXT lookup failed." << std::endl;
    }
    using Getter = const char*(__thiscall*)(CText*, const char*);
    return reinterpret_cast<Getter>(0x6A0050)(text, key);
}

const char* __fastcall GetText(CText* text, void* edx, const char* key) {
    if (key && key[0] == 'L' && key[1] == 'S') {
        for (const auto& lang : languages)
            if (lang.key == key) {
                return active == &lang && !lang.nativeLabel.empty() ? lang.nativeLabel.c_str() : lang.label.c_str();
            }
    }
    if (enableFxtTranslations) return GetTranslatedText(text, edx, key);
    using Getter = const char*(__thiscall*)(CText*, const char*);
    return reinterpret_cast<Getter>(0x6A0050)(text, key);
}

const char* __fastcall GetMenuStateText(CText* text, void* edx, const char* key) {
    using Getter = const char*(__fastcall*)(CText*, void*, const char*);
    const auto* result = reinterpret_cast<Getter>(menuStateText)(text, edx, key);
    if (!result || !*result || menuStateText == 0x6A0050 || !key ||
        std::strncmp(key, "FEL_", 4) != 0) return result;

    // Mod Loader receives a placeholder here and generates the setting value.
    // Only localize values that it resolves directly from its ON/OFF FXT keys.
    try {
        const auto getText = reinterpret_cast<Getter>(0x6A0050);
        for (const auto* state : {"ML_ONN", "ML_OFF"}) {
            if (result == getText(text, edx, state)) {
                if (const auto* translated = FindMenuTranslation(state)) return translated;
                break;
            }
        }
    } catch (...) {
        if (logFile) logFile << "Menu FXT state lookup failed." << std::endl;
    }
    return result;
}

void __fastcall ProcessOptions(CMenuManager* menu, void*, char input, char* exit, char enter) {
    const bool selectingLanguage = menu->m_nCurrentMenuPage == languagePage && enter;
    if (initialized && firstCustom && menu->m_nCurrentMenuPage == languagePage && enter) {
        const auto index = menu->m_nCurrentMenuEntry;
        if (index >= firstCustom && static_cast<size_t>(index - firstCustom) < languages.size()) {
            SwitchTo(&languages[index - firstCustom]);
            return;
        }
        if (index >= 0 && index < firstCustom && active) SwitchTo(nullptr);
    }
    auto process = reinterpret_cast<void(__thiscall*)(CMenuManager*, char, char*, char)>(0x576FE0);
    process(menu, input, exit, enter);
    if (selectingLanguage) RememberStockVoiceLanguage();
}

CMenuScreen* FindLanguageScreen() {
    // Mod Loader 0.3.10 relocates the menu table. Read the live x86 operands
    // used for row text, the selected action, and the selected entry type.
    // These instruction forms were verified in GTA SA 1.0 US Hoodlum.
    constexpr uintptr_t sites[] = {0x579B88, 0x577014, 0x57B699};
    constexpr unsigned char opcodes[][3] = {
        {0x8D, 0xBC, 0x01}, {0x0F, 0xB6, 0xB9}, {0x8A, 0x8C, 0x51}
    };
    constexpr uintptr_t offsets[] = {0xB, 0xA, 0x13};
    uintptr_t table = 0;
    for (size_t i = 0; i < std::size(sites); ++i) {
        const auto* instruction = reinterpret_cast<const unsigned char*>(sites[i]);
        if (memcmp(instruction, opcodes[i], sizeof opcodes[i])) return nullptr;
        uintptr_t operand;
        memcpy(&operand, instruction + sizeof opcodes[i], sizeof operand);
        if (operand < offsets[i]) return nullptr;
        const auto candidate = operand - offsets[i];
        if (i && candidate != table) return nullptr;
        table = candidate;
    }
    const auto address = table + languagePage * sizeof(CMenuScreen);
    auto* screen = reinterpret_cast<CMenuScreen*>(address);
    MEMORY_BASIC_INFORMATION memory{};
    if (!VirtualQuery(screen, &memory, sizeof memory) || memory.State != MEM_COMMIT
        || (memory.Protect & PAGE_GUARD)
        || !(memory.Protect & (PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY))
        || address - reinterpret_cast<uintptr_t>(memory.BaseAddress) + sizeof(*screen) > memory.RegionSize)
        return nullptr;
    return screen;
}

void InitializeMenu() {
    if (initialized || !CFont::Sprite[0].m_pTexture || !CFont::Sprite[1].m_pTexture) return;
    initialized = true;
    auto* screen = FindLanguageScreen();
    if (!screen) {
        if (logFile) logFile << "Could not validate the active Language menu table." << std::endl;
        return;
    }
    auto& entries = screen->m_aEntries;
    int back = 0;
    while (back < static_cast<int>(std::size(entries)) && entries[back].m_nAction >= MENUACTION_LANG_ENG
            && entries[back].m_nAction <= MENUACTION_LANG_SPA) ++back;
    if (back == 0 || back + 2 >= static_cast<int>(std::size(entries)) || entries[back].m_nAction != 2
        || entries[back + 1].m_nAction != 0) {
        if (logFile) logFile << "Incompatible Language menu layout at "
                             << static_cast<const void*>(screen) << std::endl;
        return;
    }

    const auto backEntry = entries[back];
    const auto row = entries[0];
    if (unlockStockLanguages) {
        constexpr struct {
            unsigned char action;
            const char* key;
        } stockRows[] = {
            {MENUACTION_LANG_FRE, "FEL_FRE"},
            {MENUACTION_LANG_GER, "FEL_GER"},
            {MENUACTION_LANG_ITA, "FEL_ITA"}
        };
        for (const auto& stock : stockRows) {
            if (back + 2 >= static_cast<int>(std::size(entries))
                || std::any_of(entries, entries + back, [&](const auto& entry) {
                    return entry.m_nAction == stock.action;
                })) continue;

            auto* position = std::find_if(entries, entries + back, [&](const auto& entry) {
                return entry.m_nAction > stock.action;
            });
            std::move_backward(position, entries + back, entries + back + 1);
            *position = row;
            position->m_nAction = stock.action;
            position->m_nX = 0;
            position->m_nY = 0;
            strcpy_s(position->m_EntryName, stock.key);
            ++back;
        }
    }

    const size_t capacity = std::min<size_t>(6, std::size(entries) - back - 2);
    size_t loaded = 0;
    unsigned int packageIndex = 0;
    std::erase_if(languages, [&](Language& lang) {
        if (loaded == capacity) return true;
        const auto slotName = "langswitch_" + std::to_string(packageIndex++);
        const int txd = CTxdStore::AddTxdSlot(slotName.c_str());
        if (txd < 0) {
            if (logFile) logFile << "Could not allocate TXD slot for " << lang.id << std::endl;
            return true;
        }
        if (!CTxdStore::LoadTxd(txd, lang.txd.c_str())) {
            CTxdStore::RemoveTxdSlot(txd);
            if (logFile) logFile << "Could not load TXD for " << lang.id << ": " << lang.txd << std::endl;
            return true;
        }
        auto* dictionary = CTxdStore::ms_pTxdPool->GetAt(txd);
        if (dictionary && dictionary->m_pRwDictionary) {
            // Hoodlum CFont::Initialise assigns font2 to slot 0 and font1 to slot 1.
            lang.textures[0] = RwTexDictionaryFindNamedTexture(dictionary->m_pRwDictionary, "font2");
            lang.textures[1] = RwTexDictionaryFindNamedTexture(dictionary->m_pRwDictionary, "font1");
        }
        if (!lang.textures[0] || !lang.textures[1]) {
            CTxdStore::RemoveTxdSlot(txd);
            if (logFile) logFile << "Missing font1 or font2 for " << lang.id << std::endl;
            return true;
        }
        // Keep the dictionary alive while the language can be selected.
        CTxdStore::AddRef(txd);
        ++loaded;
        return false;
    });
    if (!languages.empty()) firstCustom = back;
    for (size_t i = 0; i < languages.size(); ++i) {
        auto& lang = languages[i];
        lang.key = "LS" + std::to_string(i);
        auto& entry = entries[back + i];
        entry = row;
        // As with the stock Spanish row, zero coordinates make Hoodlum
        // position this row using the preceding entry and the native spacing.
        entry.m_nX = 0;
        entry.m_nY = 0;
        memset(entry.m_EntryName, 0, sizeof entry.m_EntryName);
        strcpy_s(entry.m_EntryName, lang.key.c_str());
    }
    entries[back + languages.size()] = backEntry;
    entries[back + languages.size() + 1] = {};

    const auto saved = Read(L"Selection", L"Language", L"");
    for (auto& lang : languages) {
        if (fs::path(lang.id).wstring() == saved) {
            SwitchTo(&lang);
            return;
        }
    }
    RememberStockVoiceLanguage();
}

void __fastcall DrawMenu(CMenuManager* menu, void*) {
    InitializeMenu();
    auto original = reinterpret_cast<void(__thiscall*)(CMenuManager*)>(0x57C290);
    original(menu);
}

void __cdecl ProcessGame() {
    // Fast loaders can start gameplay before the frontend is drawn.
    InitializeMenu();
    reinterpret_cast<void(__cdecl*)()>(gameProcess)();
}

struct Patch {
    uintptr_t site;
    unsigned char opcode;
    uintptr_t target;
    uintptr_t replacement;
    uintptr_t* forwardedTarget = nullptr;
    unsigned char languageReadOperand = 0x05; // ModR/M byte for movsx EAX.

    size_t Length() const { return target ? 5 : 7; }
};

bool ApplyHooks(std::span<const Patch> patches, std::span<const unsigned char> expectedRead = {}) {
    for (const auto& patch : patches) {
        const auto* bytes = reinterpret_cast<const unsigned char*>(patch.site);
        if (patch.target) {
            uint32_t displacement;
            memcpy(&displacement, bytes + 1, sizeof displacement);
            const auto actualTarget = patch.site + 5 + displacement;
            if (logFile) logFile << "Hook 0x" << std::hex << patch.site << ": opcode 0x"
                                 << static_cast<unsigned int>(bytes[0]) << ", target 0x"
                                 << actualTarget << ", stock target 0x" << patch.target
                                 << std::dec << std::endl;
            if (patch.forwardedTarget && bytes[0] == patch.opcode) {
                // Mod Loader 0.3.10 redirects these same CALL instructions.
                MEMORY_BASIC_INFORMATION memory{};
                if (VirtualQuery(reinterpret_cast<const void*>(actualTarget), &memory, sizeof memory)
                    && memory.State == MEM_COMMIT && !(memory.Protect & PAGE_GUARD)
                    && (memory.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY))) {
                    *patch.forwardedTarget = actualTarget;
                    continue;
                }
            }
            if (bytes[0] != patch.opcode || actualTarget != patch.target) return false;
        } else {
            const unsigned char stockRead[] = {0x0F, 0xBE, patch.languageReadOperand, 0xCC, 0x67, 0xBA, 0x00};
            const auto expected = expectedRead.empty() ? std::span<const unsigned char>{stockRead} : expectedRead;
            if (expected.size() != patch.Length() || memcmp(bytes, expected.data(), expected.size()) != 0) {
                if (logFile) logFile << "Unexpected language read at 0x" << std::hex
                                     << patch.site << std::dec << std::endl;
                return false;
            }
        }
    }
    // Change protection on every range before writing any hook.
    std::vector<DWORD> previous(patches.size());
    size_t writable = 0;
    for (const auto& patch : patches) {
        if (!VirtualProtect(reinterpret_cast<void*>(patch.site), patch.Length(), PAGE_EXECUTE_READWRITE, &previous[writable]))
            break;
        ++writable;
    }
    if (writable == std::size(patches)) {
        for (const auto& patch : patches) {
            auto* bytes = reinterpret_cast<unsigned char*>(patch.site);
            const auto displacement = patch.replacement - patch.site - 5;
            bytes[0] = patch.opcode;
            memcpy(bytes + 1, &displacement, sizeof displacement);
            if (patch.Length() > 5) memset(bytes + 5, 0x90, patch.Length() - 5);
            FlushInstructionCache(GetCurrentProcess(), bytes, patch.Length());
        }
    }
    for (size_t i = writable; i > 0; --i) {
        DWORD ignored;
        VirtualProtect(reinterpret_cast<void*>(patches[i - 1].site), patches[i - 1].Length(), previous[i - 1], &ignored);
    }
    return writable == std::size(patches);
}

// Replay the complete instructions in the five overwritten bytes at CText::Get.
__declspec(naked) void ResumeTextLookup() {
    __asm {
        sub esp, 20h
        push esi
        push edi
        push 6A0055h
        ret
    }
}

const char* __fastcall TraceTextLookup(CText* text, void*, const char* key) {
    using Getter = const char*(__thiscall*)(CText*, const char*);
    const auto* result = reinterpret_cast<Getter>(&ResumeTextLookup)(text, key);
    if (!key || !logFile) return result;

    using Hash = uint32_t(__cdecl*)(const char*);
    const auto hash = reinterpret_cast<Hash>(0x53CF30)(key);
    if (hash == 0x0183F121 || hash == 0xD5DA725C ||
        ~hash == 0x0183F121 || ~hash == 0xD5DA725C) {
        logFile << '[' << GetTickCount64() << " ms] CText::Get " << key
                << " active=" << (active ? active->id : "stock")
                << " result=" << (result ? result : "<null>") << std::endl;
    }
    return result;
}

void InstallTextTrace() {
    constexpr uintptr_t address = 0x6A0050;
    constexpr unsigned char expected[] = {0x83, 0xEC, 0x20, 0x56, 0x57};
    auto* bytes = reinterpret_cast<unsigned char*>(address);
    DWORD protection;
    if (memcmp(bytes, expected, sizeof expected) != 0 ||
        !VirtualProtect(bytes, sizeof expected, PAGE_EXECUTE_READWRITE, &protection)) {
        logFile << "CText::Get trace unavailable" << std::endl;
        return;
    }
    const auto relative = reinterpret_cast<uintptr_t>(&TraceTextLookup) - address - 5;
    bytes[0] = 0xE9;
    memcpy(bytes + 1, &relative, sizeof relative);
    FlushInstructionCache(GetCurrentProcess(), bytes, sizeof expected);
    DWORD ignored;
    VirtualProtect(bytes, sizeof expected, protection, &ignored);
    logFile << "CText::Get trace installed" << std::endl;
}

bool InstallHooks() {
    // Addresses and call targets verified with dumpbin against the workspace Hoodlum executable.
    const Patch menuPatches[] = {
        {0x6A0228, 0xE8, 0x538900, reinterpret_cast<uintptr_t>(&OpenMainGxt), &mainGxtOpen},
        {0x69FD5A, 0xE8, 0x538900, reinterpret_cast<uintptr_t>(&OpenMissionGxt), &missionGxtOpen},
        {0x57B66F, 0xE8, 0x576FE0, reinterpret_cast<uintptr_t>(&ProcessOptions)},
        {0x57B702, 0xE8, 0x576FE0, reinterpret_cast<uintptr_t>(&ProcessOptions)},
        {0x53E82D, 0xE8, 0x57C290, reinterpret_cast<uintptr_t>(&DrawMenu)},
        {0x53EB8C, 0xE8, 0x57C290, reinterpret_cast<uintptr_t>(&DrawMenu)},
        // Only resolve custom keys at the native menu's row text call sites.
        {0x579D73, 0xE8, 0x6A0050, reinterpret_cast<uintptr_t>(&GetText)},
        {0x57FE2F, 0xE8, 0x6A0050, reinterpret_cast<uintptr_t>(&GetText)}
    };
    if (!ApplyHooks(menuPatches)) return false;
    const Patch translationPatches[] = {
        // Frontend text, state labels, and DisplayHelperText.
        {0x579688, 0xE8, 0x6A0050, reinterpret_cast<uintptr_t>(&GetText)},
        {0x579824, 0xE8, 0x6A0050, reinterpret_cast<uintptr_t>(&GetText)},
        {0x579C38, 0xE8, 0x6A0050, reinterpret_cast<uintptr_t>(&GetText)},
        {0x579C93, 0xE8, 0x6A0050, reinterpret_cast<uintptr_t>(&GetText)},
        {0x57A161, 0xE8, 0x6A0050, reinterpret_cast<uintptr_t>(&GetMenuStateText), &menuStateText},
        {0x57E2A5, 0xE8, 0x6A0050, reinterpret_cast<uintptr_t>(&GetText)},
        // SCM help text and CMenuSystem::DisplayStandardMenu. Missing keys
        // still enter the existing CText::Get chain, including CLEO's FXT lookup.
        {0x48CB85, 0xE8, 0x6A0050, reinterpret_cast<uintptr_t>(&GetTranslatedText)},
        {0x5810BD, 0xE8, 0x6A0050, reinterpret_cast<uintptr_t>(&GetTranslatedText)},
        {0x581122, 0xE8, 0x6A0050, reinterpret_cast<uintptr_t>(&GetTranslatedText)},
        {0x581191, 0xE8, 0x6A0050, reinterpret_cast<uintptr_t>(&GetTranslatedText)},
        {0x58143E, 0xE8, 0x6A0050, reinterpret_cast<uintptr_t>(&GetTranslatedText)}
    };
    if (enableFxtTranslations) {
        for (const auto& patch : translationPatches)
            if (!ApplyHooks(std::span{&patch, 1}) && logFile)
                logFile << "FXT call site unavailable: 0x" << std::hex << patch.site << std::dec << std::endl;
        if (logFile) InstallTextTrace();
    }
    const Patch processPatch[] = {
        {0x53E981, 0xE8, 0x53BEE0, reinterpret_cast<uintptr_t>(&ProcessGame), &gameProcess}
    };
    if (!ApplyHooks(processPatch) && logFile)
        logFile << "Early language restore hook unavailable" << std::endl;
    if (std::ranges::none_of(languages, [](const Language& lang) { return lang.languageCode != 0; }))
        return true;
    constexpr uintptr_t stateRead = 0x579DEE;
    constexpr unsigned char stockStateRead[] = {0x0F, 0xBE, 0x85, 0x84, 0x00, 0x00, 0x00};
    const Patch stateReadPatch[] = {
        {stateRead, 0xE8, 0, reinterpret_cast<uintptr_t>(&ReadMenuStateLanguage)}
    };
    // ApplyHooks validates absolute preference reads by default. This site uses EBP.
    if (!ApplyHooks(stateReadPatch, stockStateRead) && logFile)
        logFile << "Stock language read for the menu state column unavailable." << std::endl;
    const Patch languagePatches[] = {
        {0x57C7E7, 0xE8, 0x538970, reinterpret_cast<uintptr_t>(&WriteStockLanguage)},
        {0x6A01C8, 0xE8, 0, reinterpret_cast<uintptr_t>(&ReadStockLanguage)},
        {0x69FCEB, 0xE8, 0, reinterpret_cast<uintptr_t>(&ReadStockLanguage)},
        {0x7193A0, 0xE8, 0, reinterpret_cast<uintptr_t>(&ReadStockLanguage)},
        {0x47B4EC, 0xE8, 0, reinterpret_cast<uintptr_t>(&ReadScriptStockLanguage), nullptr, 0x0D}
    };
    // Retain menu support when a third-party patch owns one of these sites.
    publishLanguageCodes = ApplyHooks(languagePatches);
    if (!publishLanguageCodes && logFile)
        logFile << "Language codes remain at their stock values." << std::endl;
    return true;
}
}

// Exported names and x86 calling conventions are declared in LanguageSwitcher.def.
// Callers use these from the game thread, where the active pack is changed.
extern "C" int __cdecl GetCurrentLanguageId() {
    if (!supportedGame) return -1;
    if (active) return active->languageCode ? active->languageCode : -1;
    const int code = static_cast<unsigned char>(FrontEndMenuManager.m_nPrefsLanguage);
    return code <= 127 ? code : -1;
}

extern "C" const char* __cdecl GetCurrentLanguageName() {
    const auto code = GetCurrentLanguageId();
    if (code >= 0 && static_cast<size_t>(code) < std::size(languageIdentities))
        return languageIdentities[code].shortCode;
    return nullptr;
}

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID) {
    if (reason != DLL_PROCESS_ATTACH) return TRUE;
    try {
        std::vector<wchar_t> path(32768);
        const auto capacity = static_cast<DWORD>(path.size());
        const auto pluginPathLength = GetModuleFileNameW(self, path.data(), capacity);
        if (!pluginPathLength || pluginPathLength == capacity) return TRUE;
        directory = fs::path(path.data()).parent_path();
        const auto executablePathLength = GetModuleFileNameW(nullptr, path.data(), capacity);
        if (!executablePathLength || executablePathLength == capacity) return TRUE;
        gameRoot = fs::path(path.data()).parent_path();
        ini = directory / L"LanguageSwitcher.ini";
        if (Read(L"General", L"EnableLogging", L"1") != L"0")
            logFile.open(directory / L"LanguageSwitcher.log", std::ios::trunc);
        const auto version = plugin::GetGameVersion();
        if (logFile) logFile << "Game: " << fs::path(path.data())
                             << ", plugin-sdk version ID: " << version << std::endl;
        if (version != GAME_10US_HOODLUM) {
            if (logFile) logFile << "Unsupported game build. No hooks installed." << std::endl;
            return TRUE;
        }
        supportedGame = true;
        if (Read(L"General", L"Enabled", L"1") == L"0") return TRUE;
        unlockStockLanguages = Read(L"General", L"UnlockStockLanguages", L"1") == L"1";
        enableVoicePacks = Read(L"General", L"EnableVoicePacks", L"0") == L"1";
        enableFxtTranslations = Read(L"General", L"EnableFxtTranslations", L"0") == L"1";
        ReadLanguages();
        if ((!languages.empty() || unlockStockLanguages || enableVoicePacks || enableFxtTranslations)
            && !InstallHooks() && logFile)
            logFile << "Menu hook installation failed." << std::endl;
        if (enableVoicePacks) ConfigureVoicePack();
    } catch (...) {
        if (logFile) logFile << "Initialization failed." << std::endl;
    }
    return TRUE;
}
