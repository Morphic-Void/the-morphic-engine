
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    rendering_fixture.hpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    08 Dec 26
//
//  Existing module-test conversation used by the availability/input fixture.

#pragma once

#include "framework/communications/module_tests.hpp"
#include "framework/module/module_execution.hpp"
#include "framework/threading/messages/message_helpers.hpp"

namespace input_host
{

class CRenderingFixture final
{
public:
    explicit CRenderingFixture(const modules::SExecutionContext& context) noexcept
        : m_communication{ *context.communication }, m_address{ context.address }, m_endpoint{ context.endpoint } {}
    void begin() noexcept { m_active = true; }
    void close() noexcept { m_closed = true; }
    bool pending() const noexcept { return m_active && (!m_retired || m_offer.value); }
    bool submitted() const noexcept { return m_test_sent; }
    bool complete() const noexcept { return m_result && m_retired; }
    bool failed() const noexcept { return m_failed; }

    bool handle(const modules::SInvocation& invocation) noexcept
    {
        const modules::SExecutionNotification& event = invocation.notification;
        if (!m_active) return false;
        switch (invocation.event)
        {
            case modules::EExecutionEvent::participation:
            {
                m_participated = m_participate_sent && !m_participated && (event.correlation == k_slot) &&
                    ((event.connection_status == connections::EStatus::success) ||
                    (m_closed && (event.connection_status == connections::EStatus::closing)));
                m_failed |= !m_participated;
                return true;
            }
            case modules::EExecutionEvent::connection_offered:
            {
                if (m_token.value || m_offer.value || !event.connection.value || event.bulk.is_bulk() || (event.connection_version != 1u) ||
                    (event.pod_admission != connections::EPodAdmission::registered_system) || (event.peer != peer()) ||
                    !event.first.value || (event.first.value == m_endpoint.value) || event.second.value)
                {
                    m_failed = true;
                }
                else
                {
                    m_token = m_offer = event.connection;
                    m_peer_endpoint = event.first;
                }
                return true;
            }
            case modules::EExecutionEvent::connection_available:
            {
                if (m_available || !m_token.value || (m_token.value != event.connection.value) || (event.peer != peer()) || event.bulk.is_bulk() ||
                    (event.connection_version != 1u) || (event.pod_admission != connections::EPodAdmission::registered_system) ||
                    (event.first.value != m_peer_endpoint.value) || event.second.value)
                {
                    m_failed = true;
                }
                else
                {
                    m_available = true;
                }
                return true;
            }
            case modules::EExecutionEvent::connection_result:
            {
                if (m_closed && m_connect_sent && (event.correlation == k_slot) && !event.connection.value &&
                    (event.connection_status != connections::EStatus::success))
                {
                    m_retired = true;
                    return true;
                }
                m_connected = m_connect_sent && (event.correlation == k_slot) && (event.connection_status == connections::EStatus::success) &&
                    m_available && m_token.value && (event.connection.value == m_token.value);
                m_failed |= !m_connected;
                return true;
            }
            case modules::EExecutionEvent::connection_closing:
            {
                if (!matches(event) || m_closing)
                {
                    m_failed = true;
                    return true;
                }
                m_closing = true;
                m_failed |= !m_closed && !m_result;
                return true;
            }
            case modules::EExecutionEvent::connection_retired:
            {
                if (!m_quiesced || !matches(event))
                {
                    m_failed = true;
                    return true;
                }
                m_token = {};
                m_retired = true;
                return true;
            }
            case modules::EExecutionEvent::message:
            {
                const connections::SSource& source = invocation.source;
                if (source.is_host()) return false;
                modules::RunTestsResult result;
                if (!invocation.message || !m_test_sent || m_result || (!m_closed && m_closing) || (source.address != peer()) ||
                    (source.endpoint.value != m_peer_endpoint.value) || (source.connection.value != m_token.value) ||
                    (invocation.message->query_async_slot() != k_slot) || !invocation.message->copy_payload_to(result) ||
                    (result.module != module_ids::rendering) || (!m_closed && ((result.status != modules::ETestRunStatus::success) ||
                        (result.passed != 1u) || result.failed || result.skipped)))
                {
                    m_failed = true;
                }
                m_result = true;
                return true;
            }
            default:
            {
                return false;
            }
        }
    }

