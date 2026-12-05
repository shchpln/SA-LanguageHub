#include "VoicePacks.h"

#include <Windows.h>
#include <array>
#include <cstdint>
#include <cstring>
#include <ostream>
#include <string_view>
#include <vector>

namespace {
namespace fs = std::filesystem;

struct VoiceFile {
    std::wstring original;
    std::wstring replacement;
};

std::vector<VoiceFile> voiceFiles;
decltype(&CreateFileA) originalCreateA[3]{};
decltype(&CreateFileW) originalCreateW[3]{};
decltype(&CreateFileW) systemCreateW = nullptr;
decltype(&CreateFileA) systemCreateA = nullptr;

const wchar_t* FindVoiceFile(const wchar_t* name) {
    if (!name || !*name) return nullptr;
    wchar_t path[MAX_PATH];
    const auto length = GetFullPathNameW(name, MAX_PATH, path, nullptr);
    if (!length || length >= MAX_PATH) return nullptr;
    for (auto* ch = path; *ch; ++ch)
        if (*ch == L'/') *ch = L'\\';
    for (const auto& file : voiceFiles)
        if (CompareStringOrdinal(path, -1, file.original.c_str(), -1, TRUE) == CSTR_EQUAL)
            return file.replacement.c_str();
    return nullptr;
}

bool IsReadOnlyOpen(DWORD access, DWORD disposition) {
    return disposition == OPEN_EXISTING
        && !(access & (GENERIC_WRITE | GENERIC_ALL | DELETE | FILE_WRITE_DATA
                       | FILE_APPEND_DATA | FILE_WRITE_EA | FILE_WRITE_ATTRIBUTES));
}

const wchar_t* __cdecl SelectVoiceFileW(LPCWSTR name, DWORD access, DWORD disposition) {
    const auto previousError = GetLastError();
    const auto* replacement = IsReadOnlyOpen(access, disposition) ? FindVoiceFile(name) : nullptr;
    SetLastError(previousError);
    return replacement;
}

const wchar_t* __cdecl SelectVoiceFileA(LPCSTR name, DWORD access, DWORD disposition) {
    const auto previousError = GetLastError();
    wchar_t wide[MAX_PATH];
    const wchar_t* replacement = nullptr;
    if (name && IsReadOnlyOpen(access, disposition)
        && MultiByteToWideChar(AreFileApisANSI() ? CP_ACP : CP_OEMCP, 0, name, -1, wide, MAX_PATH)) {
        replacement = FindVoiceFile(wide);
    }
    SetLastError(previousError);
    return replacement;
}

// std.asi identifies the originating module from the return address. Tail-jump
// on misses so its translator sees the original caller. A replacement is an
// absolute wide path and goes straight to the system CreateFileW export.
#define VOICE_FILE_HOOK(Name, StringType, Select, Original, Offset) \
    __declspec(naked) HANDLE WINAPI Name(StringType, DWORD, DWORD, LPSECURITY_ATTRIBUTES, DWORD, DWORD, HANDLE) { \
        __asm push dword ptr [esp+14h] \
        __asm push dword ptr [esp+0Ch] \
        __asm push dword ptr [esp+0Ch] \
        __asm call Select \
        __asm add esp, 0Ch \
        __asm test eax, eax \
        __asm jz originalPath \
        __asm mov dword ptr [esp+4], eax \
        __asm jmp dword ptr [systemCreateW] \
        __asm originalPath: \
        __asm jmp dword ptr [Original+Offset] \
    }

VOICE_FILE_HOOK(OpenGameA, LPCSTR, SelectVoiceFileA, originalCreateA, 0)
VOICE_FILE_HOOK(OpenGameW, LPCWSTR, SelectVoiceFileW, originalCreateW, 0)
VOICE_FILE_HOOK(OpenBankA, LPCSTR, SelectVoiceFileA, originalCreateA, 4)
VOICE_FILE_HOOK(OpenBankW, LPCWSTR, SelectVoiceFileW, originalCreateW, 4)
VOICE_FILE_HOOK(OpenTracksA, LPCSTR, SelectVoiceFileA, originalCreateA, 8)
VOICE_FILE_HOOK(OpenTracksW, LPCWSTR, SelectVoiceFileW, originalCreateW, 8)
#undef VOICE_FILE_HOOK

constexpr std::array createAHooks{&OpenGameA, &OpenBankA, &OpenTracksA};
constexpr std::array createWHooks{&OpenGameW, &OpenBankW, &OpenTracksW};

HANDLE WINAPI OpenStreamLookup(LPCSTR name, DWORD access, DWORD share,
                               LPSECURITY_ATTRIBUTES security, DWORD disposition,
                               DWORD flags, HANDLE templateFile) {
    if (const auto* replacement = SelectVoiceFileA(name, access, disposition))
        return systemCreateW(replacement, access, share, security, disposition, flags, templateFile);
    return systemCreateA(name, access, share, security, disposition, flags, templateFile);
}

void InstallStreamLookupHook(uintptr_t address, const fs::path& stockTable, std::ostream& log) {
    if (!FindVoiceFile(stockTable.c_str())) return;
    auto* instruction = reinterpret_cast<unsigned char*>(address);
    if (instruction[0] == 0xFF && instruction[1] == 0x15) return; // Uses the game's import.
    if (instruction[0] != 0xE8 || instruction[5] != 0x90) return;

    // std.tracks converts these two Hoodlum calls to direct Win32 calls. An
    // explicit Mod Loader table replacement installs its own target instead.
    uint32_t displacement;
    std::memcpy(&displacement, instruction + 1, sizeof displacement);
    const auto target = address + 5 + displacement;
    if (target != reinterpret_cast<uintptr_t>(systemCreateA) &&
        target != reinterpret_cast<uintptr_t>(originalCreateA[2])) {
        if (log) log << "Voice pack keeps the existing stream lookup hook for "
                     << stockTable.filename() << std::endl;
        return;
    }
    DWORD protection;
    if (!VirtualProtect(instruction, 5, PAGE_EXECUTE_READWRITE, &protection)) return;
    displacement = reinterpret_cast<uintptr_t>(&OpenStreamLookup) - address - 5;
    std::memcpy(instruction + 1, &displacement, sizeof displacement);
    FlushInstructionCache(GetCurrentProcess(), instruction, 5);
    DWORD ignored;
    VirtualProtect(instruction, 5, protection, &ignored);
    if (log) log << "Voice pack stream lookup hook installed for "
                 << stockTable.filename() << std::endl;
}

template<class Function>
bool ReplaceImport(IMAGE_THUNK_DATA& slot, Function replacement, Function& original) {
    DWORD protection;
    if (!VirtualProtect(&slot, sizeof slot, PAGE_READWRITE, &protection)) return false;
    original = reinterpret_cast<Function>(slot.u1.Function);
    InterlockedExchange(reinterpret_cast<volatile LONG*>(&slot.u1.Function),
                        reinterpret_cast<LONG>(replacement));
    DWORD ignored;
    VirtualProtect(&slot, sizeof slot, protection, &ignored);
    return true;
}

template<size_t Module>
size_t InstallFileHooks(HMODULE module) {
    if (!module) return 0;
    auto* base = reinterpret_cast<unsigned char*>(module);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE) return 0;
    const auto* pe = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    if (pe->Signature != IMAGE_NT_SIGNATURE) return 0;
    const auto& imports = pe->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!imports.VirtualAddress) return 0;
    auto* descriptor = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(base + imports.VirtualAddress);
    size_t installed = 0;
    for (; descriptor->Name; ++descriptor) {
        if (!descriptor->OriginalFirstThunk || !descriptor->FirstThunk) continue;
        const auto* names = reinterpret_cast<const IMAGE_THUNK_DATA*>(base + descriptor->OriginalFirstThunk);
        auto* slots = reinterpret_cast<IMAGE_THUNK_DATA*>(base + descriptor->FirstThunk);
        for (; names->u1.AddressOfData; ++names, ++slots) {
            if (IMAGE_SNAP_BY_ORDINAL(names->u1.Ordinal)) continue;
            const auto* entry = reinterpret_cast<const IMAGE_IMPORT_BY_NAME*>(base + names->u1.AddressOfData);
            const auto* name = reinterpret_cast<const char*>(entry->Name);
            if (!originalCreateA[Module] && std::strcmp(name, "CreateFileA") == 0)
                installed += ReplaceImport(*slots, createAHooks[Module], originalCreateA[Module]);
            if (!originalCreateW[Module] && std::strcmp(name, "CreateFileW") == 0)
                installed += ReplaceImport(*slots, createWHooks[Module], originalCreateW[Module]);
        }
    }
    return installed;
}
} // namespace

