
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    report_messages.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    18 Nov 26
//
//  Public Platform report facility operations, acquired snapshots and provider status bytes.

#pragma once

#include "framework/services/facility_messages.hpp"
#include <cstring>

namespace platform::reports
{

enum class EStatus : std::uint8_t
{
    success, unavailable, not_ready, update_in_progress, invalid_request, failed,
    allocation_failed, interrupted, delivery_failed
};

enum class ELastUpdate : std::uint8_t { none, succeeded, failed, cancelled };

enum class EStage : std::uint8_t { none, capture, validation, schema, publication, lifecycle, authoring };

enum class EReason : std::uint8_t
{
    none, native_failure, invalid_data, retry_exhausted, limit_exceeded, deadline_exceeded,
    allocation_failed, transport_failed, closing, clock_failed, unsupported_backend
};

enum class EErrorDomain : std::uint8_t { none, win32, hresult, xcb, x11, linux_errno };

struct SFailure
{
    EStage stage{};
    EReason reason{};
    EErrorDomain domain{};
    std::uint32_t native_error{};
};

struct SCaptureIdentity
{
    modules::SModuleInstance platform_instance;
    std::uint64_t capture_id{};
};

struct SProviderStatus
{
    std::uint64_t completed_capture{};
    SFailure failure;
    ELastUpdate last_update{};
    bool in_progress{};
};

inline constexpr services::SServiceContract k_report_contract{ 3u, 1u };
inline constexpr std::uint16_t k_refresh = 1u;

[[nodiscard]] inline services::SFacilityStatus encode_status(const SProviderStatus& status) noexcept
{
    services::SFacilityStatus result;
    result.count = sizeof(result.bytes);
    for (unsigned i = 0u; i < 8u; ++i)
    {
        result.bytes[i] = static_cast<std::uint8_t>(status.completed_capture >> (i << 3u));
    }
    for (unsigned i = 0u; i < 4u; ++i)
    {
        result.bytes[8u + i] = static_cast<std::uint8_t>(status.failure.native_error >> (i << 3u));
    }
    result.bytes[12] = static_cast<std::uint8_t>(status.last_update);
    result.bytes[13] = static_cast<std::uint8_t>(status.failure.stage);
    result.bytes[14] = static_cast<std::uint8_t>(status.failure.reason);
    result.bytes[15] = static_cast<std::uint8_t>(status.failure.domain);
    result.bytes[16] = status.in_progress ? 1u : 0u;
    return result;
}

[[nodiscard]] inline bool decode_status(const services::SFacilityStatus& source, SProviderStatus& status) noexcept
{
    if ((source.count != sizeof(source.bytes)) || (source.bytes[12] > static_cast<unsigned>(ELastUpdate::cancelled)) ||
        (source.bytes[13] > static_cast<unsigned>(EStage::authoring)) || (source.bytes[14] > static_cast<unsigned>(EReason::unsupported_backend)) ||
        (source.bytes[15] > static_cast<unsigned>(EErrorDomain::linux_errno)) || (source.bytes[16] > 1u) ||
        source.bytes[17] || source.bytes[18] || source.bytes[19])
    {
        return false;
    }
    SProviderStatus result;
    for (unsigned i = 0u; i < 8u; ++i)
    {
        result.completed_capture |= static_cast<std::uint64_t>(source.bytes[i]) << (i << 3u);
    }
    for (unsigned i = 0u; i < 4u; ++i)
    {
        result.failure.native_error |= static_cast<std::uint32_t>(source.bytes[8u + i]) << (i << 3u);
    }
    result.last_update = static_cast<ELastUpdate>(source.bytes[12]);
    result.failure.stage = static_cast<EStage>(source.bytes[13]);
    result.failure.reason = static_cast<EReason>(source.bytes[14]);
    result.failure.domain = static_cast<EErrorDomain>(source.bytes[15]);
    result.in_progress = source.bytes[16] != 0u;
    const bool failed = (result.last_update == ELastUpdate::failed) || (result.last_update == ELastUpdate::cancelled);
    if (((result.last_update == ELastUpdate::none) != !result.completed_capture) ||
        (failed != (result.failure.stage != EStage::none)) || (failed != (result.failure.reason != EReason::none)) ||
        (!failed && (result.failure.domain != EErrorDomain::none)) || ((result.failure.domain == EErrorDomain::none) && result.failure.native_error))
    {
        return false;
    }
    status = result;
    return true;
}

[[nodiscard]] inline services::OpenServiceRequest open(const services::SServiceRequestId request) noexcept
{
    return { module_ids::platform, k_report_contract.number, k_report_contract.version, request };
}

[[nodiscard]] inline services::FacilityReadRequest read(const services::SServiceRoute route,
    const services::SServiceRequestId request, const services::EFacilityRead mode) noexcept
{
    return { request, route, mode };
}

[[nodiscard]] inline services::ServiceRequest refresh(const services::SServiceRoute route,
    const services::SServiceRequestId request) noexcept
{
    return { route, request, k_refresh, services::k_snapshot_on_success };
}

// The grant owns descriptor and bytes together until AssetReleaseRequest.
[[nodiscard]] inline bool snapshot(const services::SFacilityGrant grant, const modules::SModuleInstance provider,
    SProviderStatus& status) noexcept
{
    const auto* const descriptor = grant.descriptor;
    return grant.acquisition && descriptor && (descriptor->size == sizeof(*descriptor)) && (descriptor->version == 1u) &&
        (descriptor->kind == schema::ESchemaOutput::runtime_data_block) && provider.value &&
        (descriptor->provider.value == provider.value) && descriptor->revision && descriptor->bytes.data() &&
        descriptor->bytes.size() && decode_status(descriptor->status, status);
}

// Decode only a successful routed refresh. Once the caller receives a grant,
// it must release it even if a subsequent semantic check rejects the bytes.
[[nodiscard]] inline bool refresh_grant(const services::ServiceReply& reply, services::SFacilityGrant& grant) noexcept
{
    if ((reply.opcode != k_refresh) || (reply.notice != services::EServiceNotice::completed) ||
        (reply.status != services::EServiceStatus::success) || (reply.payload_size != sizeof(grant)))
    {
        return false;
    }
    std::memcpy(&grant, reply.payload, sizeof(grant));
    return grant.acquisition && grant.descriptor;
}

}   //  namespace platform::reports
