#pragma once

#include <spdlog/sinks/sink.h>
#include <tracy/Tracy.hpp>

class TracySink final : public spdlog::sinks::sink {
public:
    void log(const spdlog::details::log_msg &msg) override {
        using Severity = tracy::MessageSeverity;
        Severity severity;
        switch (msg.level) {
            case spdlog::level::trace: severity = Severity::Trace; break;
            case spdlog::level::debug: severity = Severity::Debug; break;
            case spdlog::level::info: severity = Severity::Info; break;
            case spdlog::level::warn: severity = Severity::Warning; break;
            case spdlog::level::err: severity = Severity::Error; break;
            case spdlog::level::critical: severity = Severity::Fatal; break;
            default: return;
        }

        // Tracy requires length < UINT16_MAX. Keep UTF-8 characters intact.
        size_t size = msg.payload.size();
        if (size >= UINT16_MAX) {
            size = UINT16_MAX - 1;
            while (size && (msg.payload.data()[size] & 0xc0) == 0x80) --size;
        }
        if (size) TracyLogString(severity, 0, 0, size, msg.payload.data());
    }

    // Tracy supplies timestamps, thread IDs and severity separately.
    void flush() override {}
    void set_pattern(const std::string &) override {}
    void set_formatter(std::unique_ptr<spdlog::formatter>) override {}
};
