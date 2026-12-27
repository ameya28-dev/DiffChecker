#include "platform/win32/file_reader.hpp"

#include <memory>
#include <string_view>

#include "platform/win32/win32_util.hpp"
#include "platform/win32/windows_api.hpp"

namespace {

    constexpr LONGLONG kMaxFileSize = 64ll * 1024 * 1024;

    struct HandleCloser {
        void operator()(const HANDLE h) const {
            CloseHandle(h);
        }
    };

    // Text that is not Unicode is in the system code page.
    std::u16string decodeSystemCodePage(const std::string_view bytes) {
        if (bytes.empty()) {
            return {};
        }
        const int size   = static_cast<int>(bytes.size());
        const int length = MultiByteToWideChar(CP_ACP, 0, bytes.data(), size, nullptr, 0);
        std::u16string out(static_cast<size_t>(length), u'\0');
        if (length > 0) {
            MultiByteToWideChar(CP_ACP, 0, bytes.data(), size, asWide(out.data()), length);
        }
        return out;
    }

} // namespace

std::optional<LoadedText> loadTextFile(const std::wstring& path, std::wstring& error) {
    const HANDLE raw = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
        nullptr, OPEN_EXISTING, 0, nullptr);
    if (raw == INVALID_HANDLE_VALUE) {
        error = L"It may have been moved, or you may not have permission to read it.";
        return std::nullopt;
    }
    const std::unique_ptr<void, HandleCloser> file(raw);

    LARGE_INTEGER size{};
    if (!GetFileSizeEx(file.get(), &size)) {
        error = L"Its size could not be read.";
        return std::nullopt;
    }
    if (size.QuadPart > kMaxFileSize) {
        error = L"It is larger than 64 MB.";
        return std::nullopt;
    }
    std::string bytes(static_cast<size_t>(size.QuadPart), '\0');
    size_t done = 0;
    while (done < bytes.size()) {
        DWORD got = 0;
        if (!ReadFile(file.get(), bytes.data() + done, static_cast<DWORD>(bytes.size() - done), &got, nullptr)) {
            error = L"Reading it failed.";
            return std::nullopt;
        }
        if (got == 0) {
            break;
        }
        done += got;
    }
    bytes.resize(done);
    return decodeText(bytes, LineBreak::CrLf, decodeSystemCodePage);
}
