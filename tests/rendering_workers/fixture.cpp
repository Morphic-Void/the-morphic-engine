
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    fixture.cpp
//  Primary implementation: OpenAI Codex
//  Reviewed and accepted by: Ritchie Brannan
//  Date:    05 Dec 26
//
//  Native worker fixtures sharing the production lifecycle handlers and resource implementation.

#include "framework/system/system_ids.hpp"
#include "tests/module_lifecycle/fixture_io.hpp"
#include "tests/rendering_workers/local_type_ids.hpp"
#include "tests/rendering_workers/peer_operations.hpp"
#include "rendering/runtime/render_worker.hpp"
#include "rendering/runtime/render_prep.hpp"
#include "tests/rendering_workers/shader_probe.hpp"
#include "tests/rendering_workers/fixture_progress.hpp"
#include "platform/threading/native_thread_id.hpp"

#include <chrono>
#include <condition_variable>
#include <cstring>
#include <mutex>

namespace render_worker_tests
{

static bool scenario(const char* const expected) noexcept
{
    char selected[40]{};
    return module_lifecycle_tests::read_fixture_option("MORPHIC_LIFECYCLE_CASE", selected) &&
        (std::strcmp(selected, expected) == 0);
}

// This gate belongs only to the bounded independence fixture. It synchronises
// the measurement, and carries no worker traffic or lifecycle acknowledgement.
struct SCallbackGate
{
    std::mutex mutex;
    std::condition_variable changed;
    bool held{}, progressed{};
};
static SCallbackGate s_gate;

class CNativePeer final : public CPeerOperations
{
public:
    explicit CNativePeer(const modules::SExecutionContext& context) noexcept
        : m_instance{ context.instance }, m_endpoint{ context.endpoint },
          m_prep{ system_ids::ops::get_thread_id(context.address) == thread_ids::render_prep } {}

