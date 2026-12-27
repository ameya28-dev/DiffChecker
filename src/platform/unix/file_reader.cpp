#include "platform/unix/file_reader.hpp"

#include <algorithm>
#include <fstream>
#include <system_error>

namespace {

    constexpr size_t kMaxFileSize = size_t{64} * 1024 * 1024;
    constexpr size_t kChunkSize   = size_t{1024} * 1024;

} // namespace

std::optional<LoadedText> loadTextFile(const std::filesystem::path& path, std::string& error) {
    std::error_code ignored;
    if (std::filesystem::is_directory(path, ignored)) {
        error = "It is a folder.";
        return std::nullopt;
    }
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        error = "It may have been moved, or you may not have permission to read it.";
        return std::nullopt;
    }
    // The size is not known in advance for pipes, and some special files never end.
    std::string bytes;
    while (file) {
        const size_t done = bytes.size();
        bytes.resize(done + std::min(kChunkSize, kMaxFileSize + 1 - done));
        file.read(bytes.data() + done, static_cast<std::streamsize>(bytes.size() - done));
        bytes.resize(done + static_cast<size_t>(file.gcount()));
        if (bytes.size() > kMaxFileSize) {
            error = "It is larger than 64 MB.";
            return std::nullopt;
        }
    }
    if (file.bad()) {
        error = "Reading it failed.";
        return std::nullopt;
    }
    return decodeText(bytes, LineBreak::Lf);
}