void InstallVoicePack(const fs::path& gameRoot, const fs::path& packageAudio, std::ostream& log) {
    // Redirect only replacements for existing stock audio files, never paths owned by other mods.
    for (const auto* subdir : {L"SFX", L"streams", L"CONFIG"}) {
        const auto directory = packageAudio / subdir;
        std::error_code error;
        if (!fs::is_directory(directory, error)) continue;
        for (auto it = fs::directory_iterator(directory, error); !error && it != fs::directory_iterator{};
             it.increment(error)) {
            const auto& entry = *it;
            if (!entry.is_regular_file(error)) continue;
            const auto original = gameRoot / L"audio" / subdir / entry.path().filename();
            if (!fs::is_regular_file(original, error)) continue;
            if (subdir == std::wstring_view(L"CONFIG") && original.extension() != L".dat"
                && original.extension() != L".DAT") continue;
            auto replacement = entry.path().wstring();
            if (replacement.size() >= MAX_PATH) replacement.insert(0, L"\\\\?\\");
            voiceFiles.push_back({original.wstring(), std::move(replacement)});
        }
    }
    if (voiceFiles.empty()) {
        if (log) log << "Voice pack has no matching audio files: " << packageAudio << std::endl;
        return;
    }

    const auto kernel = GetModuleHandleW(L"kernel32.dll");
    systemCreateW = reinterpret_cast<decltype(systemCreateW)>(GetProcAddress(kernel, "CreateFileW"));
    systemCreateA = reinterpret_cast<decltype(systemCreateA)>(GetProcAddress(kernel, "CreateFileA"));
    if (!systemCreateW) {
        if (log) log << "Voice pack could not resolve the system file opener." << std::endl;
        return;
    }
    const auto gameHooks = InstallFileHooks<0>(GetModuleHandleW(nullptr));
    const auto bankHooks = InstallFileHooks<1>(GetModuleHandleW(L"std.bank.dll"));
    const auto tracks = GetModuleHandleW(L"std.tracks.dll");
    const auto trackHooks = InstallFileHooks<2>(tracks);
    if (tracks && systemCreateA) {
        InstallStreamLookupHook(0x4E0989, gameRoot / L"audio/CONFIG/StrmPaks.dat", log);
        InstallStreamLookupHook(0x4E0A09, gameRoot / L"audio/CONFIG/TrakLkup.dat", log);
    }
    if (log) log << "Voice pack " << packageAudio << ": " << voiceFiles.size()
                 << " replacements, file hooks " << gameHooks << '/' << bankHooks << '/' << trackHooks
                 << " (game/SFX/streams)" << std::endl;
}
