
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    window_record.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    04 Nov 26
//
//  Implements window close-request sequencing, close decisions and conversion
//  of native pixel extents into the published logical window state.

#include "runtime/window_record.hpp"

namespace platform::runtime
{

bool SWindowRecord::request_close() noexcept
{
    if (snapshot.phase != windows::EWindowPhase::open) return false;
    if (snapshot.close_request == UINT64_MAX)
    {
        close(UINT32_MAX);
        return true;
    }
    ++snapshot.close_request;
    snapshot.phase = windows::EWindowPhase::close_pending;
    return true;
}

services::EServiceStatus SWindowRecord::answer_close(const windows::SAnswerClose& answer) noexcept
{
    if ((answer.accept > 1u) || answer.reserved) return services::EServiceStatus::invalid_request;
    if (snapshot.phase == windows::EWindowPhase::closing) return services::EServiceStatus::closing;
    if ((snapshot.phase != windows::EWindowPhase::close_pending) || !answer.close_request ||
        (answer.close_request != snapshot.close_request)) return services::EServiceStatus::stale;
    snapshot.phase = answer.accept ? windows::EWindowPhase::closing : windows::EWindowPhase::open;
    return services::EServiceStatus::success;
}

void SWindowRecord::close(const std::uint32_t failure) noexcept
{
    snapshot.phase = windows::EWindowPhase::closing;
    if (failure && !snapshot.failure) snapshot.failure = failure;
}

void SWindowRecord::observe(const windows::SWindowObservation& observation) noexcept
{
    static_cast<windows::SWindowObservation&>(snapshot) = observation;
    const auto logical = [&](const std::uint32_t pixels)
    {
        return static_cast<std::uint32_t>(((static_cast<std::uint64_t>(pixels) * 96u) +
            (snapshot.dpi >> 1u)) / snapshot.dpi);
    };
    snapshot.logical_width = logical(snapshot.pixel_width);
    snapshot.logical_height = logical(snapshot.pixel_height);
}

std::uint32_t SWindowRecord::changes(const windows::SWindowSnapshot& previous) const noexcept
{
    const bool extent = (snapshot.pixel_width != previous.pixel_width) ||
        (snapshot.pixel_height != previous.pixel_height) || (snapshot.extent_valid != previous.extent_valid);
    std::uint32_t result{};
    if (extent || (snapshot.drawable() != previous.drawable()) || (snapshot.mode != previous.mode))
    {
        result |= windows::k_presentation;
    }
    if (extent || (snapshot.origin_valid != previous.origin_valid) || (snapshot.origin_x != previous.origin_x) ||
        (snapshot.origin_y != previous.origin_y) || (snapshot.dpi != previous.dpi) ||
        (snapshot.dpi_source != previous.dpi_source))
    {
        result |= windows::k_geometry;
    }
    if (snapshot.focus != previous.focus) result |= windows::k_focus;
    if ((snapshot.visibility != previous.visibility) || (snapshot.maximised_x != previous.maximised_x) ||
        (snapshot.maximised_y != previous.maximised_y) || (snapshot.mode != previous.mode))
    {
        result |= windows::k_visibility;
    }
    return result;
}

}   //  namespace platform::runtime
