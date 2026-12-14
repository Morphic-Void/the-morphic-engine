
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    facility_messages.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    02 Dec 26
//
//  Version-1 registered facilities, opaque provider status and acquired immutable snapshots.

#pragma once

#include "framework/services/service_protocol.hpp"
#include "framework/assets/asset_messages.hpp"
#include "framework/module/host_eligible_budget.hpp"
#include "foundation/schema/data_operation.hpp"

namespace services
{

//==============================================================================
//  Facility registration and activation
//==============================================================================

struct SFacilityRegistration { std::uint64_t value{}; };

struct SFacilityStatus
{
    std::uint8_t count{};
    std::uint8_t bytes[20]{};

    [[nodiscard]] bool valid() const noexcept
    {
        if (count > sizeof(bytes)) return false;
        for (std::size_t index = count; index < sizeof(bytes); ++index)
        {
            if (bytes[index]) return false;
        }
        return true;
    }
};

struct SFacilityLayout
{
    std::uint8_t size, version{ 1u };
    template<typename T>
    [[nodiscard]] constexpr bool matches() const noexcept { return (size == sizeof(T)) && (version == 1u); }
};

struct FacilityRegisterRequest
{
    SServiceRequestId request;
    SServiceContract contract;
    SFacilityStatus status;
    schema::ESchemaOutput kind{};
    SFacilityLayout layout{ sizeof(FacilityRegisterRequest) };
};

struct FacilityRegisterResult
{
    SServiceRequestId request;
    SFacilityRegistration registration;
    EServiceStatus status{ EServiceStatus::invalid_request };
    SFacilityLayout layout{ sizeof(FacilityRegisterResult) };
};

struct FacilityActivated
{
    SFacilityRegistration registration;
    SFacilityLayout layout{ sizeof(FacilityActivated) };
};

//==============================================================================
//  Publication, status and withdrawal
//==============================================================================

struct FacilityPublishRequest
{
    SServiceRequestId request;
    SFacilityRegistration registration;
    std::uint64_t expected_revision{};
    CAssetAcquisitionId source;
    modules::SEligibleBudgetAnchor deadline;
    std::uint64_t operation{}; // ServiceCommand::operation, or zero for unsolicited publication.
    SFacilityStatus status;
    SFacilityLayout layout{ sizeof(FacilityPublishRequest) };
};

enum class EFacilityCompletion : std::uint8_t { none, committed, abandoned };

struct FacilityPublishResult
{
    SServiceRequestId request;
    SFacilityRegistration registration;
    std::uint64_t revision{};
    EServiceStatus status{ EServiceStatus::invalid_request };
    EFacilityCompletion completion{};
    SFacilityLayout layout{ sizeof(FacilityPublishResult) };
};

struct FacilityStatusRequest
{
    SServiceRequestId request;
    SFacilityRegistration registration;
    std::uint64_t expected_revision{};
    SFacilityStatus status;
    SFacilityLayout layout{ sizeof(FacilityStatusRequest) };
};

struct FacilityStatusResult
{
    SServiceRequestId request;
    SFacilityRegistration registration;
    std::uint64_t revision{};
    EServiceStatus status{ EServiceStatus::invalid_request };
    SFacilityLayout layout{ sizeof(FacilityStatusResult) };
};

struct FacilityWithdrawRequest
{
    SServiceRequestId request;
    SFacilityRegistration registration;
    SFacilityLayout layout{ sizeof(FacilityWithdrawRequest) };
};

struct FacilityWithdrawResult
{
    SServiceRequestId request;
    SFacilityRegistration registration;
    EServiceStatus status{ EServiceStatus::invalid_request };
    SFacilityLayout layout{ sizeof(FacilityWithdrawResult) };
};

//==============================================================================
//  Snapshot requests, grants and observations
//==============================================================================

enum class EFacilityRead : std::uint8_t { status_only, current_data };

struct FacilityReadRequest
{
    SServiceRequestId request;
    SServiceRoute route;
    EFacilityRead mode{};
    SFacilityLayout layout{ sizeof(FacilityReadRequest) };
};

struct SFacilitySnapshotV1
{
    std::uint32_t size{ sizeof(SFacilitySnapshotV1) };
    std::uint16_t version{ 1u };
    schema::ESchemaOutput kind{};
    modules::SModuleInstance provider;
    std::uint64_t revision{};
    SFacilityStatus status;
    CByteConstView bytes;
};

// Release via AssetReleaseRequest after the final descriptor or byte access.
struct SFacilityGrant
{
    CAssetAcquisitionId acquisition;
    const SFacilitySnapshotV1* descriptor{};
};

struct SFacilityObservation
{
    std::uint64_t revision{};
    SFacilityStatus status;
};

struct FacilityReadResult
{
    SServiceRequestId request;
    EServiceStatus status{ EServiceStatus::invalid_request };
    EFacilityRead mode{};
    std::uint8_t available{};
    SFacilityLayout layout{ sizeof(FacilityReadResult) };
    union
    {
        SFacilityObservation observation{};
        SFacilityGrant grant;
    };
    constexpr FacilityReadResult() noexcept : observation{} {}
    explicit constexpr FacilityReadResult(const SFacilityGrant granted) noexcept : mode{ EFacilityRead::current_data }, grant{ granted } {}
};

inline constexpr std::uint16_t k_snapshot_on_success = 1u;

static_assert(sizeof(SFacilityLayout) == 2u);
static_assert(sizeof(SFacilityStatus) == 21u);
static_assert(sizeof(FacilityRegisterRequest) == 40u);
static_assert(sizeof(FacilityRegisterResult) == 24u);
static_assert(sizeof(FacilityActivated) == 16u);
static_assert(sizeof(FacilityPublishRequest) == 96u);
static_assert(sizeof(FacilityPublishResult) == 32u);
static_assert(sizeof(FacilityStatusResult) == 32u);
static_assert(sizeof(FacilityWithdrawRequest) == 24u);
static_assert(sizeof(FacilityWithdrawResult) == 24u);
static_assert(sizeof(FacilityReadRequest) == 24u);
static_assert(offsetof(FacilityReadResult, grant) == 16u);
static_assert(offsetof(FacilityPublishRequest, deadline) == 32u);
static_assert(offsetof(FacilityPublishRequest, operation) == 64u);
static_assert(offsetof(SFacilityGrant, descriptor) == 8u);
static_assert(offsetof(SFacilitySnapshotV1, bytes) == 48u);
static_assert(std::is_standard_layout_v<SFacilitySnapshotV1>);
static_assert(sizeof(SFacilityGrant) <= sizeof(ServiceReply::payload));
static_assert(std::is_standard_layout_v<FacilityPublishRequest> && std::is_trivially_copyable_v<FacilityPublishRequest>);
static_assert(offsetof(SFacilitySnapshotV1, provider) == 8u);
static_assert(offsetof(SFacilitySnapshotV1, status) == 24u);
static_assert(sizeof(FacilityStatusRequest) == 48u);
static_assert(sizeof(FacilityReadResult) == 48u);
static_assert(std::is_trivially_copyable_v<FacilityRegisterRequest> && (sizeof(FacilityRegisterRequest) <= 48u));
static_assert(std::is_trivially_copyable_v<FacilityRegisterResult> && (sizeof(FacilityRegisterResult) <= 48u));
static_assert(std::is_trivially_copyable_v<FacilityActivated> && (sizeof(FacilityActivated) <= 48u));
static_assert(std::is_trivially_copyable_v<FacilityPublishResult> && (sizeof(FacilityPublishResult) <= 48u));
static_assert(std::is_trivially_copyable_v<FacilityStatusRequest> && (sizeof(FacilityStatusRequest) <= 48u));
static_assert(std::is_trivially_copyable_v<FacilityStatusResult> && (sizeof(FacilityStatusResult) <= 48u));
static_assert(std::is_trivially_copyable_v<FacilityWithdrawRequest> && (sizeof(FacilityWithdrawRequest) <= 48u));
static_assert(std::is_trivially_copyable_v<FacilityWithdrawResult> && (sizeof(FacilityWithdrawResult) <= 48u));
static_assert(std::is_trivially_copyable_v<FacilityReadRequest> && (sizeof(FacilityReadRequest) <= 48u));
static_assert(std::is_trivially_copyable_v<FacilityReadResult> && (sizeof(FacilityReadResult) <= 48u));

}   //  namespace services

