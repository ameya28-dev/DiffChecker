#ifndef DIFFCHECKER_PLATFORM_UNIX_FILE_READER_HPP
#define DIFFCHECKER_PLATFORM_UNIX_FILE_READER_HPP

#include <filesystem>
#include <optional>
#include <string>

#include "core/text_decoding.hpp"

// Reads a whole file, or a pipe until it ends. On failure returns nothing and sets `error` to a readable reason.
std::optional<LoadedText> loadTextFile(const std::filesystem::path& path, std::string& error);

#endif // DIFFCHECKER_PLATFORM_UNIX_FILE_READER_HPP
