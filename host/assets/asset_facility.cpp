
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    asset_facility.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    02 Dec 26
//
//  Independent leases on immutable Host backing and acquisition-owned facility descriptors.

#include "assets/asset_service.hpp"

namespace host
{

services::EServiceStatus CAssetService::retain_facility_source(const SClientRecord& publisher,
    const CAssetAcquisitionId source, SFacilityBacking& candidate) const noexcept
{
    using services::EServiceStatus;
    if (!source) return EServiceStatus::invalid_request;
    const SAcquisition* const acquisition = m_acquisitions.get_object(source);
    if (!acquisition) return EServiceStatus::stale;
    if (acquisition->client != &publisher)
    {
        return EServiceStatus::foreign;
    }
    const CAssetRecord* const record = m_assets.resolve(acquisition->source);
    const SchemaOutputAsset* const asset = record ? record->payload<SchemaOutputAsset>() : nullptr;
    if (!asset || (asset->descriptor->kind != candidate.descriptor.kind) ||
        !asset->descriptor->bytes.is_ready() || (asset->descriptor->bytes.size() > schema::SDataOperationLimits{}.result_bytes) ||
        !acquisition->backing.state() || (acquisition->backing.state() != record->backing()))
    {
        return EServiceStatus::unsuitable_asset;
    }
    // Clone the producer's live backing lease independently of source admission.
    if (!candidate.lease.acquire(*acquisition->backing.state(), EAssetBackingRole::acquisition))
    {
        return EServiceStatus::busy;
    }
    candidate.descriptor.bytes = asset->descriptor->bytes;
    return EServiceStatus::success;
}

services::EServiceStatus CAssetService::reserve_snapshot(std::int32_t& slot) noexcept
{
    for (std::int32_t index = 0; index < 256; ++index)
    {
        SSnapshot& snapshot = m_snapshots[index];
        if (snapshot.identity) continue;
        if (!m_next_acquisition)
        {
            return services::EServiceStatus::allocation_failed;
        }
        snapshot.identity = CAssetAcquisitionId{ m_next_acquisition++ };
        slot = index;
        return services::EServiceStatus::success;
    }
    return services::EServiceStatus::busy;
}

bool CAssetService::bind_snapshot(const std::int32_t slot, const SFacilityBacking& backing,
    services::SFacilityGrant& grant) noexcept
{
    SSnapshot& snapshot = m_snapshots[slot];
    if (!snapshot.backing.lease.acquire(*backing.lease.state(), EAssetBackingRole::acquisition))
    {
        return false;
    }
    snapshot.backing.descriptor = backing.descriptor;
    grant = { snapshot.identity, &snapshot.backing.descriptor };
    return true;
}

void CAssetService::settle_snapshot(std::int32_t& slot, SClientRecord* const exposed_to) noexcept
{
    if (slot < 0) return;
    if (exposed_to)
    {
        m_snapshots[slot].reader = exposed_to;
        m_snapshots[slot].reply_ordinal = exposed_to->pending_replies->issued();
    }
    else
    {
        m_snapshots[slot] = {};
    }
    slot = -1;
}

}   //  namespace host
