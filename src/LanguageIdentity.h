#pragma once

#include <string_view>

struct LanguageIdentity {
    std::wstring_view sectionPrefix;
    const char* shortCode;
    std::string_view filenameName;
};

// Array indices are the stable public codes in LANGUAGE_IDS.md.
inline constexpr LanguageIdentity languageIdentities[] = {
    {L"", "en", "english"},
    {L"", "fr", "french"},
    {L"", "de", "german"},
    {L"", "it", "italian"},
    {L"", "es", "spanish"},
    {L"Russian", "ru", "russian"},
    {L"Japanese", "ja", "japanese"},
    {L"Polish", "pl", "polish"},
    {L"BrazilianPortuguese", "ptb", "brazilian"},
    {L"Portuguese", "pt", "portuguese"},
    {L"ChineseSimplified", "zhs", "schinese"},
    {L"ChineseTraditional", "zht", "tchinese"},
    {L"Korean", "ko", "korean"},
    {L"Turkish", "tr", "turkish"},
    {L"Ukrainian", "uk", "ukrainian"}
};
