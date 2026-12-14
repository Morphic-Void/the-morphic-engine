
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    service_router.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    02 Nov 26
//
//  Bounded provider-scoped POD operations. Host retains every accepted correlation.

#pragma once

#include "framework/services/provider_messages.hpp"
#include "host/assets/asset_service.hpp"
#include "runtime/services/service_provider.hpp"
#include "runtime/services/service_borrows.hpp"

namespace host
{

class CServiceRouter
{
public:
    void register_facility(const services::FacilityRegisterRequest& request, const std::int32_t slot,
        SClientRecord& client, const SServiceProvider* const declaration, CAssetService& assets) noexcept;
    void publish_facility(threading::CErasedOwnerMsg& message, SClientRecord& client) noexcept;
    void update_status(const services::FacilityStatusRequest& request, const std::int32_t slot, SClientRecord& client) noexcept;
    void withdraw_facility(const services::FacilityWithdrawRequest& request, const std::int32_t slot, SClientRecord& client) noexcept;
    void read_facility(const services::FacilityReadRequest& request, const std::int32_t slot, SClientRecord& client) noexcept;
    [[nodiscard]] bool reserved_withdrawal(const threading::CErasedPodMsg& message, const SClientRecord& client) const noexcept;
    [[nodiscard]] bool facility_output_ready(const SClientRecord& client) const noexcept;
    void retry_facility_output(SClientRecord& client) noexcept;

    void close_admission() noexcept { m_accepting = false; }
    void open(const services::OpenServiceRequest& request, const std::int32_t slot, SClientRecord& client, const SServiceProvider* const provider) noexcept;
    void close(const services::CloseServiceRequest& request, const std::int32_t slot, SClientRecord& client) noexcept;
    void request(const services::ServiceRequest& request, const std::int32_t slot, SClientRecord& client) noexcept;
    [[nodiscard]] services::EServiceStatus complete(const SClientRecord& provider, const services::ServiceReply& reply) noexcept;
    [[nodiscard]] services::EServiceStatus commit_resource(const SClientRecord& provider, const services::ServiceReply& reply) noexcept;
    [[nodiscard]] services::EServiceStatus prepare_borrow(SClientRecord& provider, const services::SServiceBorrowOffer& offer, services::SServiceBorrow& borrow) noexcept;
    [[nodiscard]] services::EServiceStatus begin_borrow_retirement(SClientRecord& provider, const services::SServiceBorrow borrow) noexcept;
    [[nodiscard]] services::EServiceStatus finish_borrow_retirement(SClientRecord& provider, const services::SServiceBorrow borrow) noexcept;
    void register_notification(SClientRecord& client, const services::RegisterServiceNotification& request, const std::int32_t slot) noexcept;
    [[nodiscard]] services::EServiceStatus bind_borrow_notification(SClientRecord& provider, const services::SServiceBorrow borrow,
        const services::SNotificationRegistration registration, threading::SNotificationEndpoint& endpoint) noexcept;
    void release_borrow(SClientRecord& client, const services::ReleaseServiceBorrow& request) noexcept;
    void quiesce_borrow(SClientRecord& client, const services::ServiceBorrowQuiescent& request) noexcept;
    void cancel_request(SClientRecord& client, const services::CancelServiceRequest& request) noexcept;
    [[nodiscard]] bool provider_borrows_retired(const SClientRecord& provider) const noexcept;
    void close_provider_admission(SClientRecord& provider) noexcept;
    void progress() noexcept;
    [[nodiscard]] bool output_ready(const SClientRecord& client) const noexcept;
    void retry_output(SClientRecord& client) noexcept;
    [[nodiscard]] bool borrow_output_ready(const SClientRecord& client) const noexcept { return m_borrows.output_ready(client); }
    void retry_borrow_output(SClientRecord& client) noexcept { m_borrows.retry_output(client); }
    void stop_provider(SClientRecord& provider, const bool quiescent) noexcept;
    void retire_client(SClientRecord& client) noexcept;
    [[nodiscard]] bool client_idle(const SClientRecord& client) const noexcept;
    [[nodiscard]] bool provider_has_obligations(const SClientRecord& provider) const noexcept;
    [[nodiscard]] bool provider_in_use(const SClientRecord& provider) const noexcept;
    [[nodiscard]] bool failed() const noexcept { return m_failed; }

private:
    struct SFacility
    {
        services::SFacilityRegistration token;
        services::SServiceContract contract;
        SClientRecord* worker{};
        const SServiceProvider* declaration{};
        CAssetService* assets{};
        CAssetService::SFacilityBacking current;
        std::uint64_t mutation_frontier{};
        services::SServiceRequestId withdrawal;
        std::int32_t withdrawal_slot{ -1 };
        bool activated{}, closing{}, detached{};
    };
    [[nodiscard]] SFacility* facility(const services::SFacilityRegistration token) noexcept;
    [[nodiscard]] static bool active(const SFacility& facility) noexcept;
    void retire_facility(SFacility& facility) noexcept;
    [[nodiscard]] bool facility_settled(const SFacility& facility) const noexcept;
    [[nodiscard]] bool facility_output_ready(const SFacility& facility) const noexcept;
    void progress_facilities() noexcept;
    [[nodiscard]] services::EServiceStatus mutation(const SFacility* const facility, const SClientRecord& client,
        const std::uint64_t expected_revision, const std::uint64_t operation) const noexcept;
    [[nodiscard]] services::EServiceStatus publish(SFacility& facility, const services::FacilityPublishRequest& request,
        services::EFacilityCompletion& completion) noexcept;

    struct SRoute
    {
        services::SServiceRoute token;
        SClientRecord* client{ nullptr };
        SClientRecord* provider{ nullptr };
        services::SServiceContract contract;
        services::SFacilityRegistration registration;
        std::uint64_t last_request{ 0u };
        bool closing{ false };
    };

    struct SOperation
    {
        SRoute* route{ nullptr };
        services::ServiceRequest request;
        services::ServiceReply reply;
        std::uint64_t order{ 0u };
        std::int32_t slot{ -1 };
        services::SDispatchedCommand descriptor;
        bool delivered{ false };
        bool completed{ false };
        bool cancelled{ false };
        bool cancellation_notified{ false };
        bool terminal_sent{ false };
        CAssetService* assets{};
        std::int32_t snapshot{ -1 };
        services::SServiceBorrow borrow;
    };

    [[nodiscard]] SRoute* find_route(const services::SServiceRoute token) noexcept;
    [[nodiscard]] SOperation* find_operation(const SRoute& route, const services::SServiceRequestId request) noexcept;
    [[nodiscard]] bool route_idle(const SRoute& route) const noexcept;
    void fail(SOperation& operation, const services::EServiceStatus status) noexcept;
    void cancel(SOperation& operation) noexcept;
    [[nodiscard]] bool output_ready(const SOperation& operation, const SClientRecord& client) const noexcept;

    SFacility m_facilities[64];
    std::uint64_t m_last_registration{};
    SRoute m_routes[64];
    SOperation m_operations[256];
    CServiceBorrows m_borrows;
    std::uint64_t m_next_route{ 1u };
    std::uint64_t m_next_order{ 1u };
    bool m_failed{ false };
    bool m_accepting{ true };
};

}   //  namespace host
