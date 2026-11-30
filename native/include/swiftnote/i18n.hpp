#pragma once

#include <string_view>

namespace swiftnote {

// Zero-allocation bilingual helper (English / Tiếng Việt) rendered natively with Plus Jakarta Sans.
[[nodiscard]] inline constexpr const char* tr(bool vi, const char* en, const char* vn) noexcept {
    return vi ? vn : en;
}

} // namespace swiftnote
