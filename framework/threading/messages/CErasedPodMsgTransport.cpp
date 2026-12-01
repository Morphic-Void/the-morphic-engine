
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    CErasedPodMsgTransport.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    15 Aug 26

#include "foundation/system/erased_transport_admission.hpp"
#include "framework/threading/messages/CErasedMessageTransports.hpp"

namespace threading::transports
{

SEndpointPost CErasedPodMsgTransport::post(const threading::CErasedPodMsg& msg) noexcept
{
    const erased_transport_admission::SDecision decision =
        erased_transport_admission::classify(msg.query_message_type_id(), m_destination_module_id);
    if (!decision.is_admitted())
    {
        erased_transport_admission::report_rejection(decision, erased_transport_admission::EIdentityRole::pod_message);
        return { EEndpointPost::invalid };
    }
    if (!m_transport.is_ready() || !m_transport.posting_is_valid())
    {
        return { EEndpointPost::transport_failed };
    }
    return { m_transport.post(msg) ? EEndpointPost::queued : EEndpointPost::busy };
}

}   //  namespace threading::transports
