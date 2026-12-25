#include "platform/legacy_encoding.hpp"

#include <stdexcept>
#include <vector>

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

namespace legacy_encoding {
namespace {
constexpr UINT kCodePageCp932 = 932;
} // namespace

std::string GameText(std::string_view utf8) {
    if (utf8.contains('\0')) {
        throw std::runtime_error("config string contains a null byte");
    }
    if (utf8.empty()) {
        return {};
    }
    const auto length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (!length) {
        throw std::runtime_error("config string is not valid UTF-8");
    }
    std::vector<wchar_t> wide(length);
    MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), static_cast<int>(utf8.size()), wide.data(), length);
    BOOL       substituted = FALSE;
    const auto count = WideCharToMultiByte(kCodePageCp932, WC_NO_BEST_FIT_CHARS, wide.data(), length, nullptr, 0, nullptr, &substituted);
    if (!count || substituted) {
        throw std::runtime_error("config string cannot be represented in CP932");
    }
    std::string encoded(count, '\0');
    WideCharToMultiByte(kCodePageCp932, WC_NO_BEST_FIT_CHARS, wide.data(), length, encoded.data(), count, nullptr, &substituted);
    return encoded;
}

std::optional<std::string> ReadableText(std::string_view cp932) {
    if (cp932.contains('\0')) {
        return std::nullopt;
    }
    if (cp932.empty()) {
        return std::string{};
    }
    const auto length = MultiByteToWideChar(kCodePageCp932, MB_ERR_INVALID_CHARS, cp932.data(), static_cast<int>(cp932.size()), nullptr, 0);
    if (!length) {
        return std::nullopt;
    }
    std::vector<wchar_t> wide(length);
    MultiByteToWideChar(kCodePageCp932, MB_ERR_INVALID_CHARS, cp932.data(), static_cast<int>(cp932.size()), wide.data(), length);
    const auto count = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(), length, nullptr, 0, nullptr, nullptr);
    if (!count) {
        return std::nullopt;
    }
    std::string text(count, '\0');
    WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide.data(), length, text.data(), count, nullptr, nullptr);
    return text;
}
} // namespace legacy_encoding
