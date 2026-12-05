
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    facility_execution.hpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    02 Dec 26
//
//  Real serviced facility publication and consumer observations across source disposal and unload.

#pragma once

#include "framework/services/facility_messages.hpp"
#include "framework/assets/schema_messages.hpp"
#include "framework/services/provider_messages.hpp"
#include "framework/module/module_execution.hpp"
#include "framework/threading/messages/message_helpers.hpp"
#include "data_model/document_parser.hpp"
#include "debug/macros.hpp"
#include <algorithm>
#include <cstring>
#include "platform/filesystem/file.hpp"
#include "platform/threading/wait_deadline.hpp"
#include "platform/threading/processor_relax.hpp"

namespace pump_tests
{

inline constexpr services::SServiceContract k_fixture_facility{ 17u, 1u };

// Both real endpoints drive one pending submission through their authenticated facade.
class CFacilityOutbox
{
public:
    template<typename T>
    void pod(const std::int32_t slot, const T& value) noexcept
    {
        m_pod = threading::make_pod_message(slot, value);
        m_pending = true;
    }
    template<typename T>
    T* owner(const std::int32_t slot) noexcept
    {
        m_owner = threading::make_owner_message<T>(slot);
        m_pending = m_owning = true;
        return m_owner.owner().payload<T>();
    }
    bool send(const modules::CCommunication& communication, bool& runnable) noexcept
    {
        if (!m_pending) return true;
        const modules::ESubmission result = m_owning ? communication.submit({}, std::move(m_owner)) : communication.submit({}, m_pod);
        if (result == modules::ESubmission::busy)
        {
            runnable = true;
            return true;
        }
        if (!modules::accepted(result)) return false;
        m_pending = m_owning = false;
        return true;
    }

private:
    threading::CErasedPodMsg m_pod;
    threading::CErasedOwnerMsg m_owner;
    bool m_pending{}, m_owning{};
};

class CFacilityWorkerFixture
{
public:
    explicit CFacilityWorkerFixture(const modules::CCommunication& communication) noexcept : m_communication{ communication } {}
    bool handle(const modules::SInvocation& invocation, modules::SExecutionProgress& progress) noexcept
    {
        using modules::EExecutionEvent;
        if (invocation.event == EExecutionEvent::start)
        {
            open_before_ready(201);
        }
        if (invocation.event == EExecutionEvent::stop)
        {
            m_stop = true;
        }
        if ((invocation.event == EExecutionEvent::message) &&
            (!invocation.source.is_host() || !receive(*invocation.message)))
        {
            MV_LOG(error, "Facility worker unexpected result slot {}", invocation.message->query_async_slot());
            return false;
        }
        bool runnable{};
        if (!m_out.send(m_communication, runnable))
        {
            return false;
        }
        progress = {};
        progress.ready = m_ready;
        progress.work_pending = runnable;
        progress.work_complete = m_stop && !m_source && !m_asset && !m_operation;
        return true;
    }

private:
    void open_before_ready(const std::int32_t slot) noexcept
    {
        m_out.pod(slot, services::OpenServiceRequest{ module_ids::rendering, k_fixture_facility.number, 1u, { 1u } });
    }
    void register_service(const std::int32_t slot, const services::SServiceContract contract) noexcept
    {
        services::FacilityRegisterRequest request;
        request.request = { static_cast<std::uint64_t>(slot) };
        request.contract = contract;
        request.kind = schema::ESchemaOutput::schema_document;
        m_out.pod(slot, request);
    }
    bool receive(const threading::CErasedPodMsg& message) noexcept
    {
        using namespace services;
        const std::int32_t slot = message.query_async_slot();
        OpenServiceResult opened;
        if (message.copy_payload_to(opened))
        {
            if ((opened.status != EServiceStatus::unavailable) || opened.route.value)
            {
                return false;
            }
            if (slot == 201)
            {
                register_service(202, { 1u, 1u });
            }
            else if (slot == 205)
            {
                m_ready = true;
            }
            else
            {
                return false;
            }
            return true;
        }
        FacilityRegisterResult registered;
        if (message.copy_payload_to(registered))
        {
            if (!registered.layout.matches<FacilityRegisterResult>() || (registered.request.value != static_cast<std::uint64_t>(slot)))
            {
                return false;
            }
            if ((slot == 202) && (registered.status == EServiceStatus::unsupported))
            {
                register_service(203, k_fixture_facility);
            }
            else if ((slot == 203) && (registered.status == EServiceStatus::success) && registered.registration.value)
            {
                m_registration = registered.registration;
                register_service(204, k_fixture_facility);
            }
            else if ((slot == 204) && (registered.status == EServiceStatus::occupied))
            {
                open_before_ready(205);
            }
            else
            {
                return false;
            }
            return true;
        }
        FacilityActivated activated;
        if (message.copy_payload_to(activated))
        {
            if (!m_ready || m_active || (activated.registration.value != m_registration.value))
            {
                return false;
            }
            m_active = true;
            MV_LOG(info, "Facility worker activated after both readiness gates");
            return true;
        }
        ServiceCommand command;
        if (message.copy_payload_to(command))
        {
            if (!command.descriptor || !command.operation || m_operation ||
                (command.descriptor->contract.number != k_fixture_facility.number) ||
                (command.descriptor->command.flags != k_snapshot_on_success) ||
                (command.descriptor->command.opcode < 1u) || (command.descriptor->command.opcode > 3u))
            {
                return false;
            }
            m_operation = command.operation;
            m_command = command.descriptor->command;
            if (m_command.opcode == 2u)
            {
                // Expose the pre-admission barrier to the independent consumer.
                status(20u);
                return true;
            }
            SchemaProcessRequest* const request = m_out.owner<SchemaProcessRequest>(206);
            if (!request) return false;
            request->request_id = { m_revision + 1u };
            request->output_kind = schema::ESchemaOutput::schema_document;
            request->input_count = 1u;
            request->inputs.slots[0].kind = ESchemaInput::owned_document;
            const char* const document = m_revision ? R"({"types":{"structures":{"Second":{"members":[]}}}})" :
                R"({"types":{"structures":{"First":{"members":[]}}}})";
            return document_parser::parse(CByteConstView{ reinterpret_cast<const std::uint8_t*>(document), std::strlen(document) },
                request->inputs.slots[0].document).accepted();
        }
        ServiceRequestCancelled cancelled;
        if (message.copy_payload_to(cancelled))
        {
            if ((cancelled.route.value != m_command.route.value) || (cancelled.request.value != m_command.request.value))
            {
                return false;
            }
            if (m_command.opcode == 2u)
            {
                if (m_source || m_asset)
                {
                    return false;
                }
                m_out.pod(211, CompleteServiceRequest{ { m_command.route, m_command.request, m_command.opcode,
                    EServiceNotice::completed, EServiceStatus::cancelled } });
                return true;
            }
            return (m_command.opcode == 3u) && m_source && publish();
        }
        ProviderOperationResult completed;
        if (message.copy_payload_to(completed))
        {
            if ((slot != 211) || (completed.status != EServiceStatus::success))
            {
                return false;
            }
            m_operation = 0u;
            status(21u);
            return true;
        }
        if (message.is_payload_a<SchemaProcessAccepted>())
        {
            return true;
        }
        SchemaProcessResult schema;
        if (message.copy_payload_to(schema))
        {
            if ((schema.status != ESchemaProcessStatus::success) || !schema.success.acquisition || !schema.success.asset)
            {
                return false;
            }
            m_source = schema.success.acquisition;
            m_asset = schema.success.asset;
            if (m_command.opcode == 3u)
            {
                // Master work has completed conditioning and owns a live acquisition.
                status(30u);
                return true;
            }
            return publish();
        }
        FacilityPublishResult published;
        if (message.copy_payload_to(published))
        {
            const EFacilityCompletion expected_completion = (m_command.opcode == 3u) ?
                EFacilityCompletion::abandoned : EFacilityCompletion::committed;
            if (!published.layout.matches<FacilityPublishResult>() || (published.request.value != m_request) ||
                (published.status != EServiceStatus::success) || (published.revision != (m_revision + 1u)) ||
                (published.completion != expected_completion) || (published.registration.value != m_registration.value))
            {
                return false;
            }
            if (published.revision == 1u)
            {
                // Private to this subprocess. A file lets the paused consumer observe
                // Host commitment without draining its full ring or borrowing module memory.
                constexpr std::uint8_t marker[]{ 1u };
                if (!platform::filesystem::saveFile("facility-committed", CByteConstView{ marker, sizeof(marker) }))
                {
                    return false;
                }
            }
            m_revision = published.revision;
            m_operation = 0u;
            m_out.pod(208, AssetReleaseRequest{ m_source });
            return true;
        }
        AssetReleaseResult released;
        if (message.copy_payload_to(released))
        {
            if ((released.status != EAssetStatus::success) || (released.acquisition != m_source))
            {
                return false;
            }
            m_source = {};
            m_out.pod(209, AssetDisposeRequest{ m_asset });
            return true;
        }
        AssetDisposeResult disposed;
        if (message.copy_payload_to(disposed))
        {
            if ((disposed.status != EAssetStatus::success) || (disposed.asset != m_asset))
            {
                return false;
            }
            m_asset = {};
            status(99u);
            return true;
        }
        FacilityStatusResult updated;
        return message.copy_payload_to(updated) && (updated.status == EServiceStatus::success) &&
            (updated.revision == m_revision) && (updated.request.value == m_request);
    }

