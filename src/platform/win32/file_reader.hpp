#ifndef DIFFCHECKER_PLATFORM_WIN32_FILE_READER_HPP
#define DIFFCHECKER_PLATFORM_WIN32_FILE_READER_HPP

#include <optional>
#include <string>

#include "core/text_decoding.hpp"

// Reads a whole file. On failure returns nothing and sets `error` to a readable reason.
std::optional<LoadedText> loadTextFile(const std::wstring& path, std::wstring& error);

#endif // DIFFCHECKER_PLATFORM_WIN32_FILE_READER_HPP
