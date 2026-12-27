#pragma once

#include <array>
#include <optional>
#include <string>
#include <string_view>

namespace UpdateCheck {
    constexpr auto releaseUrl = L"https://github.com/trgksoft/qASIO/releases/latest";
    using Version = std::array<unsigned short, 4>;

    std::optional<Version> stableVersion(std::string_view response);
    std::wstring newerVersionLabel(const Version &version);
    std::wstring availableVersion() noexcept;
}
