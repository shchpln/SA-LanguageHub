#pragma once

#include <stdint.h>

// Resolve "VisitLanguageFilesV1" from std.language.dll on the game thread.
// Strings are borrowed for the duration of the callback. Copy any retained data.
// Do not trigger a Mod Loader rescan from the callback.
using LanguageFileVisitorV1 = void (__cdecl *)(
    void* context, const char* language, const char* absolutePath,
    uint64_t modId, uint32_t modPriority);

using VisitLanguageFilesV1Fn = uint64_t (__cdecl *)(
    LanguageFileVisitorV1 visitor, void* context);
// A null visitor queries the revision without enumerating files.
