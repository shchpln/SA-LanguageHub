#include "LanguageFiles.h"
#pragma warning(push)
#pragma warning(disable: 4201) // Anonymous structs are part of the Mod Loader ABI.
#include "modloader-sdk/modloader.h"
#pragma warning(pop)

#include <algorithm>
#include <map>
#include <string>
#include <string_view>

namespace {
struct LanguageFile {
    std::string language;
    std::string absolutePath;
    uint64_t modId;
    uint32_t modPriority;
};

std::map<std::pair<uint64_t, std::string>, uint64_t> fileIds;
std::map<uint64_t, LanguageFile> activeFiles;
uint64_t nextId = 1;
uint64_t revision = 0;

std::string LanguageSuffix(const modloader_file_t& file) {
    if ((file.flags & MODLOADER_FF_IS_DIRECTORY) || !file.buffer || !file.parent ||
        file.pos_filename > file.pos_eos) {
        return {};
    }

    std::string name(file.buffer + file.pos_filename, file.pos_eos - file.pos_filename);
    std::transform(name.begin(), name.end(), name.begin(), [](char character) -> char {
        return character >= 'A' && character <= 'Z' ? character - 'A' + 'a' : character;
    });
    if (!name.ends_with(".fxt")) {
        return {};
    }

    name.resize(name.size() - 4);
    const auto separator = name.rfind('.');
    if (separator == std::string::npos || separator == 0) {
        return {};
    }

    static constexpr std::string_view languages[] = {
        "english", "french", "german", "italian", "spanish", "russian", "japanese",
        "polish", "brazilianportuguese", "portuguese", "chinesesimplified",
        "chinesetraditional", "korean", "turkish", "ukrainian"
    };
    const auto suffix = std::string_view(name).substr(separator + 1);
    for (auto language : languages) {
        if (suffix == language) {
            return std::string(language);
        }
    }
    return {};
}

int GetBehaviour(modloader_plugin_t* plugin, modloader_file_t* file) noexcept {
    try {
        if (LanguageSuffix(*file).empty()) {
            return MODLOADER_BEHAVIOUR_NO;
        }
        const auto [entry, inserted] = fileIds.try_emplace(
            std::make_pair(file->parent->id, std::string(file->buffer, file->pos_eos)), nextId);
        if (inserted) {
            ++nextId;
        }
        file->behaviour = entry->second;
        return MODLOADER_BEHAVIOUR_YES;
    } catch (...) {
        plugin->loader->Log("std.language: could not classify a localization file");
        return MODLOADER_BEHAVIOUR_NO;
    }
}

int RegisterFile(modloader_plugin_t* plugin, const modloader_file_t* file) noexcept {
    try {
        auto language = LanguageSuffix(*file);
        if (language.empty()) {
            return 1;
        }
        std::string path = plugin->loader->gamepath;
        if (!path.empty() && path.back() != '/' && path.back() != '\\') {
            path += '\\';
        }
        path.append(file->buffer, file->pos_eos);
        activeFiles.insert_or_assign(file->behaviour,
            LanguageFile{std::move(language), std::move(path), file->parent->id, file->parent->priority});
        ++revision;
        plugin->loader->Log("std.language: registered %s", file->buffer);
        return 0;
    } catch (...) {
        plugin->loader->Log("std.language: could not register %s", file->buffer);
        return 1;
    }
}

int UninstallFile(modloader_plugin_t* plugin, const modloader_file_t* file) {
    if (activeFiles.erase(file->behaviour)) {
        ++revision;
        plugin->loader->Log("std.language: removed %s", file->buffer);
    }
    return 0;
}

int Shutdown(modloader_plugin_t*) {
    activeFiles.clear();
    fileIds.clear();
    ++revision;
    return 0;
}
} // namespace

extern "C" uint64_t __cdecl VisitLanguageFilesV1(LanguageFileVisitorV1 visitor, void* context) {
    if (visitor) {
        for (const auto& [id, file] : activeFiles) {
            visitor(context, file.language.c_str(), file.absolutePath.c_str(), file.modId, file.modPriority);
        }
    }
    return revision;
}

extern "C" void __cdecl GetLoaderVersion(uint8_t* major, uint8_t* minor, uint8_t* apiRevision) {
    *major = MODLOADER_VERSION_MAJOR;
    *minor = MODLOADER_VERSION_MINOR;
    *apiRevision = MODLOADER_VERSION_REVISION;
}

extern "C" void __cdecl GetPluginData(modloader_plugin_t* plugin) {
    static const char* extensions[] = {"fxt"};
    // Mod Loader checks lower numeric handler priorities first. Stock std.text uses 50.
    plugin->priority = 49;
    plugin->extable = extensions;
    plugin->extable_len = 1;
    plugin->GetBehaviour = GetBehaviour;
    plugin->InstallFile = RegisterFile;
    plugin->ReinstallFile = RegisterFile;
    plugin->UninstallFile = UninstallFile;
    plugin->OnShutdown = Shutdown;
}