    bool service(const modules::CCommunication& communication, const connections::SToken token,
        const bool closed, rendering::CPlatformDependency& platform) noexcept
    {
        if (!m_started && !closed)
        {
            m_started = true;
            if (!m_prep && scenario("render-workers-link-failure"))
            {
                modules::SExecutionIntent intent;
                intent.kind = modules::SExecutionIntent::EKind::close_connection;
                intent.connection = token;
                MV_LOG(info, "Worker fixture required link unavailable endpoint {} token {}", m_endpoint.value, token.value);
                return modules::accepted(communication.submit(intent));
            }
            if (scenario("render-workers-pressure") || scenario("render-workers-drain") || scenario("render-workers-child-first"))
            {
                for (unsigned i = 0u; i < 8u; ++i)
                {
                    if (!request(100u + i)) return false;
                }
                if (request(108u)) return false;
                MV_LOG(info, "Worker fixture admitted eight, ninth busy endpoint {} token {}", m_endpoint.value, token.value);
            }
        }
        if (!closed && !m_requested && scenario("render-workers-platform") && fixture_signal(m_instance, "use-platform", false))
        {
            MV_LOG(info, "Worker fixture first Platform use instance {} endpoint {}", m_instance.value, m_endpoint.value);
            platform.request();
            m_requested = true;
        }
        if (platform.dependency() && !m_platform_logged)
        {
            m_platform_logged = true;
            MV_LOG(info, "Worker fixture acquired Platform endpoint {} provider {} dependency {} available {}",
                m_endpoint.value, platform.provider().value, platform.dependency(), static_cast<unsigned>(platform.available()));
            if (platform.available())
            {
                platform.request();
                if (!fixture_signal(m_instance, (m_prep ? "prep" : "rendering"), true))
                {
                    return false;
                }
            }
        }
        if (!publish(communication, token, !scenario("render-workers-drain") && !scenario("render-workers-child-first")))
        {
            return false;
        }
        if (closed && !pending() && !m_settled)
        {
            m_settled = true;
            MV_LOG(info, "Worker fixture settled endpoint {} token {} results {} failed {} outstanding 0 cancelled {}",
                m_endpoint.value, token.value, results(), failures(), cancellations());
        }
        return true;
    }

private:
    const modules::SModuleInstance m_instance;
    const services::SClientToken m_endpoint;
    const bool m_prep;
    bool m_started{}, m_settled{}, m_requested{}, m_platform_logged{};
};

class CNativePrep final
{
public:
    static constexpr thread_ids::id_type k_thread = thread_ids::render_prep;
    explicit CNativePrep(const modules::SExecutionContext& context) noexcept
        : m_prep{ context }, m_endpoint{ context.endpoint } {}
    bool start() noexcept
    {
        if (!m_prep.start()) return false;
        if (!scenario("render-workers-independent"))
        {
            return true;
        }
        if (!compile_pixel_shader()) return false;
        std::unique_lock<std::mutex> lock{ s_gate.mutex };
        s_gate.held = true;
        MV_LOG(info, "Worker fixture RenderPrep hold endpoint {} native {}", m_endpoint.value,
            platform::threading::query_current_thread_id().value());
        s_gate.changed.notify_one();
        if (!s_gate.changed.wait_for(lock, std::chrono::seconds{ 5 }, [] { return s_gate.progressed; }))
        {
            return false;
        }
        MV_LOG(info, "Worker fixture RenderPrep released endpoint {}", m_endpoint.value);
        return true;
    }
    void close() noexcept { m_prep.close(); }
    bool service(bool& continuation) noexcept { return m_prep.service(continuation); }
    bool pending() const noexcept { return m_prep.pending(); }
    bool host(const threading::CErasedPodMsg& message) noexcept { return m_prep.host(message); }
    bool external(const connections::SToken token, const threading::CErasedPodMsg& message) noexcept
    {
        return m_prep.external(token, message);
    }
private:
    rendering::CRenderPrep m_prep;
    services::SClientToken m_endpoint;
};

class CNativeRendering final : public rendering::SRenderingWork
{
public:
    explicit CNativeRendering(const modules::SExecutionContext& context) noexcept
        : SRenderingWork{ context }, m_endpoint{ context.endpoint }, m_work{ context.endpoint.value + 13u } {}
    bool start() noexcept
    {
        if (scenario("render-workers-failure"))
        {
            MV_LOG(info, "Worker fixture required Rendering unavailable endpoint {}", m_endpoint.value);
            return false;
        }
        if (!scenario("render-workers-independent"))
        {
            return true;
        }
        // The operation was admitted before start. Control when it runs so the
        // resulting value and incident order demonstrate progress during hold.
        std::unique_lock<std::mutex> lock{ s_gate.mutex };
        if (!s_gate.changed.wait_for(lock, std::chrono::seconds{ 5 }, [] { return s_gate.held; }))
        {
            return false;
        }
        m_work <<= 1u;
        MV_LOG(info, "Worker fixture Rendering completed value {} endpoint {} native {}", m_work, m_endpoint.value,
            platform::threading::query_current_thread_id().value());
        s_gate.progressed = true;
        s_gate.changed.notify_one();
        return true;
    }
private:
    services::SClientToken m_endpoint;
    std::uint64_t m_work;
};

}   //  namespace render_worker_tests

#include "tests/rendering_workers/lifecycle_gates.hpp"

namespace render_worker_tests
{

const modules::SExecutionV1& fixture_coordinator() noexcept
{
    static const modules::SExecutionV1 descriptor{ sizeof(modules::SExecutionV1), 1u, 0u,
        &CObservedCoordinator::create, &CObservedCoordinator::handle, &CObservedCoordinator::destroy };
    return descriptor;
}

}   //  namespace render_worker_tests

namespace rendering
{

const modules::SExecutionV1& render_prep_execution() noexcept
{
    return render_worker_tests::TObservedWorker<render_worker_tests::CNativePrep>::descriptor();
}

const modules::SExecutionV1& rendering_execution() noexcept
{
    return render_worker_tests::TObservedWorker<render_worker_tests::CNativeRendering>::descriptor();
}

}   //  namespace rendering
