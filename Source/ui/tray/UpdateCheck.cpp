#include "UpdateCheck.h"

#include <Windows.h>
#include <winhttp.h>
#include <charconv>
#include <memory>
#include <stdexcept>
#include "lib/json.hpp"
#include "logging/logger.h"
#include "version.h"

namespace UpdateCheck {

std::optional<Version> stableVersion(std::string_view response) {
    auto release = nlohmann::json::parse(response, nullptr, false);
    if (!release.is_object() || release["draft"] != false || release["prerelease"] != false ||
        !release["tag_name"].is_string()) return {};

    std::string_view tag = release["tag_name"].get_ref<const std::string &>();
    if (!tag.empty() && tag.front() == 'v') tag.remove_prefix(1);
    Version version{};
    auto pos = tag.data();
    auto end = pos + tag.size();
    for (size_t i = 0; i < version.size(); ++i) {
        if (i && (pos == end || *pos++ != '.')) return {};
        auto result = std::from_chars(pos, end, version[i]);
        if (result.ec != std::errc{}) return {};
        pos = result.ptr;
    }
    if (pos != end) return {};
    return version;
}

namespace {
constexpr Version installed{PRODUCT_VERSION};

struct CloseInternet {
    void operator()(HINTERNET handle) const { WinHttpCloseHandle(handle); }
};
using Internet = std::unique_ptr<void, CloseInternet>;

[[noreturn]] void networkError(DWORD error = GetLastError()) {
    throw std::runtime_error(fmt::format("WinHTTP error {}", error));
}

Version fetchLatest() {
    Internet session(WinHttpOpen(L"qASIO", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                 nullptr, nullptr, 0));
    if (!session || !WinHttpSetTimeouts(session.get(), 3000, 3000, 3000, 5000)) networkError();
    Internet connection(WinHttpConnect(session.get(), L"api.github.com", INTERNET_DEFAULT_HTTPS_PORT, 0));
    if (!connection) networkError();
    Internet request(WinHttpOpenRequest(connection.get(), L"GET", L"/repos/trgksoft/qASIO/releases/latest",
                                        nullptr, nullptr, nullptr, WINHTTP_FLAG_SECURE));
    DWORD disable = WINHTTP_DISABLE_COOKIES;
    if (!request || !WinHttpSetOption(request.get(), WINHTTP_OPTION_DISABLE_FEATURE, &disable, sizeof disable) ||
        !WinHttpSendRequest(request.get(), nullptr, 0, nullptr, 0, 0, 0) ||
        !WinHttpReceiveResponse(request.get(), nullptr)) networkError();

    DWORD status = 0, size = sizeof status;
    if (!WinHttpQueryHeaders(request.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                             nullptr, &status, &size, nullptr)) networkError();
    if (status != 200) throw std::runtime_error(fmt::format("GitHub returned HTTP {}", status));

    std::string body;
    char buffer[8192];
    DWORD bytes;
    while (WinHttpReadData(request.get(), buffer, sizeof buffer, &bytes)) {
        if (!bytes) {
            if (auto version = stableVersion(body)) return *version;
            throw std::runtime_error("invalid stable release metadata or tag");
        }
        if (body.size() + bytes > 512 * 1024) throw std::runtime_error("response exceeded 512 KiB");
        body.append(buffer, bytes);
    }
    networkError();
}

} // namespace

std::wstring availableVersion() noexcept {
    try {
        return newerVersionLabel(fetchLatest());
    } catch (const std::exception &e) {
        if (mainlog) mainlog->warn("Update check failed: {}", e.what());
        return {};
    }
}

std::wstring newerVersionLabel(const Version &v) {
    if (v <= installed) return {};
    return L"v" + std::to_wstring(v[0]) + L"." + std::to_wstring(v[1]) + L"." +
           std::to_wstring(v[2]) + L"." + std::to_wstring(v[3]);
}

} // namespace UpdateCheck