    bool publish() noexcept
    {
        services::FacilityPublishRequest* const request = m_out.owner<services::FacilityPublishRequest>(207);
        if (!request) return false;
        request->registration = m_registration;
        request->request = { ++m_request };
        request->source = m_source;
        request->expected_revision = m_revision;
        request->operation = m_operation;
        request->status = { 1u, { static_cast<std::uint8_t>(m_revision + 1u) } };
        return true;
    }
    void status(const std::uint8_t marker) noexcept
    {
        services::FacilityStatusRequest update;
        update.request = { ++m_request };
        update.registration = m_registration;
        update.expected_revision = m_revision;
        update.status = { 2u, { static_cast<std::uint8_t>(m_revision), marker } };
        m_out.pod(210, update);
    }

    services::ServiceRequest m_command;
    modules::CCommunication m_communication;
    CFacilityOutbox m_out;
    services::SFacilityRegistration m_registration;
    CAssetAcquisitionId m_source;
    CAssetId m_asset;
    std::uint64_t m_revision{}, m_operation{}, m_request{ 210u };
    bool m_ready{}, m_active{}, m_stop{};
};

class CFacilityConsumerFixture
{
public:
    void start() noexcept
    {
        m_out.pod(220, services::OpenServiceRequest{ module_ids::rendering, k_fixture_facility.number, 1u, { 1u } });
    }
    bool send(const modules::CCommunication& communication, bool& runnable) noexcept
    {
        if (m_pressure_pending)
        {
            m_pressure_pending = false;
            return blocked_completion(communication);
        }
        return m_out.send(communication, runnable);
    }
    bool ready_to_unload() const noexcept { return m_route_closed; }
    bool finished() const noexcept { return m_releases == 4u; }
    bool after_unload() noexcept
    {
        if (!verify()) return false;
        MV_LOG(info, "Facility consumer verified independent bytes and descriptors after provider unload");
        release();
        return true;
    }
    bool receive(const threading::CErasedPodMsg& message) noexcept
    {
        using namespace services;
        const std::int32_t slot = message.query_async_slot();
        if (slot == 225)
        {
            FacilityReadResult filler;
            ++m_fill_drained;
            return (m_fill_drained <= k_fill_count) && message.copy_payload_to(filler) &&
                (filler.request.value == (m_fill_first + m_fill_drained - 1u)) && (filler.status == EServiceStatus::success) &&
                (filler.mode == EFacilityRead::status_only) && !filler.observation.revision;
        }
        if (slot == 220)
        {
            OpenServiceResult result;
            if (!message.copy_payload_to(result) || (result.status != EServiceStatus::success))
            {
                return false;
            }
            m_route = result.route;
            m_provider = result.provider;
            read(EFacilityRead::current_data);
            return true;
        }
        ServiceReply reply;
        if (message.copy_payload_to(reply))
        {
            if (slot == 226)
            {
                if (m_route_closed || (reply.route.value != m_route.value) || (reply.request.value != m_request) ||
                    (reply.notice != EServiceNotice::completed) || (reply.status != EServiceStatus::success))
                {
                    return false;
                }
                m_route_closed = true;
                return true;
            }
            if ((reply.route.value != m_route.value) || (reply.request.value != m_routed_request) || (reply.opcode != m_opcode))
            {
                return false;
            }
            if (reply.notice == EServiceNotice::acknowledged)
            {
                if (m_ack || (reply.status != EServiceStatus::success))
                {
                    return false;
                }
                m_ack = true;
                if (m_opcode != 1u)
                {
                    read(EFacilityRead::status_only);
                }
                return true;
            }
            if (m_opcode != 1u)
            {
                if (!m_cancel_sent || !m_ack || m_cancelled || (reply.notice != EServiceNotice::completed) ||
                    (reply.status != EServiceStatus::cancelled) || reply.payload_size)
                {
                    return false;
                }
                m_cancelled = true;
                read(EFacilityRead::status_only);
                return true;
            }
            if ((reply.status != EServiceStatus::success) || !m_ack || (reply.notice != EServiceNotice::completed) ||
                (reply.payload_size != sizeof(SFacilityGrant)) || (m_revision >= 2u))
            {
                return false;
            }
            if (!m_revision)
            {
                if (m_fill_drained != k_fill_count)
                {
                    return false;
                }
                MV_LOG(info, "Facility consumer drained the committed success after cancellation under full output");
            }
            SFacilityGrant& grant = m_deliveries[m_revision];
            std::memcpy(&grant, reply.payload, sizeof(grant));
            ++m_revision;
            if (!check(grant, m_revision, 1u))
            {
                return false;
            }
            read(EFacilityRead::status_only);
            return true;
        }
        FacilityReadResult result;
        if (message.copy_payload_to(result))
        {
            if (!result.layout.matches<FacilityReadResult>() || (result.request.value != m_request) || !result.available)
            {
                return false;
            }
            if ((m_opcode != 1u) && (result.mode == EFacilityRead::status_only))
            {
                if ((result.status != EServiceStatus::success) || !m_ack)
                {
                    return false;
                }
                const auto& observed = result.observation;
                const unsigned marker = (observed.status.count == 2u) ? observed.status.bytes[1] : 0u;
                if (!m_cancel_sent && (marker == ((m_opcode == 2u) ? 20u : 30u)))
                {
                    m_cancel_sent = true;
                    m_out.pod(224, CancelServiceRequest{ m_route, { m_routed_request } });
                }
                else if (m_cancelled && (m_opcode == 2u) && (observed.revision == 0u) && (marker == 21u))
                {
                    MV_LOG(info, "Facility consumer cancelled before master admission");
                    m_pressure_pending = true;
                }
                else if (m_cancelled && (m_opcode == 3u) && (observed.revision == 3u) && (marker == 99u))
                {
                    MV_LOG(info, "Facility consumer cancelled after master admission and observed later publication");
                    m_out.pod(226, CloseServiceRequest{ m_route, { ++m_request } });
                }
                else
                {
                    read(EFacilityRead::status_only);
                }
                return true;
            }
            if (!m_revision)
            {
                if ((result.status != EServiceStatus::not_ready) || (result.mode != EFacilityRead::current_data))
                {
                    return false;
                }
                refresh(2u);
                return true;
            }
            if (result.status != EServiceStatus::success)
            {
                return false;
            }
            if (result.mode == EFacilityRead::status_only)
            {
                if ((result.observation.revision != m_revision) || (result.observation.status.bytes[0] != m_revision))
                {
                    return false;
                }
                read((result.observation.status.count == 2u) ? EFacilityRead::current_data : EFacilityRead::status_only);
                return true;
            }
            m_reads[m_revision - 1u] = result.grant;
            if (!check(result.grant, m_revision, 2u) || (result.grant.descriptor->status.bytes[1] != 99u))
            {
                return false;
            }
            refresh((m_revision == 1u) ? 1u : 3u);
            return true;
        }
        AssetReleaseResult released;
        if (!message.copy_payload_to(released) || (released.status != EAssetStatus::success) ||
            (released.acquisition != held().acquisition))
        {
            return false;
        }
        ++m_releases;
        if (!finished()) release();
        return true;
    }

private:
    // The real module rings hold 1,024 records. One extra reply also occupies
    // retained output. The serviced consumer does not return to its receive loop
    // between posting the fillers and establishing that Host consumed cancellation.
    static constexpr std::uint32_t k_fill_count = 1025u;
    static bool running(const platform::threading::CWaitDeadline& deadline) noexcept
    {
        std::uint64_t remaining{};
        return (deadline.remaining_nanoseconds(remaining).code == platform::threading::EWaitError::none) && remaining;
    }
    template<typename T>
    static bool send_until(const modules::CCommunication& communication, const platform::threading::CWaitDeadline& deadline,
        const std::int32_t slot, const T& record) noexcept
    {
        const threading::CErasedPodMsg message = threading::make_pod_message(slot, record);
        for (;;)
        {
            const modules::ESubmission sent = communication.submit({}, message);
            if (sent == modules::ESubmission::accepted)
            {
                return true;
            }
            if ((sent != modules::ESubmission::busy) || !running(deadline))
            {
                return false;
            }
            platform::threading::processor_relax();
        }
    }
    bool blocked_completion(const modules::CCommunication& communication) noexcept
    {
        using namespace services;
        platform::threading::CWaitDeadline deadline;
        if (deadline.set_after_milliseconds(8000u).code != platform::threading::EWaitError::none)
        {
            return false;
        }
        m_fill_first = m_request + 1u;
        for (std::uint32_t i = 0u; i < k_fill_count; ++i)
        {
            const FacilityReadRequest filler{ { ++m_request }, m_route, EFacilityRead::status_only };
            if (!send_until(communication, deadline, 225, filler))
            {
                return false;
            }
        }
        m_opcode = 1u;
        m_ack = m_cancelled = m_cancel_sent = false;
        m_routed_request = ++m_request;
        const ServiceRequest command{ m_route, { m_routed_request }, m_opcode, k_snapshot_on_success };
        if (!send_until(communication, deadline, 222, command))
        {
            return false;
        }
        std::size_t marker_size{};
        while (!platform::filesystem::queryFileSize("facility-committed", marker_size) || (marker_size != 1u))
        {
            if (!running(deadline)) return false;
            platform::threading::processor_relax();
        }
        if (!send_until(communication, deadline, -1, CancelServiceRequest{ m_route, { m_routed_request } }))
        {
            return false;
        }
        // A ring plus one following zero-reply records cannot be accepted
        // until the earlier cancellation leaves both ingress and its single head.
        for (std::uint32_t i = 0u; i <= k_fill_count; ++i)
        {
            if (!send_until(communication, deadline, -1, CancelServiceRequest{}))
            {
                return false;
            }
        }
        return true;
    }
    bool check(const services::SFacilityGrant& grant, const std::uint64_t revision, const std::uint8_t status_size) const noexcept
    {
        const services::SFacilitySnapshotV1* const snapshot = grant.descriptor;
        return grant.acquisition && snapshot && (snapshot->size == sizeof(*snapshot)) && (snapshot->version == 1u) &&
            (snapshot->provider.value == m_provider.value) && (snapshot->kind == schema::ESchemaOutput::schema_document) &&
            (snapshot->revision == revision) && (snapshot->status.count == status_size) &&
            (snapshot->status.bytes[0] == revision) && snapshot->bytes.is_ready();
    }
    bool verify() const noexcept
    {
        for (std::uint32_t i = 0u; i < 2u; ++i)
        {
            if (!check(m_deliveries[i], (i + 1u), 1u) || !check(m_reads[i], (i + 1u), 2u) ||
                (m_deliveries[i].acquisition == m_reads[i].acquisition) ||
                (m_deliveries[i].descriptor->bytes.data() != m_reads[i].descriptor->bytes.data()))
            {
                return false;
            }
            const CByteConstView& bytes = m_reads[i].descriptor->bytes;
            const char* const name = i ? "Second" : "First";
            if (std::search(bytes.data(), (bytes.data() + bytes.size()), name, (name + std::strlen(name))) == (bytes.data() + bytes.size()))
            {
                return false;
            }
        }
        return true;
    }
    void read(const services::EFacilityRead mode) noexcept
    {
        m_out.pod(221, services::FacilityReadRequest{ { ++m_request }, m_route, mode });
    }
    void refresh(const std::uint16_t opcode) noexcept
    {
        m_opcode = opcode;
        m_ack = m_cancel_sent = m_cancelled = false;
        services::ServiceRequest request;
        request.route = m_route;
        request.request = { ++m_request };
        m_routed_request = request.request.value;
        request.opcode = opcode;
        request.flags = services::k_snapshot_on_success;
        m_out.pod(222, request);
    }
    const services::SFacilityGrant& held() const noexcept
    {
        return (m_releases < 2u) ? m_deliveries[m_releases] : m_reads[m_releases - 2u];
    }
    void release() noexcept { m_out.pod(223, AssetReleaseRequest{ held().acquisition }); }

    CFacilityOutbox m_out;
    services::SServiceRoute m_route;
    modules::SModuleInstance m_provider;
    std::uint64_t m_request{ 1u };
    std::uint32_t m_revision{}, m_releases{};
    services::SFacilityGrant m_deliveries[2], m_reads[2];
    std::uint64_t m_routed_request{};
    std::uint16_t m_opcode{ 1u };
    std::uint64_t m_fill_first{};
    std::uint32_t m_fill_drained{};
    bool m_ack{}, m_cancel_sent{}, m_cancelled{}, m_route_closed{}, m_pressure_pending{};
};

}   //  namespace pump_tests
