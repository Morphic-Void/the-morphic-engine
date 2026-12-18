
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    report_x11.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    18 Dec 26
//
//  A private reporting connection and its one outstanding checked request.

#pragma once

#include "platform/platform_defines.hpp"
#if MV_PLATFORM_LINUX
#include "containers/TInstance.hpp"
#include <cstdint>

struct xcb_connection_t;

namespace platform::native
{

enum class EReportStep;
struct SReportSession;
struct SX11Report;
struct SRandR;

enum class EX11Query
{
    connect, extensions, randr_version, dri3_version, ready,
    resources, providers, provider, crtc, transform, primary, output,
    non_desktop_atom, non_desktop, connector_atom, connector, connector_name, monitors, monitor_name
};

struct SX11Reply
{
    SX11Reply() noexcept = default;
    SX11Reply(const SX11Reply&) = delete;
    SX11Reply& operator=(const SX11Reply&) = delete;
    ~SX11Reply() noexcept;

    void* data{};
    std::size_t size{};
    void (*release)(void* const) noexcept{}; // Borrowed bytes need no release.
    std::uint8_t error{};
    bool randr{}, dri3{};
    std::uint8_t randr_error_base{};
};

// Replay substitutes the wire exchange. The same cursor owns and interprets
// returned XCB replies, including protocol errors and delayed delivery.
struct SX11ReportApi
{
    void* context{};
    const char* (*display)(void* const) noexcept;
    void (*connect)(SX11Report&, const char* const) noexcept;
    int (*error)(const SX11Report&) noexcept;
    bool (*send)(SX11Report&) noexcept;
    bool (*poll)(const SX11Report&, SX11Reply&) noexcept;
    void (*disconnect)(const SX11Report&) noexcept;
};

struct SX11Version
{
    std::uint32_t major{}, minor{};

    [[nodiscard]] bool supports(const std::uint32_t minimum_minor) const noexcept
    {
        return (major > 1u) || ((major == 1u) && (minor >= minimum_minor));
    }
};

struct SX11Report
{
    explicit SX11Report(const SX11ReportApi& source) noexcept;
    SX11Report(const SX11Report&) = delete;
    SX11Report& operator=(const SX11Report&) = delete;
    ~SX11Report() noexcept;

    const SX11ReportApi api;
    xcb_connection_t* connection{};
    std::uint32_t root{};
    EX11Query query{ EX11Query::connect };
    unsigned sequence{};
    bool pending{}, has_dri3{};
    SX11Version randr{}, dri3{};
    std::uint8_t dri3_error{}, randr_error_base{};
    std::uint64_t request_start_ns{}, setup_ns{};
    std::uint32_t timed_query{};
    std::uint32_t target{}, config_timestamp{}, atom{}, initial_calls{};
    TInstance<SRandR> topology;
};

[[nodiscard]] const SX11ReportApi& x11_report_api() noexcept;

[[nodiscard]] EReportStep begin_randr(SReportSession& session) noexcept;
[[nodiscard]] EReportStep consume_randr(SReportSession& session, const SX11Reply& reply) noexcept;
[[nodiscard]] EReportStep x11_report_step(SReportSession& session, const SX11ReportApi& api) noexcept;

}   //  namespace platform::native
#endif
