
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    peer_operations.hpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    05 Dec 26
//
//  Eight operations per direction with correlated terminal settlement.

#pragma once

#include "framework/module/module_execution.hpp"
#include "debug/macros.hpp"
#include "framework/threading/messages/message_helpers.hpp"
#include "tests/rendering_workers/peer_messages.hpp"
#include "rendering/runtime/worker_link.hpp"

namespace render_worker_tests
{

static_assert(sizeof(PeerWorkRequest) == 4u);
static_assert(sizeof(PeerWorkResult) == 8u);
static_assert(threading::CErasedPodMsg::is_payload_compatible_with<PeerWorkRequest>());
static_assert(threading::CErasedPodMsg::is_payload_compatible_with<PeerWorkResult>());

class CPeerOperations : public rendering::SPodPeerLifetime
{
public:
    [[nodiscard]] bool request(const std::uint32_t value) noexcept
    {
        if (m_closed || (m_next > INT32_MAX))
        {
            return false;
        }
        for (SRecord& row : m_outgoing)
        {
            if (row.slot >= 0) continue;
            row.slot = static_cast<std::int32_t>(m_next++);
            row.value = value;
            return true;
        }
        return false;
    }
    void close() noexcept
    {
        m_closed = true;
        for (SRecord& row : m_outgoing)
        {
            if (!row.published) row = {};
        }
    }
    void lost(const rendering::SWorkerLink&) noexcept
    {
        close();
        for (SRecord& row : m_outgoing)
        {
            if (row.slot >= 0) ++m_failed;
            row = {};
        }
        for (SRecord& row : m_incoming) row = {};
    }
    bool pending() const noexcept
    {
        for (const SRecord& row : m_outgoing)
        {
            if (row.slot >= 0) return true;
        }
        for (const SRecord& row : m_incoming)
        {
            if (row.slot >= 0) return true;
        }
        return false;
    }
    bool receive(const threading::CErasedPodMsg& pod, const bool peer_closed) noexcept
    {
        const std::int32_t slot = pod.query_async_slot();
        if (slot < 0) return false;
        PeerWorkResult result;
        if (pod.copy_payload_to(result))
        {
            if (result.status > EWorkStatus::failed)
            {
                return false;
            }
            for (SRecord& row : m_outgoing)
            {
                if (row.slot != slot) continue;
                if (!row.published || (row.value != result.value))
                {
                    return false;
                }
                if (result.status == EWorkStatus::failed) ++m_failed;
                if (result.status == EWorkStatus::cancelled) ++m_cancelled;
                ++m_results;
                row = {};
                return true;
            }
            return false;
        }
        PeerWorkRequest request;
        if (peer_closed || (slot != m_expected) || !pod.copy_payload_to(request))
        {
            return false;
        }
        for (SRecord& row : m_incoming)
        {
            if (row.slot >= 0) continue;
            row.slot = slot;
            row.value = request.value;
            ++m_expected;
            return true;
        }
        return false;
    }
    bool publish(const modules::CCommunication& communication, const connections::SToken token, const bool finish) noexcept
    {
        const modules::SDestination destination{ modules::SDestination::EKind::connection, {}, token };
        for (SRecord& row : m_incoming)
        {
            if ((row.slot < 0) || (!finish && !m_closed && !row.terminal))
            {
                continue;
            }
            if (!row.terminal)
            {
                row.status = finish ? EWorkStatus::success : EWorkStatus::cancelled;
                row.terminal = true;
            }
            const auto status = communication.submit(destination, threading::make_pod_message(row.slot,
                PeerWorkResult{ row.value, row.status }));
            if (status == modules::ESubmission::busy)
            {
                blocked(token, row.slot);
                return true;
            }
            m_blocked = false;
            if (modules::accepted(status)) row = {};
            if (status != modules::ESubmission::accepted)
            {
                return false;
            }
        }
        // Vacated array slots can be reused out of order. Publish correlations
        // in their original admission order even when earlier output was busy.
        for (;;)
        {
            SRecord* next = nullptr;
            for (SRecord& row : m_outgoing)
            {
                if (!row.published && (row.slot >= 0) && (!next || (row.slot < next->slot))) next = &row;
            }
            if (!next) return true;
            const auto status = communication.submit(destination, threading::make_pod_message(next->slot, PeerWorkRequest{ next->value }));
            if (status == modules::ESubmission::busy)
            {
                blocked(token, next->slot);
                return true;
            }
            m_blocked = false;
            next->published = modules::accepted(status);
            if (status != modules::ESubmission::accepted)
            {
                return false;
            }
        }
    }
    std::uint32_t results() const noexcept { return m_results; }
    std::uint32_t failures() const noexcept { return m_failed; }
    std::uint32_t cancellations() const noexcept { return m_cancelled; }

private:
    struct SRecord
    {
        std::int32_t slot{ -1 };
        std::uint32_t value{};
        EWorkStatus status{};
        bool published{}, terminal{};
    };
    void blocked(const connections::SToken token, const std::int32_t correlation) noexcept
    {
        if (m_blocked) return;
        m_blocked = true;
        std::int32_t oldest = INT32_MAX;
        unsigned incoming = 0u, outgoing = 0u;
        for (const SRecord& row : m_outgoing)
        {
            if (row.slot < 0) continue;
            ++outgoing;
            if (row.slot < oldest) oldest = row.slot;
        }
        for (const SRecord& row : m_incoming)
        {
            if (row.slot >= 0) ++incoming;
        }
        MV_LOG(info, "Worker fixture capacity token {} blocked slot {} incoming {} outgoing {} oldest outgoing {}",
            token.value, correlation, incoming, outgoing, (outgoing ? oldest : -1));
    }
    SRecord m_outgoing[8], m_incoming[8];
    std::int64_t m_next{}, m_expected{};
    std::uint32_t m_results{}, m_failed{}, m_cancelled{};
    bool m_closed{}, m_blocked{};
};

}   //  namespace render_worker_tests
