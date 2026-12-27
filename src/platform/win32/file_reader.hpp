#pragma once
#include <optional>
#include <string>

#include "core/text_decoding.hpp"

// Reads a whole file. On failure returns nothing and sets `error` to a readable reason.
std::optional<LoadedText> loadTextFile(const std::wstring &path, std::wstring &error);