MV_REGISTER_SYSTEM_TYPE(services::FacilityRegisterRequest, system_type_ids::facility_register_request);
MV_REGISTER_SYSTEM_TYPE(services::FacilityRegisterResult, system_type_ids::facility_register_result);
MV_REGISTER_SYSTEM_TYPE(services::FacilityActivated, system_type_ids::facility_activated);
MV_REGISTER_SYSTEM_TYPE(services::FacilityPublishRequest, system_type_ids::facility_publish_request);
MV_REGISTER_SYSTEM_TYPE(services::FacilityPublishResult, system_type_ids::facility_publish_result);
MV_REGISTER_SYSTEM_TYPE(services::FacilityStatusRequest, system_type_ids::facility_status_request);
MV_REGISTER_SYSTEM_TYPE(services::FacilityStatusResult, system_type_ids::facility_status_result);
MV_REGISTER_SYSTEM_TYPE(services::FacilityWithdrawRequest, system_type_ids::facility_withdraw_request);
MV_REGISTER_SYSTEM_TYPE(services::FacilityWithdrawResult, system_type_ids::facility_withdraw_result);
MV_REGISTER_SYSTEM_TYPE(services::FacilityReadRequest, system_type_ids::facility_read_request);
MV_REGISTER_SYSTEM_TYPE(services::FacilityReadResult, system_type_ids::facility_read_result);
MV_REGISTER_ERASED_OWNER_PAYLOAD(services::FacilityPublishRequest);