    void advance(bool& runnable) noexcept
    {
        if (!m_active || m_retired)
        {
            return;
        }
        if (m_closed && !m_connect_sent && !m_token.value && !m_offer.value && (!m_participate_sent || m_participated))
        {
            m_retired = true;
            return;
        }
        modules::SExecutionIntent intent;
        bool* published{};
        if (m_offer.value)
        {
            intent.kind = modules::SExecutionIntent::EKind::consent;
            intent.connection = m_offer;
            intent.decision = m_closed ? connections::EStatus::rejected : connections::EStatus::success;
        }
        else if (m_closing && !m_quiesced)
        {
            intent.kind = modules::SExecutionIntent::EKind::connection_quiescent;
            intent.connection = m_token;
            published = &m_quiesced;
        }
        else if ((m_result || m_closed) && m_token.value && !m_close_sent)
        {
            intent.kind = modules::SExecutionIntent::EKind::close_connection;
            intent.connection = m_token;
            published = &m_close_sent;
        }
        else if (!m_participate_sent)
        {
            intent.kind = modules::SExecutionIntent::EKind::participate;
            intent.correlation = k_slot;
            published = &m_participate_sent;
        }
        else if (m_participated && !m_connect_sent && !m_closed)
        {
            intent.kind = modules::SExecutionIntent::EKind::connect;
            intent.first = m_address;
            intent.second = peer();
            intent.correlation = k_slot;
            published = &m_connect_sent;
        }
        else if (m_connected && !m_test_sent && !m_closed)
        {
            const modules::ESubmission sent = m_communication.submit({ modules::SDestination::EKind::connection, {}, m_token },
                threading::make_pod_message(k_slot, modules::RunTestsRequest{ module_ids::rendering }));
            m_test_sent = modules::accepted(sent);
            m_failed |= (sent != modules::ESubmission::accepted) && (sent != modules::ESubmission::busy);
            runnable |= modules::accepted(sent) || (sent == modules::ESubmission::busy);
            return;
        }
        else
        {
            if (m_closed && !m_token.value && !m_connect_sent)
            {
                m_retired = true;
            }
            return;
        }
        const modules::ESubmission sent = m_communication.submit(intent);
        if (modules::accepted(sent))
        {
            if (published) *published = true;
            else m_offer = {};
        }
        m_failed |= (sent != modules::ESubmission::accepted) && (sent != modules::ESubmission::busy);
        runnable |= modules::accepted(sent) || (sent == modules::ESubmission::busy);
    }

private:
    bool matches(const modules::SExecutionNotification& event) const noexcept
    {
        return m_token.value && (event.connection.value == m_token.value) && (event.peer == peer()) &&
            (event.first.value == m_peer_endpoint.value) && !event.second.value && !event.bulk.is_bulk() &&
            (event.connection_version == 1u) && (event.pod_admission == connections::EPodAdmission::registered_system);
    }
    static system_ids::id_type peer() noexcept { return modules::test_connections::address(module_ids::rendering); }
    static constexpr std::int32_t k_slot = 91;
    const modules::CCommunication m_communication;
    const system_ids::id_type m_address;
    const services::SClientToken m_endpoint;
    services::SClientToken m_peer_endpoint;
    connections::SToken m_token, m_offer;
    bool m_active{}, m_participate_sent{}, m_participated{}, m_connect_sent{}, m_available{}, m_connected{}, m_test_sent{},
        m_result{}, m_close_sent{}, m_closed{}, m_closing{}, m_quiesced{}, m_retired{}, m_failed{};
};

}   //  namespace input_host
