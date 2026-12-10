
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_compute_peer.hpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    10 Dec 26
//
//  One exact compute operation and its independently retained sibling terminal.

#pragma once

#include "runtime/vulkan_compute_buffer.hpp"
#include "runtime/vulkan_compute_native.hpp"
#include "runtime/vulkan_messages.hpp"
#include "framework/module/module_execution.hpp"
#include "framework/threading/messages/CErasedPodMsg.hpp"

namespace rendering::vulkan
{

class CDeviceOwner;
class CPrepPeer;
struct SPipelineDescriptor;
struct SComputeTestAccess;

class CComputeOwner final
{
    friend struct SComputeTestAccess;
public:
    explicit CComputeOwner(CDeviceOwner& owner) noexcept : m_owner{ owner } {}
    bool receive(const threading::CErasedPodMsg& message, const bool peer_closed) noexcept;
    bool service(const modules::CCommunication& communication, const connections::SToken token) noexcept;
    bool progress(bool& continuation) noexcept;
    void close() noexcept;
    void cancel() noexcept;
    void lost() noexcept;
    bool retired() noexcept;
    bool pending() const noexcept;
    bool native_pending() const noexcept { return m_native.pending() || m_pin || m_reserved; }
    std::uint64_t next_wake() const noexcept;
    void ensured(const SDevicePlan& plan, const std::uint64_t epoch) noexcept;
    void ensure_started() noexcept { m_ensure_epoch = 0u; }
    void inhibit(const std::uint64_t epoch, const EExecutionReason reason) noexcept;
    void unexposed_epoch(const std::uint64_t epoch) noexcept;
    std::uint64_t epoch() const noexcept { return m_epoch; }
private:
    enum class EPhase : std::uint8_t { idle, native, result, retained };
    void finish(const EComputeOutcome outcome) noexcept;
    void busy(const SComputeMessage& message, const std::int32_t slot) noexcept;
    CDeviceOwner& m_owner;
    CComputeNative m_native;
    SComputeStart m_start;
    SComputeExecutionResult m_result, m_busy_result;
    SComputeMessage m_tuple, m_busy_tuple, m_last_tuple, m_last_busy_tuple;
    SDevicePlan m_ensure;
    EPhase m_phase{};
    std::int32_t m_slot{ -1 }, m_busy_slot{ -1 }, m_last_slot{ -1 }, m_returned_slot{ -1 },
        m_returned_busy_slot{ -1 };
    std::uint64_t m_last_operation{}, m_epoch{ 1u }, m_ensure_epoch{}, m_boundary_capture{};
    bool m_pin{}, m_reserved{}, m_exposed{}, m_busy_exposed{}, m_closed{}, m_lost{}, m_inhibited{};
};

class CComputePrep final
{
    friend struct SComputeTestAccess;
public:
    explicit CComputePrep(CPrepPeer& prep) noexcept : m_prep{ prep } {}
    EComputeOutcome start(const std::uint64_t resource, const SDeviceRequest& request) noexcept;
    bool cancel() noexcept;
    bool take_result(SComputeReport& report) noexcept;
    bool receive(const threading::CErasedPodMsg& message) noexcept;
    bool progress(bool& continuation) noexcept;
    bool service(const modules::CCommunication& communication, const connections::SToken token) noexcept;
    void close() noexcept;
    void lost() noexcept;
    void retired() noexcept;
    bool pending() const noexcept;
    bool reading() const noexcept { return !m_lost && (m_phase == EPhase::waiting); }
    void inhibit(const std::uint64_t epoch, const EExecutionReason reason) noexcept;
    std::uint64_t epoch() const noexcept { return m_epoch; }
private:
    enum class EPhase : std::uint8_t { idle, ensuring, facts, buffer, send, waiting, cleanup, result, retained };
    void finish(const EComputeOutcome outcome) noexcept;
    bool facts() noexcept;
    CPrepPeer& m_prep;
    CComputeBuffer m_buffer;
    SComputeStart m_start;
    SComputeMessage m_tuple;
    SComputeMessage m_last_result;
    SComputeReport m_report;
    SDeviceRequest m_request;
    SDeviceResult m_device_result;
    SDeviceAccess m_access;
    const SPipelineDescriptor* m_pipeline{};
    VkPhysicalDeviceMemoryProperties m_memory{};
    std::uint64_t m_memory_atom{};
    EPhase m_phase{};
    std::int64_t m_next_slot{};
    std::int32_t m_slot{ -1 }, m_ensure_slot{ -1 };
    std::int32_t m_last_result_slot{ -1 };
    std::uint64_t m_next_operation{}, m_epoch{ 1u }, m_resource{};
    bool m_pin{}, m_exposed{}, m_buffer_started{}, m_cancelled{}, m_cancel_sent{}, m_return_pending{}, m_consumed{},
        m_closed{}, m_lost{}, m_inhibited{};
};

}   // namespace rendering::vulkan
