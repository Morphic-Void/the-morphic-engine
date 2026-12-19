
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    vulkan_qualification.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    14 Dec 26
//
//  Explicit RenderPrep qualification requests, evidence and shutdown scenarios.

#include "framework/system/system_ids.hpp"
#include "runtime/vulkan/vulkan_peer.hpp"
#include "framework/threading/messages/message_helpers.hpp"
#include "framework/communications/module_tests.hpp"
#include "platform/threading/awake_clock.hpp"
#include "platform/system/process_id.hpp"
#include <cstdlib>
#include <cstdio>
#include <cstring>
#include <type_traits>

namespace rendering::vulkan
{

//==============================================================================
//  Request selection
//==============================================================================

// Empty means unselected. A Windows read error (including overflow) fails
// the request. On Unix keep the original unbounded environment lookup.
template<std::size_t Size>
static const char* read_selector(const char* const name, char (&storage)[Size]) noexcept
{
#if MV_PLATFORM_WINDOWS
    std::size_t length{};
    if (getenv_s(&length, storage, Size, name) != 0)
    {
        return nullptr;
    }
    return length ? storage : "";
#else
    (void)storage;
    const char* const value = std::getenv(name);
    return value ? value : "";
#endif
}

bool CPrepQualification::handle_external(const connections::SToken token, const threading::CErasedPodMsg& pod, bool& handled) noexcept
{
    modules::RunTestsRequest request;
    handled = false;
    if (!pod.copy_payload_to(request) || (pod.query_async_slot() < 0) || (request.module != module_ids::rendering))
    {
        return true;
    }
    // Only an explicit module-test request reads this native qualification selector.
    char selection_buffer[64]{};
    const char* const selection = read_selector("MORPHIC_VULKAN_BOOTSTRAP_TEST", selection_buffer);
    if (!selection) return false;
    if (!selection[0]) return true;
    handled = true;
    if (pending())
    {
        if (m_reject_client.value) m_close_client = true;
        else
        {
            m_reject_client = token;
            m_reject_slot = pod.query_async_slot();
        }
        return true;
    }
    SConfig config;
    bool valid = false;
    static constexpr const char* names[][3] = {
        { "core-off", "core-required", "core-synchronisation" },
        { "presentation-off", "presentation-required", "presentation-synchronisation" }
    };
    for (unsigned p = 0u; p < 2u; ++p)
    {
        for (unsigned d = 0u; d < 3u; ++d)
        {
            if (std::strcmp(selection, names[p][d]) == 0)
            {
                config = { static_cast<EProfile>(p), static_cast<EDiagnostics>(d) };
                valid = true;
            }
        }
    }
    m_test_client = token;
    m_test_slot = pod.query_async_slot();
    m_device_test_purposes = m_device_test_initial = 0u;
    m_device_test_transition = m_device_test_closing = false;
    m_device_test_observer = m_device_test_unavailable = false;
    m_device_test_binding = {};
    m_device_test_reuse = m_device_test_reused = false;
    m_device_test_original = {};
    m_device_test_grant = 0u;
    m_device_test_selection = EDeviceSelection::automatic;
    m_device_test_reselected = false;
    m_device_test_explicit_uuid = false;
    m_pipeline_test = false;
    m_session_test = false;
    m_session_changes = m_session_stopped = false;
    m_session_reopen = m_session_transition = m_transition_requested = m_resuming = false;
    m_session_deadline = m_session_poll = 0u;
    m_compute_test = false;
    m_compute_runs = 0u;
    std::memset(m_device_test_uuid, 0, sizeof(m_device_test_uuid));
    char device_selection_buffer[64]{};
    const char* const device_selection = read_selector("MORPHIC_VULKAN_DEVICE_TEST", device_selection_buffer);
    if (!device_selection) return false;
    const bool device_test = device_selection[0] != 0;
    char pipeline_selection_buffer[32]{};
    const char* const pipeline_selection = read_selector("MORPHIC_VULKAN_PIPELINE_TEST", pipeline_selection_buffer);
    if (!pipeline_selection) return false;
    if (pipeline_selection[0])
    {
#if MV_PLATFORM_LINUX
        m_session_reopen = std::strcmp(pipeline_selection, "triangle-reopen") == 0;
        m_session_transition = std::strcmp(pipeline_selection, "triangle-transition") == 0;
        m_session_changes = m_session_reopen || m_session_transition || (std::strcmp(pipeline_selection, "triangle-changes") == 0);
#endif
        m_session_test = m_session_changes || (std::strcmp(pipeline_selection, "triangle-present") == 0);
        m_pipeline_test = m_session_test || (std::strcmp(pipeline_selection, "triangle") == 0);
        valid &= m_pipeline_test && device_test;
    }
    char compute_selection_buffer[32]{};
    const char* const compute_selection = read_selector("MORPHIC_VULKAN_COMPUTE_TEST", compute_selection_buffer);
    if (!compute_selection) return false;
    if (compute_selection[0])
    {
        m_compute_test = std::strcmp(compute_selection, "compute-u32") == 0;
        valid &= m_compute_test && !m_pipeline_test && device_test;
        m_pipeline_test = m_compute_test;
    }
    if (device_test)
    {
        char selected_device_buffer[32]{};
        const char* const selected_device = read_selector("MORPHIC_VULKAN_DEVICE_SELECTION", selected_device_buffer);
        if (!selected_device) return false;
        if (selected_device[0])
        {
            if (std::strcmp(selected_device, "current") == 0) m_device_test_selection = EDeviceSelection::current;
            else if (std::strcmp(selected_device, "uuid") == 0) m_device_test_selection = EDeviceSelection::uuid;
            else valid &= std::strcmp(selected_device, "automatic") == 0;
        }
        char selected_uuid_buffer[33]{};
        const char* const selected_uuid = read_selector("MORPHIC_VULKAN_DEVICE_UUID", selected_uuid_buffer);
        if (!selected_uuid) return false;
        if (selected_uuid[0])
        {
            m_device_test_explicit_uuid = true;
            valid &= (m_device_test_selection == EDeviceSelection::uuid) && (std::strlen(selected_uuid) == (VK_UUID_SIZE << 1u));
            for (std::size_t i = 0u; valid && (i < (VK_UUID_SIZE << 1u)); ++i)
            {
                const char value = selected_uuid[i];
                const unsigned nibble = ((value >= '0') && (value <= '9')) ? static_cast<unsigned>(value - '0') :
                    (((value >= 'a') && (value <= 'f')) ? static_cast<unsigned>((value - 'a') + 10) :
                        (((value >= 'A') && (value <= 'F')) ? static_cast<unsigned>((value - 'A') + 10) : 16u));
                valid &= nibble < 16u;
                if (valid) m_device_test_uuid[i >> 1u] |= static_cast<std::uint8_t>(nibble << ((i & 1u) ? 0u : 4u));
            }
            valid &= nonzero_identity(m_device_test_uuid, sizeof(m_device_test_uuid));
        }
        const char* const purposes[]{ "compute", "graphics", "presentation", "compute-graphics", "compute-presentation" };
        const std::uint32_t masks[]{ k_purpose_compute, k_purpose_graphics, device_purposes(k_purpose_presentation),
            k_purpose_compute | k_purpose_graphics, k_purpose_mask };
        for (std::uint32_t i = 0u; i < std::extent_v<decltype(purposes)>; ++i)
        {
            const std::size_t length = std::strlen(purposes[i]);
            if (std::strncmp(device_selection, purposes[i], length) != 0)
            {
                continue;
            }
            const char* const suffix = device_selection + length;
            const bool transition = std::strcmp(suffix, "-transition") == 0;
            m_device_test_observer = (i == 2u) && (std::strcmp(suffix, "-close-observed") == 0);
            m_device_test_unavailable = (i == 2u) && (std::strcmp(suffix, "-unavailable") == 0);
            const bool closing = m_device_test_observer || ((i == 2u) && (std::strcmp(suffix, "-close") == 0));
            const bool reuse = !(masks[i] & k_purpose_presentation) && (std::strcmp(suffix, "-reuse") == 0);
            if (*suffix && !transition && !closing && !reuse && !m_device_test_unavailable)
            {
                continue;
            }
            m_device_test_purposes = masks[i];
            m_device_test_transition = transition;
            m_device_test_closing = closing;
            m_device_test_reuse = reuse;
            m_device_test_initial = transition ? k_purpose_compute :
                (reuse ? ((masks[i] == k_purpose_compute) ? k_purpose_graphics : k_purpose_compute) : masks[i]);
            break;
        }
        if (m_pipeline_test)
        {
            valid &= !m_device_test_transition && !m_device_test_closing && !m_device_test_reuse &&
                (m_compute_test ? (m_device_test_purposes == k_purpose_compute) :
                    ((m_device_test_purposes == k_purpose_graphics) ||
                        (m_device_test_purposes == device_purposes(k_purpose_presentation))));
        }
        if (m_session_reopen || m_session_transition)
        {
            valid &= m_device_test_explicit_uuid && (m_device_test_purposes == device_purposes(k_purpose_presentation));
        }
        m_test_ok = valid && m_device_test_purposes && (m_prep.control(EControl::ensure, 0u, config) == EOutcome::success);
        m_test = m_test_ok ? ETest::ensuring : ETest::replying;
        return true;
    }
    char audit_selection_buffer[32]{};
    const char* const audit_selection = read_selector("MORPHIC_VULKAN_AUDIT_TEST", audit_selection_buffer);
    if (!audit_selection) return false;
    const bool audit = std::strcmp(audit_selection, "capture") == 0;
    const bool standalone = std::strcmp(audit_selection, "standalone") == 0;
    m_audit_stop = 0u;
    m_hold_audit = false;
    m_audit_platform_ready = false;
    m_audit_cancel_ready_ns = 0u;
    if (audit_selection[0])
    {
        if (std::strcmp(audit_selection, "stop-query") == 0) m_audit_stop = 1u;
        else if (std::strcmp(audit_selection, "stop-platform") == 0) m_audit_stop = 2u;
        else if (std::strcmp(audit_selection, "stop-schema") == 0) m_audit_stop = 3u;
        else if (std::strcmp(audit_selection, "stop-cancel") == 0) m_audit_stop = 4u;
    }
    const bool baseline_refresh = std::strcmp(audit_selection, "baseline-refresh") == 0;
    m_baseline_save_stop = std::strcmp(audit_selection, "baseline-stop") == 0;
    m_baseline_reload = baseline_refresh || (std::strcmp(audit_selection, "baseline-reload") == 0);
    if (m_baseline_save_stop || m_baseline_reload || (std::strcmp(audit_selection, "baseline") == 0))
    {
        m_baseline_load_checked = false;
        m_audit_test_config = config;
        m_audit_test_request = 1u;
        m_test_ok = valid && m_prep.baseline().configure(CStringView{ "state:/baseline-integration.bsd" }) &&
            (m_prep.baseline().check({ m_audit_test_request, config,
                baseline_refresh ? EDisplayMode::refresh : EDisplayMode::current }) == EAuditOutcome::success);
        m_test = m_test_ok ? (baseline_refresh ? ETest::baseline_refresh : ETest::baseline_current) : ETest::replying;
        return true;
    }
    if (audit || standalone || m_audit_stop)
    {
        m_audit_test_config = config;
        m_audit_test_request = 1u;
        const bool current = audit || (m_audit_stop == 2u) || (m_audit_stop == 4u);
        const EDisplayMode display = current ? EDisplayMode::current : EDisplayMode::none;
        m_test_ok = valid && (m_prep.audit().capture({ 1u, config, display }) == EAuditOutcome::success);
        const ETest capture = standalone ? ETest::auditing_none : ETest::auditing_current;
        m_test = m_test_ok ? (m_audit_stop ? ETest::auditing_shutdown : capture) : ETest::replying;
        return true;
    }
    m_test_ok = valid && (m_prep.control(EControl::ensure, 0u, config) == EOutcome::success);
    m_test = m_test_ok ? ETest::ensuring : ETest::replying;
    return true;
}

//==============================================================================
//  Native observations and evidence files
//==============================================================================

// Read the selected row while the exact discovery or audit capture is still pinned.
void CPrepQualification::observe_selection(const std::int32_t slot, const SSelectionView& view,
    const SDeviceResult& result) const noexcept
{
    if (!active() || !m_pipeline_test || !m_device_test_explicit_uuid)
    {
        return;
    }
    const SDeviceResult::SIdentity& selected = result.selected;
    if (!view.facts || (view.instance != result.instance) || (view.owner != selected.owner) ||
        (view.capture != selected.capture) || !selected.local || (selected.local > view.facts->devices.size()))
    {
        return;
    }
    const SAuditDevice& row = view.facts->devices[selected.local - 1u];
    const bool matched = (row.id == selected.local) && row.identity_queried && row.driver_queried &&
        (std::memcmp(row.identity.deviceUUID, selected.uuid, VK_UUID_SIZE) == 0) &&
        (std::memcmp(selected.uuid, m_device_test_uuid, VK_UUID_SIZE) == 0);
    MV_LOG(info, "Vulkan workload selection slot {} device {} local {} vendor {} product {} driver {} version {} requested UUID {}",
        slot, result.generation, selected.local, row.properties.vendorID, row.properties.deviceID,
        static_cast<unsigned>(row.driver.driverID), row.properties.driverVersion, matched);
}

static bool query_access(void*, const SAccess& access) noexcept
{
    // One count-only native call exercises access lifetime. No device handles,
    // inventory or count are retained or published by this qualification request.
    std::uint64_t start{}, end{};
    std::uint32_t discarded_count{};
    (void)platform::threading::query_awake_nanoseconds(start);
    MV_LOG(info, "Vulkan entering protected vkEnumeratePhysicalDevices");
    const VkResult result = access.enumerate(access.instance, &discarded_count, nullptr);
    (void)platform::threading::query_awake_nanoseconds(end);
    MV_LOG(info, "Vulkan returned protected vkEnumeratePhysicalDevices result {} elapsed_ns {}", static_cast<int>(result), (end - start));
    return result == VK_SUCCESS;
}

static bool write_audit_fixture_bytes(const char* const name, const CByteConstView bytes) noexcept
{
    FILE* file{};
#if MV_PLATFORM_WINDOWS
    (void)fopen_s(&file, name, "wb");
#else
    file = std::fopen(name, "wb");
#endif
    if (!file) return false;
    const bool written = std::fwrite(bytes.data(), 1u, bytes.size(), file) == bytes.size();
    const bool closed = std::fclose(file) == 0;
    return written && closed;
}

static bool write_audit_fixture(const char* const name, const CDocumentWriteResult& inspection) noexcept
{
    return inspection.report.succeeded() && write_audit_fixture_bytes(name,
        { inspection.output.data(), inspection.report.logical_text_byte_size, 1u });
}

static std::uint64_t session_fixture_hash(const CByteConstView bytes) noexcept
{
    std::uint64_t hash = 14695981039346656037ull;
    for (std::size_t i = 0u; i < bytes.size(); ++i)
    {
        hash = (hash ^ bytes.data()[i]) * 1099511628211ull;
    }
    return hash;
}

#if MV_PLATFORM_LINUX
// At most four samples per second on the owning lane, including periods
// without a drawable window. The independent Prep deadline is 45 seconds.
bool CSessionOwner::sample_fixture(const platform::windows::SWindowSnapshot& snapshot, const std::uint64_t now) noexcept
{
    if (++m_sample_number > 192u) return false;
    const auto n = [](const std::uint64_t value) { return static_cast<unsigned long long>(value); };
    const SSessionResult& result = m_result;
    const bool held = m_pin && m_bundle && m_reserved && m_owner.m_workload_reserved &&
        (m_owner.pipelines().current() == result.resource) && m_owner.m_window.surface();
    char text[1024]{};
    const int length = std::snprintf(text, sizeof(text),
        "{\"number\":%u,\"awake_ns\":%llu,\"session\":%llu,\"generation\":%llu,\"resource\":%llu,"
        "\"grant\":%llu,\"held\":%d,\"native\":%d,\"revision\":%llu,\"checked\":%llu,\"checked_at\":%llu,"
        "\"visibility\":%u,\"drawable\":%d,\"width\":%u,\"height\":%u,\"acquired\":%llu,\"submitted\":%llu,"
        "\"accepted\":%llu,\"completed\":%llu,\"released\":%llu,\"deferred\":%llu,\"commands\":%llu}\n",
        m_sample_number, n(now), n(result.session), n(result.swapchain_generation), n(result.resource), n(m_owner.m_grant),
        held, m_native.pending(), n(snapshot.presentation_revision), n(m_checked_revision), n(m_checked_at),
        static_cast<unsigned>(snapshot.visibility), snapshot.drawable(), snapshot.pixel_width, snapshot.pixel_height,
        n(result.acquired), n(result.submitted), n(result.accepted_presents), n(result.graphics_completed),
        n(result.presentation_released), n(m_native.fixture_deferred()), n(m_native.fixture_draws()));
    if ((length <= 0) || (static_cast<std::size_t>(length) >= sizeof(text)))
    {
        return false;
    }
    char path[80]{};
    std::snprintf(path, sizeof(path), "session-%llu-sample-%03u.json", n(result.session), m_sample_number);
    const CByteConstView bytes{ reinterpret_cast<const std::uint8_t*>(text), static_cast<std::size_t>(length) };
    if (!write_audit_fixture_bytes("session-sample.tmp", bytes) || std::rename("session-sample.tmp", path))
    {
        return false;
    }
    MV_LOG(info, "Vulkan session sample session {} generation {} number {} hash {}",
        result.session, result.swapchain_generation, m_sample_number, session_fixture_hash(bytes));
    return true;
}

// Publish only after an accepted present. An independent X11 client can
// then check the mapped window while the Host process is still alive.
bool CWindowSession::write_session_fixture(const SSessionResult& result) noexcept
{
    if (!m_view || !m_xcb.connection || !m_surface)
    {
        return false;
    }
    m_session_fixture = true;
    const auto number = [](const std::uint64_t value) { return static_cast<unsigned long long>(value); };
    const std::uint64_t pid = platform::system::query_current_process_id().value();
    const platform::windows::SX11Window& x = m_view->x11;
    char path[80]{};
    std::snprintf(path, sizeof(path), "session-window-%llu-%llu.json", number(result.session), number(result.swapchain_generation));
    constexpr const char* temporary = "session-window.tmp";
    FILE* const file = std::fopen(temporary, "wb");
    if (!file) return false;
    std::fprintf(file, "{\"pid\":%llu,\"session\":%llu,\"generation\":%llu,\"accepted\":%llu,"
        "\"provider\":%llu,\"window\":%llu,\"surface\":%llu,\"revision\":%llu,\"width\":%u,\"height\":%u,"
        "\"client\":%u,\"root\":%u,\"visual\":%u,\"identity\":[%u,%u,%u,%u],\"display_hex\":\"",
        number(pid), number(result.session), number(result.swapchain_generation), number(result.accepted_presents),
        number(m_provider.value), number(m_window.value), number(m_surface_generation), number(result.binding.revision),
        result.extent.width, result.extent.height, m_xcb.client, m_xcb.root, m_xcb.visual,
        m_xcb.identity[0], m_xcb.identity[1], m_xcb.identity[2], m_xcb.identity[3]);
    for (std::uint32_t i = 0u; i < x.length; ++i)
    {
        std::fprintf(file, "%02x", static_cast<unsigned char>(x.display[i]));
    }
    std::fprintf(file, "\"}\n");
    const bool written = std::ferror(file) == 0;
    const bool closed = std::fclose(file) == 0;
    MV_LOG(info, "Vulkan session client session {} generation {} pid {} xid {} identity {} {} {} {}",
        result.session, result.swapchain_generation, pid, m_xcb.client,
        m_xcb.identity[0], m_xcb.identity[1], m_xcb.identity[2], m_xcb.identity[3]);
    return written && closed && (std::rename(temporary, path) == 0);
}
#endif

// Owner-side evidence is copied from the final actual-surface recheck. Only
// explicit device qualification emits it, before the borrowed view is released.
bool CWindowSession::write_fixture(const std::int32_t slot, const SAuditFacts& facts, const SAuditDevice& device,
    const SSurfaceEvidence& evidence, const SDevicePlan& plan) const noexcept
{
    if (!open() || !m_surface || !evidence.complete) return false;
    char path[64]{};
    std::snprintf(path, sizeof(path), "vulkan-surface-%d.json", slot);
    FILE* file{};
#if MV_PLATFORM_WINDOWS
    (void)fopen_s(&file, path, "wb");
    const auto native = static_cast<unsigned long long>(m_view->native_window);
#else
    file = std::fopen(path, "wb");
    const auto native = static_cast<unsigned long long>(m_xcb.client);
#endif
    if (!file) return false;
    const auto hex = [file](const void* const data, const std::size_t count)
    {
        const auto* const bytes = static_cast<const unsigned char*>(data);
        for (std::size_t i = 0u; i < count; ++i) std::fprintf(file, "%02x", static_cast<unsigned>(bytes[i]));
    };
    const auto number = [](const std::uint64_t value) { return static_cast<unsigned long long>(value); };
    std::fprintf(file, "{\"slot\":%d,\"instance\":%llu,\"provider\":%llu,\"window\":%llu,\"surface\":%llu,"
        "\"revision\":%llu,\"native\":%llu,\"identity\":[%u,%u,%u,%u],\"capture\":%llu,\"local\":%u,\"uuid\":\"",
        slot, number(plan.instance), number(m_provider.value), number(m_window.value), number(m_surface_generation),
        number(evidence.binding.revision), native, m_view->x11.identity[0], m_view->x11.identity[1],
        m_view->x11.identity[2], m_view->x11.identity[3], number(plan.capture), plan.local);
    hex(device.identity.deviceUUID, VK_UUID_SIZE);
    std::fprintf(file, "\",\"name\":\"");
    hex(device.properties.deviceName, std::strlen(device.properties.deviceName));
    std::fprintf(file, "\",\"driver\":\"");
    hex(device.driver.driverName, std::strlen(device.driver.driverName));
    std::fprintf(file, "\",\"info\":\"");
    hex(device.driver.driverInfo, std::strlen(device.driver.driverInfo));
    std::fprintf(file, "\",\"driver_id\":%u,\"driver_version\":%u,\"maintenance\":[%d,%d,%d,%d,%d,%d,%d],\"families\":[",
        static_cast<unsigned>(device.driver.driverID), device.properties.driverVersion, device.swapchain,
        device.maintenance_queried, device.maintenance, device.khr_maintenance, device.khr_dependencies,
        device.ext_maintenance, device.ext_dependencies);
    for (std::size_t i = 0u; i < evidence.support.size(); ++i)
    {
        const VkQueueFamilyProperties& queue = facts.queues[i].value;
        std::fprintf(file, "%s[%u,%u,%u]", (i ? "," : ""), queue.queueCount, queue.queueFlags, evidence.support[i]);
    }
    std::fprintf(file, "],\"formats\":[");
    for (std::size_t i = 0u; i < evidence.formats.size(); ++i)
    {
        const VkSurfaceFormatKHR& pair = evidence.formats[i];
        std::fprintf(file, "%s[%u,%u]", (i ? "," : ""), static_cast<unsigned>(pair.format), static_cast<unsigned>(pair.colorSpace));
    }
    std::fprintf(file, "],\"features\":[");
    for (std::size_t i = 0u; i < facts.formats.size(); ++i)
    {
        std::fprintf(file, "%s[%u,%u]", (i ? "," : ""), static_cast<unsigned>(facts.formats[i].format),
            facts.formats[i].value.optimalTilingFeatures);
    }
    std::fprintf(file, "],\"modes\":[");
    for (std::size_t i = 0u; i < evidence.modes.size(); ++i)
    {
        std::fprintf(file, "%s%u", (i ? "," : ""), static_cast<unsigned>(evidence.modes[i]));
    }
    const VkSurfaceCapabilitiesKHR& caps = evidence.capabilities;
    const SSurfaceConfiguration& chosen = plan.surface;
    std::fprintf(file, "],\"images\":[%u,%u,%u],\"extent\":[%u,%u],\"min\":[%u,%u],\"max\":[%u,%u],"
        "\"pixels\":[%u,%u],\"usage\":%u,\"transforms\":[%u,%u],\"alpha\":%u,\"chosen\":[%u,%u,%u,%u,%u]}\n",
        caps.minImageCount, caps.maxImageCount, caps.maxImageArrayLayers, caps.currentExtent.width, caps.currentExtent.height,
        caps.minImageExtent.width, caps.minImageExtent.height, caps.maxImageExtent.width, caps.maxImageExtent.height,
        m_snapshot.pixel_width, m_snapshot.pixel_height, caps.supportedUsageFlags, caps.supportedTransforms,
        static_cast<unsigned>(caps.currentTransform), caps.supportedCompositeAlpha, chosen.images, chosen.layers, chosen.usage,
        static_cast<unsigned>(chosen.transform), static_cast<unsigned>(chosen.alpha));
    const bool written = !std::ferror(file);
    return (std::fclose(file) == 0) && written;
}

static bool device_fixture_query(void*, const SDeviceAccess& access) noexcept
{
    const auto get_queue = reinterpret_cast<PFN_vkGetDeviceQueue>(access.resolve(access.device, "vkGetDeviceQueue"));
    VkQueue queue{};
    if (get_queue && access.enabled.queues.count)
    {
        get_queue(access.device, access.enabled.queues.families[0], 0u, &queue);
    }
    const bool resolved = queue != VK_NULL_HANDLE;
    MV_LOG(info, "Vulkan device protected dispatch instance {} device {} resolved {} purposes {}", access.instance,
        access.generation, resolved, access.enabled.purposes);
    return resolved;
}

// Explicit RunTests fixture only. Startup never reads a pipeline source bundle.
static bool pipeline_fixture_sources(CBakedDocumentBlock& sources, const bool compute = false) noexcept
{
    FILE* file{};
    const char* const path = compute ? "stage1c1-compute.bundle" : "stage1b2-triangle.bundle";
#if MV_PLATFORM_WINDOWS
    (void)fopen_s(&file, path, "rb");
#else
    file = std::fopen(path, "rb");
#endif
    if (!file) return false;
    const bool seek = std::fseek(file, 0, SEEK_END) == 0;
    const long length = seek ? std::ftell(file) : -1;
    CByteBuffer bytes;
    bool read = (length > 0) && (length <= 1048576) && (std::fseek(file, 0, SEEK_SET) == 0) &&
        bytes.reallocate(static_cast<std::size_t>(length), static_cast<std::size_t>(length), bundle::k_alignment);
    if (read)
    {
        read = (std::fread(bytes.data(), 1u, bytes.size(), file) == bytes.size()) && !std::ferror(file);
    }
    const bool closed = std::fclose(file) == 0;
    return read && closed && sources.adopt_buffer(std::move(bytes));
}

static bool pipeline_fixture_artifacts(const SPipelineResult& result, const bool resumed) noexcept
{
    static constexpr const char* original_names[]{ "pipeline-vertex-original.spv", "pipeline-fragment-original.spv" };
    static constexpr const char* runtime_names[]{ "pipeline-vertex-runtime.spv", "pipeline-fragment-runtime.spv" };
    static constexpr const char* reflection_names[]{ "pipeline-vertex-reflection.json", "pipeline-fragment-reflection.json" };
    static constexpr const char* derived_names[]{ "pipeline-vertex-runtime-reflection.json", "pipeline-fragment-runtime-reflection.json" };
    bool written = true;
    const bool compute = result.kind == EPipelineKind::compute_u32;
    for (std::uint32_t i = 0u; i < (compute ? 1u : 2u); ++i)
    {
        const SPipelineDerivation& stage = result.derivation[i];
        const char* const prefix = resumed ? "next-" : "";
        char original_name[80]{}, runtime_name[80]{}, reflection_name[80]{}, derived_name[80]{};
        std::snprintf(original_name, sizeof(original_name), "%s%s", prefix, (compute ? "pipeline-compute-original.spv" : original_names[i]));
        std::snprintf(runtime_name, sizeof(runtime_name), "%s%s", prefix, (compute ? "pipeline-compute-runtime.spv" : runtime_names[i]));
        std::snprintf(reflection_name, sizeof(reflection_name), "%s%s", prefix, (compute ? "pipeline-compute-reflection.json" : reflection_names[i]));
        std::snprintf(derived_name, sizeof(derived_name), "%s%s", prefix, (compute ? "pipeline-compute-runtime-reflection.json" : derived_names[i]));
        MV_LOG(info, "Vulkan pipeline artifact stage {} original {} runtime {} words {} {} removed {} {}", i,
            stage.original_hash, stage.runtime_hash, stage.original_words, stage.runtime_words,
            stage.removed_annotations, stage.removed_extensions);
        written &= write_audit_fixture_bytes(original_name, result.original[i].compilation.shader.view());
        written &= write_audit_fixture_bytes(runtime_name, result.runtime[i].shader.view());
        const schema::CSchema* const reflected = result.original[i].reflection.schema();
        CBakedDocumentBlock document;
        schema::SSchemaDiagnostic diagnostic;
        written &= reflected && reflected->save(document, diagnostic) &&
            write_audit_fixture(reflection_name, document_writer::write(document.document()));
        shader_reflection::CResult runtime_reflection;
        shader_reflection::SLimits limits;
        limits.artifact_bytes = k_pipeline_artifact_bytes;
        const bool derived = shader_reflection::reflect({ &result.runtime[i],
            CStringView{ compute ? "stage1c1-runtime" : "stage1b2-runtime" } }, limits,
            runtime_reflection) == shader_reflection::EStatus::success;
        document = {};
        written &= derived && runtime_reflection.schema() && runtime_reflection.schema()->save(document, diagnostic) &&
            write_audit_fixture(derived_name, document_writer::write(document.document()));
    }
    return written;
}

static bool compute_fixture_report(const SComputeReport& report, const std::uint32_t ordinal) noexcept
{
    char binary[40]{}, json[40]{};
    if ((std::snprintf(binary, sizeof(binary), "compute-result-%u.bin", ordinal) <= 0) ||
        (std::snprintf(json, sizeof(json), "compute-result-%u.json", ordinal) <= 0))
    {
        return false;
    }
    bool written = write_audit_fixture_bytes(binary,
        { reinterpret_cast<const std::uint8_t*>(&report), sizeof(report) });
    FILE* file{};
#if MV_PLATFORM_WINDOWS
    (void)fopen_s(&file, json, "wb");
#else
    file = std::fopen(json, "wb");
#endif
    if (!file) return false;
    written &= std::fprintf(file,
        "{\"operation\":%llu,\"resource\":%llu,\"device_grant\":%llu,"
        "\"outcome\":%u,\"execution_outcome\":%u,\"family\":%u,"
        "\"submissions\":%llu,\"completions\":%llu,\"buffer_use_quiescent\":%u,"
        "\"execution_cleanup_complete\":%u,\"allocation_bytes\":%llu,\"alignment\":%llu,"
        "\"type_bits\":%u,\"memory_type\":%u,\"memory_flags\":%u,\"memory_heap\":%u,"
        "\"atom_bytes\":%llu,\"coherent\":%u,\"dedicated_required\":%u,"
        "\"dedicated_preferred\":%u,\"first_call\":%u,\"first_native\":%d,"
        "\"values_valid\":%u,\"checked\":%u,\"mismatches\":%u,\"first_mismatch\":%u,"
        "\"first_expected\":%u,\"first_actual\":%u,\"readback_attempted\":%u,"
        "\"verification_passed\":%u,\"buffer_returned\":%u,\"cleanup_complete\":%u,\"uuid\":\"",
        static_cast<unsigned long long>(report.operation), static_cast<unsigned long long>(report.resource),
        static_cast<unsigned long long>(report.device_grant), static_cast<unsigned>(report.outcome),
        static_cast<unsigned>(report.execution.outcome), report.execution.family,
        static_cast<unsigned long long>(report.execution.submissions),
        static_cast<unsigned long long>(report.execution.completions), report.execution.buffer_use_quiescent,
        report.execution.execution_cleanup_complete, static_cast<unsigned long long>(report.allocation_bytes),
        static_cast<unsigned long long>(report.alignment), report.memory_type_bits, report.memory_type,
        report.memory_flags, report.memory_heap, static_cast<unsigned long long>(report.atom_bytes),
        report.memory_coherent, report.dedicated_required, report.dedicated_preferred,
        static_cast<unsigned>(report.first_call), static_cast<int>(report.first_native),
        report.values_valid, report.checked, report.mismatches, report.first_mismatch,
        report.first_expected, report.first_actual, report.readback_attempted,
        report.verification_passed, report.buffer_returned, report.cleanup_complete) > 0;
    for (const std::uint8_t byte : report.selected.uuid) written &= std::fprintf(file, "%02x", byte) == 2;
    written &= std::fprintf(file, "\",\"values\":[") > 0;
    for (std::uint32_t i = 0u; i < 256u; ++i)
    {
        written &= std::fprintf(file, "%s%u", i ? "," : "", report.values[i]) > 0;
    }
    written &= std::fprintf(file, "]}\n") > 0;
    written &= std::fclose(file) == 0;
    return written;
}

static bool device_fixture_copy(void* const stored, const SDeviceAccess& access) noexcept
{
    std::memcpy(stored, &access, sizeof(access));
    return true;
}

static bool device_fixture_unchanged(void* const stored, const SDeviceAccess& access) noexcept
{
    return std::memcmp(stored, &access, sizeof(access)) == 0;
}

static void device_fixture_result(const SDeviceResult& result) noexcept
{
    MV_LOG(info, "Vulkan device fixture outcome {} instance {} device {} previous {} old retired {} cleanup {} purposes {} candidates {}",
        static_cast<unsigned>(result.failure.outcome), result.instance, result.generation, result.previous, result.old_retired,
        result.cleanup_complete, result.enabled.purposes, result.candidate_count);
    MV_LOG(info, "Vulkan device fixture selection owner {} capture {} local {} api {} maintenance {}",
        result.selected.owner, result.selected.capture, result.selected.local, result.enabled.api,
        static_cast<unsigned>(result.enabled.maintenance));
    MV_LOG(info, "Vulkan device fixture queues count {} graphics {} present {} compute {}",
        result.enabled.queues.count, result.enabled.queues.graphics,
        result.enabled.queues.present, result.enabled.queues.compute);
    MV_LOG(info, "Vulkan device fixture surface provider {} window {} surface {} observation {}",
        result.provider, result.window, result.surface, result.observation);
    MV_LOG(info, "Vulkan device fixture configuration format {} colour {} mode {} width {} height {} pending {}",
        static_cast<unsigned>(result.configuration.format.format),
        static_cast<unsigned>(result.configuration.format.colorSpace), static_cast<unsigned>(result.configuration.mode),
        result.configuration.extent.width, result.configuration.extent.height, result.drawable_pending);
    std::uint32_t uuid[4]{}, luid[2]{};
    for (std::uint32_t i = 0u; i < VK_UUID_SIZE; ++i)
    {
        uuid[i >> 2u] = (uuid[i >> 2u] << 8u) | result.selected.uuid[i];
    }
    for (std::uint32_t i = 0u; i < VK_LUID_SIZE; ++i)
    {
        luid[i >> 2u] = (luid[i >> 2u] << 8u) | result.selected.luid[i];
    }
    MV_LOG(info, "Vulkan device fixture UUID words {} {} {} {}", uuid[0], uuid[1], uuid[2], uuid[3]);
    MV_LOG(info, "Vulkan device fixture LUID words {} {} valid {} nodes {}", luid[0], luid[1], result.selected.luid_valid, result.selected.node_mask);
    MV_LOG(info, "Vulkan device fixture enabled maintenance feature {} queue families {} {} {}",
        result.enabled.swapchain_maintenance, result.enabled.queues.families[0], result.enabled.queues.families[1], result.enabled.queues.families[2]);
}

//==============================================================================
//  Qualification scheduling and replies
//==============================================================================

void CPrepQualification::observe_source() noexcept
{
    if (!m_prep.m_closed && ((m_test == ETest::auditing_current) || (m_test == ETest::auditing_refresh) ||
        (m_test == ETest::baseline_current) || (m_test == ETest::baseline_refresh)) &&
        (m_prep.audit().m_phase == CAuditCapture::EPhase::snapshot_source))
    {
        // Fixture-only full standalone export under the source acquisition. The
        // runner compares every canonical definition and value after full combined
        // inspection, reference relocation, repacking and source release.
        schema::CDataBlockView source;
        schema::SDataOperationDiagnostic diagnostic;
        const bool current = (m_test == ETest::auditing_current) || (m_test == ETest::baseline_current);
        const char* const name = current ? "platform-before-current.json" : "platform-before-refresh.json";
        m_test_ok &= source.bind(m_prep.audit().m_block, {}, diagnostic) && write_audit_fixture(name, inspect_audit(source));
    }
}

bool CPrepQualification::delay_save(const threading::CErasedPodMsg& message) const noexcept
{
    return m_baseline_save_stop && (m_prep.baseline().m_phase == CBaseline::EPhase::saving) &&
        (message.query_async_slot() == m_prep.baseline().m_slot) && message.is_payload_a<AssetResult>();
}

bool CPrepQualification::retain_save(const threading::CErasedPodMsg& message) noexcept
{
    if (m_baseline_have_delayed) return false;
    m_baseline_delayed = message;
    m_baseline_have_delayed = true;
    return true;
}

bool CPrepQualification::release_save() noexcept
{
    if (m_baseline_have_delayed)
    {
        // Explicit native fixture scheduling: retain the actual authenticated
        // terminal until ordinary preparation closes admission, then consume it.
        if (!m_prep.baseline().host(m_baseline_delayed))
        {
            return false;
        }
        m_baseline_have_delayed = false;
        m_baseline_delayed = {};
        MV_LOG(info, "Vulkan baseline delayed save terminal consumed after close correlation {}", m_prep.baseline().m_correlation);
    }
    return true;
}

bool CPrepQualification::service_rejection() noexcept
{
    if (m_reject_client.value)
    {
        modules::ESubmission sent;
        if (m_close_client)
        {
            modules::SExecutionIntent close;
            close.kind = modules::SExecutionIntent::EKind::close_connection;
            close.connection = m_reject_client;
            sent = m_communication.submit(close);
        }
        else
        {
            const modules::RunTestsResult busy{ module_ids::rendering, modules::ETestRunStatus::busy };
            sent = m_communication.submit({ modules::SDestination::EKind::connection, {}, m_reject_client },
                threading::make_pod_message(m_reject_slot, busy));
        }
        if (sent != modules::ESubmission::busy)
        {
            m_reject_client = {};
            m_close_client = false;
            if ((sent != modules::ESubmission::accepted) && (sent != modules::ESubmission::closed) &&
                (sent != modules::ESubmission::no_pipe))
            {
                return false;
            }
        }
    }
    return true;
}

//==============================================================================
//  Device and pipeline scenarios
//==============================================================================

void CPrepQualification::device_result(bool& continuation) noexcept
{
    CDevicePrep& devices = m_prep.devices();
    SDeviceResult device;
    if (!devices.take_result(device)) return;
    device_fixture_result(device);
    if (m_device_test_unavailable)
    {
        m_test_ok &= (device.failure.outcome == EDeviceOutcome::creation_failed) && !device.failure.has_native &&
            (device.window_status == static_cast<std::uint32_t>(services::EServiceStatus::unavailable)) &&
            !device.generation && !device.surface && !device.window && device.cleanup_complete;
        MV_LOG(info, "Vulkan device fixture unavailable verified {} Platform status {} native {}",
            m_test_ok, device.window_status, device.failure.has_native);
        m_prep.return_access();
        m_test = ETest::using_access;
        continuation = true;
        return;
    }
    if (m_device_test_closing || m_session_reopen)
    {
        m_device_test_binding = { device.provider, device.window, device.surface, device.observation };
    }
    const std::uint32_t expected = (m_test == ETest::device_ensure) ? m_device_test_initial : m_device_test_purposes;
    m_test_ok &= (device.failure.outcome == EDeviceOutcome::success) && device.generation && device.cleanup_complete &&
        (device.enabled.purposes == expected);
    if (m_test == ETest::device_transition)
    {
        m_test_ok &= device.old_retired && (device.previous == m_device_test_previous) &&
            (device.generation > m_device_test_previous);
    }
    m_device_test_generation = device.generation;
    if (m_test_ok && !m_device_test_transition && (m_device_test_reuse || (m_device_test_selection != EDeviceSelection::automatic)))
    {
        m_device_test_reselect = {};
        m_device_test_reselect.instance = device.instance;
        m_device_test_reselect.device = device.generation;
        m_device_test_reselect.purposes = m_device_test_purposes;
        m_device_test_reselect.selection = m_device_test_selection;
        if (m_device_test_selection == EDeviceSelection::current)
        {
            m_device_test_reselect.owner = device.selected.owner;
            m_device_test_reselect.capture = device.selected.capture;
            m_device_test_reselect.local = device.selected.local;
        }
        else if (m_device_test_selection == EDeviceSelection::uuid)
        {
            std::memcpy(m_device_test_reselect.uuid, device.selected.uuid, VK_UUID_SIZE);
        }
    }
    if (m_test_ok) m_test_ok &= devices.request_access(device.instance, device.generation) == EDeviceOutcome::success;
    m_test = m_test_ok ? ETest::device_access : ETest::using_access;
    if (!m_test_ok) m_prep.return_access();
    continuation = true;
}

void CPrepQualification::device_access(bool& continuation) noexcept
{
    CDevicePrep& devices = m_prep.devices();
    if (devices.m_access_phase == CDevicePrep::EAccessPhase::held)
    {
        if (devices.m_control_phase != CDevicePrep::EControlPhase::idle)
        {
            return;
        }
        if (!m_resuming || !m_session_reopen) m_test_ok &= devices.query(&device_fixture_query, nullptr);
        if (m_session_reopen && !m_resuming)
        {
            m_device_test_grant = devices.m_grant;
            m_test_ok &= devices.query(&device_fixture_copy, &m_device_test_original);
        }
        if (m_test_ok && m_pipeline_test)
        {
            CBakedDocumentBlock sources;
            SDeviceRequest request;
            request.instance = m_device_instance;
            request.device = m_device_test_generation;
            request.purposes = m_device_test_purposes;
            if (m_device_test_selection == EDeviceSelection::uuid)
            {
                request.selection = EDeviceSelection::uuid;
                std::memcpy(request.uuid, m_device_test_reselect.uuid, VK_UUID_SIZE);
            }
            const bool loaded = pipeline_fixture_sources(sources, m_compute_test);
            const EPipelineOutcome prepared = loaded ? m_prep.pipelines().prepare((m_resuming ? 2u : 1u), request, std::move(sources),
                m_compute_test ? EPipelineKind::compute_u32 : EPipelineKind::graphics_triangle) :
                EPipelineOutcome::invalid_request;
            MV_LOG(info, "Vulkan pipeline fixture input loaded {} preparation {}", loaded, static_cast<unsigned>(prepared));
            m_test_ok &= loaded && (prepared == EPipelineOutcome::success);
            m_test = m_test_ok ? ETest::pipeline_prepare : ETest::device_return;
            if (!m_test_ok) devices.return_access();
        }
        else if (m_test_ok && m_device_test_transition)
        {
            m_device_test_transition = false;
            m_device_test_previous = m_device_test_generation;
            SDeviceRequest request;
            request.instance = m_device_instance;
            request.device = m_device_test_generation;
            request.purposes = m_device_test_purposes;
            if (m_device_test_explicit_uuid)
            {
                request.selection = EDeviceSelection::uuid;
                std::memcpy(request.uuid, m_device_test_uuid, VK_UUID_SIZE);
            }
            m_test_ok &= devices.control(EControl::transition, request) == EDeviceOutcome::success;
            m_test = m_test_ok ? ETest::device_transition : ETest::device_return;
        }
        else if (m_test_ok && m_device_test_reuse && !m_device_test_reused)
        {
            m_test_ok &= devices.query(&device_fixture_copy, &m_device_test_original);
            m_device_test_grant = devices.m_grant;
            MV_LOG(info, "Vulkan device fixture reuse request purposes {} instance {} device {} grant {}",
                m_device_test_purposes, m_device_instance, m_device_test_generation, m_device_test_grant);
            m_test_ok &= devices.control(EControl::ensure, m_device_test_reselect) == EDeviceOutcome::success;
            m_device_test_reused = true;
            m_test = m_test_ok ? ETest::device_reuse : ETest::device_return;
            if (!m_test_ok)
            {
                m_device_test_original = {};
                devices.return_access();
            }
        }
        else if (m_test_ok && !m_device_test_reuse && !m_device_test_reselected &&
            (m_device_test_selection != EDeviceSelection::automatic))
        {
            MV_LOG(info, "Vulkan device fixture explicit selection {} instance {} device {} owner {} capture {} local {}",
                static_cast<unsigned>(m_device_test_selection), m_device_instance, m_device_test_generation,
                m_device_test_reselect.owner, m_device_test_reselect.capture, m_device_test_reselect.local);
            m_test_ok &= devices.control(EControl::ensure, m_device_test_reselect) == EDeviceOutcome::success;
            m_device_test_reselected = true;
            m_test = m_test_ok ? ETest::device_reselect : ETest::device_return;
            if (!m_test_ok) devices.return_access();
        }
        else if (m_test_ok && m_device_test_closing)
        {
            MV_LOG(info, "Vulkan device fixture awaiting ordinary close instance {} device {}", m_device_instance, m_device_test_generation);
            static constexpr std::uint8_t ready[]{ 'r', 'e', 'a', 'd', 'y', '\n' };
            m_test_ok &= write_audit_fixture_bytes("vulkan-device-close.ready", { ready, sizeof(ready) });
            m_device_test_grant = devices.m_grant;
            SDeviceRequest status;
            status.instance = m_device_instance;
            status.device = m_device_test_generation;
            m_test_ok = m_test_ok && devices.query(&device_fixture_copy, &m_device_test_original) &&
                (devices.control(EControl::status, status) == EDeviceOutcome::success);
            m_test = m_test_ok ? ETest::device_close : ETest::device_return;
            if (!m_test_ok) devices.return_access();
        }
        else
        {
            devices.return_access();
            m_test = ETest::device_return;
        }
        continuation = true;
    }
    else if (devices.m_access_phase == CDevicePrep::EAccessPhase::idle)
    {
        m_test_ok = false;
        m_prep.return_access();
        m_test = ETest::using_access;
        continuation = true;
    }
}

#if MV_PLATFORM_LINUX
static bool session_marker(const char* const path) noexcept
{
    FILE* const file = std::fopen(path, "rb");
    if (!file) return false;
    return std::fclose(file) == 0;
}
#endif

void CPrepQualification::pipeline_result(bool& continuation) noexcept
{
    SPipelineResult result;
    if (!m_prep.pipelines().take_result(result)) return;
    MV_LOG(info, "Vulkan pipeline terminal correlation {} resource {} outcome {} created {} accepted {} native {} calls {}",
        result.correlation, result.resource, static_cast<unsigned>(result.outcome), result.created,
        result.accepted, static_cast<unsigned>(result.native.outcome), result.native.calls);
    if (m_compute_test && (result.outcome != EPipelineOutcome::success))
    {
        MV_LOG(error, "Vulkan compute physical diagnostic outcome {} word {} field {} expected {} actual {} stage {}",
            static_cast<unsigned>(result.artifact.outcome), result.artifact.word, result.artifact.field,
            result.artifact.expected, result.artifact.actual, result.artifact.stage);
        (void)write_audit_fixture_bytes("pipeline-compute-rejected.spv", result.original[0].compilation.shader.view());
    }
    m_test_ok &= (result.outcome == EPipelineOutcome::success) && result.created && result.accepted &&
        (result.native.outcome == EPipelineNative::success) &&
        (result.native.calls == (m_compute_test ? 4u : 5u));
    if (m_test_ok) m_test_ok &= pipeline_fixture_artifacts(result, m_resuming);
    if (m_test_ok && m_compute_test)
    {
        m_compute_resource = result.resource;
        m_test = ETest::compute_start;
        continuation = true;
        return;
    }
#if MV_PLATFORM_LINUX
    if (m_session_changes && !m_resuming && (session_marker("session-stop") || session_marker("session-transition") ||
        session_marker("session-reopen") || session_marker("vulkan-device-close.retired")))
    {
        m_test_ok = false;
    }
#endif
    if (m_test_ok && m_session_test)
    {
        m_session_resource = result.resource;
        SDeviceRequest request;
        request.instance = m_device_instance;
        request.device = m_device_test_generation;
        request.purposes = k_purpose_graphics | k_purpose_presentation;
        const ESessionOutcome outcome = m_prep.session().start(result.resource, request, (m_session_changes ? 0u : 600u));
        m_test_ok &= outcome == ESessionOutcome::success;
        if (m_test_ok)
        {
            m_test = ETest::session_run;
            if (m_session_changes && !m_resuming)
            {
                std::uint64_t now{};
                if (platform::threading::query_awake_nanoseconds(now).code == platform::threading::EWaitError::none)
                {
                    m_session_deadline = now + 45000000000ull;
                }
            }
            continuation = true;
            return;
        }
    }
    if (result.accepted)
    {
        m_test_ok &= m_prep.pipelines().withdraw(result.resource) == EPipelineOutcome::success;
    }
    m_test = ETest::pipeline_return;
    continuation = true;
}

std::uint64_t CPrepQualification::next_wake() const noexcept
{
    const bool awaiting_reopen = m_session_reopen && (m_test == ETest::device_replace);
    if (!m_session_changes || m_session_stopped || ((m_test != ETest::session_run) && !awaiting_reopen))
    {
        return UINT64_MAX;
    }
    std::uint64_t now{};
    if (platform::threading::query_awake_nanoseconds(now).code != platform::threading::EWaitError::none)
    {
        return 0u;
    }
    return (m_session_poll > now) ? (m_session_poll - now) : 0u;
}

// The monitor can request an orderly stop even when its observation failed.
// Keep polling on the Prep lane independent of Rendering and window events.
void CPrepQualification::poll_session_stop() noexcept
{
#if MV_PLATFORM_LINUX
    std::uint64_t now{};
    const bool expired = (platform::threading::query_awake_nanoseconds(now).code != platform::threading::EWaitError::none) ||
        (now >= m_session_deadline);
    if (!expired && (now < m_session_poll))
    {
        return;
    }
    m_session_poll = now + 100000000u;
    if (!expired && !session_marker("session-stop"))
    {
        if (!m_session_transition || m_transition_requested || !session_marker("session-transition"))
        {
            return;
        }
        m_device_test_previous = m_device_test_generation;
        m_transition_requested = m_prep.devices().control(EControl::transition, m_device_test_reselect) == EDeviceOutcome::success;
        MV_LOG(info, "Vulkan transition requested {} instance {} device {} resource {} grant {} awake {}",
            m_transition_requested, m_device_instance, m_device_test_previous, m_session_resource, m_prep.devices().m_grant, now);
        if (m_transition_requested) return;
        m_test_ok = false;
    }
    m_session_stopped = true;
    const bool stopped = m_prep.session().stop();
    m_test_ok &= stopped && !expired;
    MV_LOG(info, "Vulkan session stop resource {} requested {} expired {} awake {}",
        m_session_resource, stopped, expired, now);
#endif
}

void CPrepQualification::compute_result(bool& continuation) noexcept
{
    if (m_prep.m_closed)
    {
        m_test_ok = false;
        m_test = ETest::replying;
        continuation = true;
        return;
    }
    SComputeReport report;
    if (!m_prep.compute().take_result(report)) return;
    ++m_compute_runs;
    MV_LOG(info, "Vulkan compute fixture terminal ordinal {} operation {} resource {} outcome {} execution {}",
        m_compute_runs, report.operation, report.resource, static_cast<unsigned>(report.outcome),
        static_cast<unsigned>(report.execution.outcome));
    MV_LOG(info, "Vulkan compute fixture evidence family {} submissions {} completions {} cleanup {} returned {} checked {} mismatches {}",
        report.execution.family,
        report.execution.submissions, report.execution.completions,
        report.execution.execution_cleanup_complete, report.buffer_returned,
        report.checked, report.mismatches);
    m_test_ok &= (report.outcome == EComputeOutcome::success) &&
        (report.execution.outcome == EComputeOutcome::success) &&
        (report.execution.submissions == 1u) && (report.execution.completions == 1u) &&
        report.execution.buffer_use_quiescent && report.execution.execution_cleanup_complete &&
        report.values_valid && (report.checked == 256u) && !report.mismatches &&
        (report.first_mismatch == UINT32_MAX) && report.verification_passed &&
        report.buffer_returned && report.cleanup_complete &&
        (report.operation == m_compute_runs) && (report.resource == m_compute_resource);
    for (std::uint32_t i = 0u; i < 256u; ++i)
    {
        m_test_ok &= report.values[i] == (3u * i) + 7u;
    }
    m_test_ok &= compute_fixture_report(report, m_compute_runs);
    if (m_test_ok && (m_compute_runs < 2u)) m_test = ETest::compute_start;
    else
    {
        m_test_ok &= m_prep.pipelines().withdraw(m_compute_resource) == EPipelineOutcome::success;
        m_test = ETest::pipeline_return;
    }
    continuation = true;
}

//==============================================================================
//  Audit and baseline scenarios
//==============================================================================

void CPrepQualification::audit_shutdown(bool& continuation) noexcept
{
    CAuditCapture& audit = m_prep.audit();
    using EPhase = CAuditCapture::EPhase;
    const EPhase phase = audit.m_phase;
    const SAuditFacts& facts = audit.m_query.facts();
    const bool query = (m_audit_stop == 1u) && (phase == EPhase::query) && facts.devices.size() && facts.devices[0].identity_queried;
    const bool platform = (m_audit_stop == 2u) && m_audit_platform_ready &&
        (((phase == EPhase::reading) && audit.m_acknowledged) || (phase == EPhase::validate_source));
    const bool schema = (m_audit_stop == 3u) &&
        (((phase == EPhase::schema_wait) && audit.m_acknowledged) || (phase == EPhase::bind_output));
    const bool cancel_refresh = (m_audit_stop == 4u) && m_audit_platform_ready &&
        (phase == EPhase::reading) && audit.m_acknowledged;
    if (cancel_refresh)
    {
        std::uint64_t now{};
        (void)platform::threading::query_awake_nanoseconds(now);
        static constexpr std::uint64_t delay_ns = UINT64_C(250000000);
        if (!m_audit_cancel_ready_ns && now && (now <= (UINT64_MAX - delay_ns)))
        {
            m_audit_cancel_ready_ns = now + delay_ns;
        }
        if (now && (now < m_audit_cancel_ready_ns))
        {
            // Yield serviced turns to the real provider. The runner
            // independently requires native admission and continued
            // master work; elapsed fixture time alone proves neither.
            continuation = true;
            return;
        }
    }
    if (query || platform || schema || cancel_refresh)
    {
        // The fixture completes its Executive scenario while retaining
        // real accepted/local work until ordinary Host preparation arrives.
        // This is controlled scheduling over production native operations.
        m_hold_audit = !cancel_refresh;
        if (cancel_refresh)
        {
            std::uint64_t now{};
            (void)platform::threading::query_awake_nanoseconds(now);
            m_test_ok &= now && (audit.cancel(m_audit_test_request) == EAuditOutcome::success);
            MV_LOG(info, "Vulkan audit cancelled-refresh fixture capture {} awake ns {}",
                audit.m_result.provenance.capture, now);
        }
        MV_LOG(info, "Vulkan audit shutdown fixture stage {} pending phase {} capture {}", m_audit_stop,
            static_cast<unsigned>(phase), audit.m_result.provenance.capture);
        m_test = ETest::replying;
        continuation = true;
    }
    else if (phase == EPhase::result)
    {
        SAuditResult failed;
        (void)audit.take_result(failed);
        if (((m_audit_stop == 2u) || (m_audit_stop == 4u)) && !m_prep.m_closed &&
            (m_audit_test_request < 16u) && failed.cleanup_complete)
        {
            if (!m_audit_platform_ready && failed.published && (failed.provenance.platform_status == EQueryStatus::success))
            {
                MV_LOG(info, "Vulkan audit shutdown baseline capture {} provider {} capture {} revision {}",
                    failed.provenance.capture, failed.provenance.platform.platform_instance.value,
                    failed.provenance.platform.capture_id, failed.provenance.revision);
            }
            m_audit_platform_ready |= failed.published && (failed.provenance.platform_status == EQueryStatus::success);
            m_audit_cancel_ready_ns = 0u;
            m_test_ok = audit.capture({ ++m_audit_test_request, m_audit_test_config,
                m_audit_platform_ready ? EDisplayMode::refresh : EDisplayMode::current }) == EAuditOutcome::success;
            if (!m_test_ok) m_test = ETest::replying;
            continuation = true;
            return;
        }
        m_test_ok = false;
        m_test = ETest::replying;
        continuation = true;
    }
}

void CPrepQualification::audit_result(bool& continuation) noexcept
{
    CAuditCapture& audit = m_prep.audit();
    SAuditResult captured;
    if (!audit.take_result(captured)) return;
    const bool current = m_test == ETest::auditing_current;
    CDocumentWriteResult inspection;
    m_test_ok &= (captured.outcome == EAuditOutcome::success) && captured.published && captured.cleanup_complete &&
        audit.inspect_current(inspection);
    const bool standalone = m_test == ETest::auditing_none;
    // The fixture can start before Platform's first publication. Each retry
    // is a separate explicit capture, never a hidden refresh of current.
    if (!standalone && m_test_ok && (captured.provenance.platform_status != EQueryStatus::success) &&
        !m_prep.m_closed && (m_audit_test_request < 16u))
    {
        m_test_ok = audit.capture({ ++m_audit_test_request, m_audit_test_config,
            current ? EDisplayMode::current : EDisplayMode::refresh }) == EAuditOutcome::success;
        continuation = true;
        return;
    }
    m_test_ok &= captured.provenance.platform_status == (standalone ? EQueryStatus::not_requested : EQueryStatus::success);
    if (m_test_ok)
    {
        const char* const name = standalone ? "vulkan-audit-none.json" : (current ? "vulkan-audit-current.json" : "vulkan-audit-refresh.json");
        m_test_ok = write_audit_fixture(name, inspection);
        // Retain this exact immutable schema report for independent CPU
        // export-budget trials. This is a test artifact, never adoption
        // or an engine state-path save/load operation.
        const char* const report_name = standalone ? "vulkan-audit-none.bsd" : (current ? "vulkan-audit-current.bsd" : "vulkan-audit-refresh.bsd");
        m_test_ok &= write_audit_fixture_bytes(report_name, audit.m_current.buffer_bytes().const_view());
        MV_LOG(info, "Vulkan audit inspection current {} capture {} Platform provider {} capture {} revision {} status {}",
            static_cast<unsigned>(current), captured.provenance.capture, captured.provenance.platform.platform_instance.value,
            captured.provenance.platform.capture_id, captured.provenance.revision,
            static_cast<unsigned>(captured.provenance.platform_status));
    }
    if (current && m_test_ok && !m_prep.m_closed)
    {
        m_test_ok &= audit.capture({ ++m_audit_test_request, m_audit_test_config, EDisplayMode::refresh }) == EAuditOutcome::success;
        m_test = m_test_ok ? ETest::auditing_refresh : ETest::using_access;
    }
    else if (!standalone && m_test_ok && !m_prep.m_closed)
    {
        // The standalone follow-up requests Core and must report the retained instance profile.
        const SConfig core{ EProfile::core, m_audit_test_config.diagnostics };
        MV_LOG(info, "Vulkan audit Core follow-up generation {}", m_prep.m_generation);
        m_test_ok &= audit.capture({ ++m_audit_test_request, core, EDisplayMode::none }) == EAuditOutcome::success;
        m_test = m_test_ok ? ETest::auditing_none : ETest::using_access;
    }
    else
    {
        m_prep.return_access();
        m_test = ETest::using_access;
    }
    continuation = true;
}

void CPrepQualification::baseline_result(bool& continuation) noexcept
{
    CBaseline& baseline = m_prep.baseline();
    const bool current = m_test == ETest::baseline_current;
    const SBaselineStatus status = baseline.status();
    if (!m_baseline_load_checked && !m_prep.audit().pending() &&
        ((status.load == EBaselineLoad::missing) || ((status.load == EBaselineLoad::valid) && status.ready)))
    {
        m_baseline_load_checked = true;
        m_test_ok &= !m_prep.m_generation && !m_prep.m_view &&
            (status.load == (m_baseline_reload ? EBaselineLoad::valid : EBaselineLoad::missing));
        if (m_baseline_reload)
        {
            CBakedDocumentBlock restored, live;
            SBaselineStatus historical;
            SAuditProvenance live_identity;
            CDocumentWriteResult inspection;
            m_test_ok &= baseline.read(restored, historical) && baseline.inspect(inspection) &&
                !m_prep.audit().read_current(live, live_identity) &&
                write_audit_fixture_bytes("baseline-loaded.bsd", restored.buffer_bytes().const_view()) &&
                write_audit_fixture("baseline-loaded.json", inspection);
        }
        MV_LOG(info, "Vulkan baseline initial load {} ready {} generation {} historical owner {} capture {}",
            static_cast<unsigned>(status.load), status.ready, m_prep.m_generation, status.provenance.owner, status.provenance.capture);
    }
    if (m_baseline_save_stop && baseline.m_result.save_admitted && !m_prep.m_closed)
    {
        m_hold_baseline = true;
        CBakedDocumentBlock adopted;
        SBaselineStatus identity;
        CDocumentWriteResult inspection;
        m_test_ok &= m_baseline_load_checked && baseline.m_result.adopted &&
            baseline.read(adopted, identity) && baseline.inspect(inspection) &&
            write_audit_fixture("vulkan-audit-current.json", inspection) &&
            write_audit_fixture_bytes("vulkan-audit-current.bsd", adopted.buffer_bytes().const_view());
        MV_LOG(info, "Vulkan baseline preparation fixture admitted correlation {} revision {} pending {}",
            baseline.m_correlation, identity.revision, baseline.pending());
        m_test = ETest::replying;
        continuation = true;
        return;
    }
    SBaselineResult checked;
    if (!baseline.take_result(checked)) return;
    // Each unavailable startup observation finishes before another explicit
    // check. A later provider publication never changes retained facts.
    if (m_test_ok && checked.capture.published && !checked.usability.usable &&
        (checked.capture.provenance.platform_status != EQueryStatus::success) && checked.cleanup_complete &&
        !m_prep.m_closed && (m_audit_test_request < 16u))
    {
        m_test_ok = baseline.check({ ++m_audit_test_request, m_audit_test_config,
            current ? EDisplayMode::current : EDisplayMode::refresh }) == EAuditOutcome::success;
        continuation = true;
        return;
    }
    m_test_ok &= m_baseline_load_checked && (checked.outcome == EAuditOutcome::success) &&
        checked.capture.published && checked.cleanup_complete && checked.comparison.complete &&
        checked.usability.usable && checked.adopted;
    if (m_test_ok)
    {
        CBakedDocumentBlock adopted;
        SBaselineStatus identity;
        CDocumentWriteResult inspection;
        const char* const json = current ? "vulkan-audit-current.json" : "vulkan-audit-refresh.json";
        const char* const bsd = current ? "vulkan-audit-current.bsd" : "vulkan-audit-refresh.bsd";
        m_test_ok = baseline.read(adopted, identity) && baseline.inspect(inspection) &&
            write_audit_fixture(json, inspection) && write_audit_fixture_bytes(bsd, adopted.buffer_bytes().const_view());
        MV_LOG(info, "Vulkan baseline inspection current {} revision {} saved_revision {} save {} changes {} unresolved {}",
            current, identity.revision, identity.saved_revision, static_cast<unsigned>(checked.save),
            checked.comparison.has_changes, checked.comparison.has_unresolved);
    }
    if (m_test_ok && !baseline.status().saved_equivalent && !m_prep.m_closed)
    {
        // Explicit fixture retry records usable uncertain observations;
        // it does not turn unknown correspondence into compatibility.
        m_test_ok = baseline.retry_save(++m_audit_test_request, baseline.status().revision) == EAuditOutcome::success;
        m_test = m_test_ok ? ETest::baseline_retry : ETest::using_access;
    }
    else
    {
        m_prep.return_access();
        m_test = ETest::using_access;
    }
    continuation = true;
}

//==============================================================================
//  One scenario step per service turn
//==============================================================================

bool CPrepQualification::advance(bool& continuation) noexcept
{
    SMessage result;
    if (m_transition_requested && !m_resuming && ((m_test == ETest::session_run) || (m_test == ETest::pipeline_return)))
    {
        // Rejected preflight leaves the healthy grant open. No commitment
        // will close this reader or cause automatic pipeline withdrawal.
        CDevicePrep& devices = m_prep.devices();
        SDeviceResult refused;
        if ((devices.m_result.failure.outcome != EDeviceOutcome::success) && !devices.m_result.old_retired &&
            devices.take_result(refused))
        {
            device_fixture_result(refused);
            m_test_ok = m_transition_requested = false;
            if (m_test == ETest::session_run)
            {
                if (!m_session_stopped) (void)m_prep.session().stop();
                m_session_stopped = true;
            }
            else (void)m_prep.pipelines().withdraw(m_session_resource);
            continuation = true;
        }
    }
    switch (m_test)
    {
        case ETest::idle:
        {
            break;
        }
        case ETest::ensuring:
        {
            if (!m_prep.take_result(result)) break;
            if (m_device_test_purposes)
            {
                SDeviceRequest request;
                request.instance = result.generation;
                request.purposes = m_device_test_initial;
                if (m_device_test_explicit_uuid)
                {
                    request.selection = EDeviceSelection::uuid;
                    std::memcpy(request.uuid, m_device_test_uuid, VK_UUID_SIZE);
                }
                // Remember the ensured instance even if setup fails before
                // the device peer requests access to it.
                m_device_instance = result.generation;
                m_device_test_generation = m_device_test_previous = 0u;
                m_test_ok = (result.outcome == EOutcome::success) &&
                    (m_prep.devices().control(EControl::ensure, request) == EDeviceOutcome::success);
                m_test = m_test_ok ? ETest::device_ensure : ETest::replying;
                continuation = true;
                break;
            }
            m_test_ok = (result.outcome == EOutcome::success) &&
                (m_prep.request_access(result.generation) == EOutcome::success);
            m_test = m_test_ok ? ETest::acquiring : ETest::replying;
            continuation = true;
            break;
        }
        case ETest::device_ensure:
        case ETest::device_transition:
        {
            device_result(continuation);
            break;
        }
        case ETest::device_access:
        {
            device_access(continuation);
            break;
        }
        case ETest::device_reuse:
        {
            SDeviceResult device;
            if (!m_prep.devices().take_result(device)) break;
            device_fixture_result(device);
            const bool unchanged = m_prep.devices().query(&device_fixture_unchanged, &m_device_test_original) &&
                (m_prep.devices().m_grant == m_device_test_grant);
            m_device_test_original = {};
            m_test_ok &= unchanged && (device.failure.outcome == EDeviceOutcome::success) && device.cleanup_complete &&
                !device.old_retired && (device.generation == m_device_test_generation) &&
                (device.previous == m_device_test_generation) && (device.enabled.purposes == m_device_test_initial);
            MV_LOG(info, "Vulkan device fixture reuse unchanged {} instance {} device {} grant {} requested {}",
                unchanged, m_device_instance, device.generation, m_prep.devices().m_grant, m_device_test_purposes);
            m_test = m_test_ok ? ETest::device_access : ETest::device_return;
            if (!m_test_ok) m_prep.devices().return_access();
            continuation = true;
            break;
        }
        case ETest::device_reselect:
        {
            SDeviceResult device;
            if (!m_prep.devices().take_result(device)) break;
            device_fixture_result(device);
            m_test_ok &= (device.failure.outcome == EDeviceOutcome::success) && device.cleanup_complete && !device.old_retired &&
                (device.generation == m_device_test_generation) && (device.previous == m_device_test_generation) &&
                (device.enabled.purposes == m_device_test_purposes);
            if (m_test_ok && (m_device_test_selection == EDeviceSelection::uuid) &&
                (m_device_test_reselect.selection == EDeviceSelection::uuid))
            {
                m_device_test_reselect.selection = EDeviceSelection::current;
                std::memset(m_device_test_reselect.uuid, 0, VK_UUID_SIZE);
                m_device_test_reselect.owner = device.selected.owner;
                m_device_test_reselect.capture = device.selected.capture;
                m_device_test_reselect.local = device.selected.local;
                MV_LOG(info, "Vulkan device fixture UUID follow-up current instance {} device {} owner {} capture {} local {}",
                    device.instance, device.generation, device.selected.owner, device.selected.capture, device.selected.local);
                //  Service the previous result return before admitting another
                //  control. Keep the existing preparation grant throughout.
                m_device_test_selection = EDeviceSelection::current;
                m_device_test_reselected = false;
                m_test = ETest::device_access;
                continuation = true;
                break;
            }
            m_test_ok &= (device.selected.owner == m_device_test_reselect.owner) &&
                (device.selected.capture == m_device_test_reselect.capture) && (device.selected.local == m_device_test_reselect.local);
            m_test = m_test_ok ? ETest::device_access : ETest::device_return;
            if (!m_test_ok) m_prep.devices().return_access();
            continuation = true;
            break;
        }
        case ETest::device_close:
        case ETest::device_replaced:
        {
            CDevicePrep& devices = m_prep.devices();
            SDeviceResult device;
            if (!devices.take_result(device)) break;
            const bool replaced = m_test == ETest::device_replaced;
            if (replaced) device_fixture_result(device);
            const bool same = (device.failure.outcome == EDeviceOutcome::success) && device.cleanup_complete &&
                !device.old_retired && (device.instance == m_device_instance) && (device.generation == m_device_test_generation) &&
                (device.previous == m_device_test_generation) && (device.provider == m_device_test_binding.provider) &&
                (devices.m_grant == m_device_test_grant) && devices.query(&device_fixture_unchanged, &m_device_test_original);
            const bool binding = replaced ? (device.window && (device.window != m_device_test_binding.window) &&
                (device.surface > m_device_test_binding.surface) && device.observation) :
                ((device.window == m_device_test_binding.window) && !device.surface);
            m_test_ok = m_test_ok && same && binding && devices.query(&device_fixture_query, nullptr);
            MV_LOG(info, "Vulkan held vkGetDeviceQueue verified {} replaced {} instance {} device {} grant {} window {} surface {}",
                m_test_ok, replaced, device.instance, device.generation, devices.m_grant, device.window, device.surface);
#if MV_PLATFORM_LINUX
            if (m_session_reopen && !replaced && session_marker("session-reopen")) m_test_ok = false;
#endif
            if (m_test_ok && !replaced)
            {
                static constexpr std::uint8_t ready[]{ 'r', 'e', 'a', 'd', 'y', '\n' };
                m_test_ok &= write_audit_fixture_bytes("vulkan-device-close.retired", { ready, sizeof(ready) });
            }
            if (m_test_ok && !replaced && !m_device_test_observer) m_test = ETest::device_replace;
            else if (m_test_ok && replaced && m_session_reopen)
            {
                m_device_test_original = {};
                m_test = ETest::device_access;
            }
            else
            {
                m_device_test_original = {};
                devices.return_access();
                m_test = ETest::device_return;
            }
            continuation = true;
            break;
        }
        case ETest::device_replace:
        {
            CDevicePrep& devices = m_prep.devices();
#if MV_PLATFORM_LINUX
            std::uint64_t now{};
            if (m_session_reopen)
            {
                // The independent monitor confirms the old native client has
                // gone after the controller borrow and route have retired.
                const bool expired = (platform::threading::query_awake_nanoseconds(now).code != platform::threading::EWaitError::none) ||
                    (now >= m_session_deadline);
                if (!expired && (now < m_session_poll))
                {
                    break;
                }
                m_session_poll = now + 100000000u;
                if (expired || m_prep.m_closed || session_marker("session-stop"))
                {
                    m_test_ok = false;
                    devices.return_access();
                    m_test = ETest::device_return;
                    continuation = true;
                    break;
                }
                if (!session_marker("session-reopen"))
                {
                    break;
                }
            }
#endif
            if (devices.m_control_phase != CDevicePrep::EControlPhase::idle)
            {
                break;
            }
            SDeviceRequest request;
            request.instance = m_device_instance;
            request.device = m_device_test_generation;
            request.purposes = m_device_test_purposes;
            request.selection = EDeviceSelection::uuid;
            std::memcpy(request.uuid, devices.m_selected.uuid, VK_UUID_SIZE);
            MV_LOG(info, "Vulkan device fixture explicit replacement instance {} device {} grant {}",
                request.instance, request.device, devices.m_grant);
            m_test_ok &= devices.control(EControl::ensure, request) == EDeviceOutcome::success;
#if MV_PLATFORM_LINUX
            if (m_test_ok && m_session_reopen)
            {
                MV_LOG(info, "Vulkan fresh setup admitted instance {} device {} grant {} awake {}",
                    m_device_instance, m_device_test_generation, devices.m_grant, now);
            }
#endif
            m_test = m_test_ok ? ETest::device_replaced : ETest::device_return;
            if (!m_test_ok) devices.return_access();
            continuation = true;
            break;
        }
        case ETest::pipeline_prepare:
        {
            pipeline_result(continuation);
            break;
        }
        case ETest::pipeline_return:
        {
            if (m_prep.pipelines().pending()) break;
            MV_LOG(info, "Vulkan pipeline fixture settled instance {} device {}", m_device_instance, m_device_test_generation);
            if (!m_resuming && (m_transition_requested || (m_test_ok && m_session_reopen)))
            {
                m_resuming = true;
                if (m_transition_requested)
                {
                    m_test = ETest::device_transition;
                    continuation = true;
                    break;
                }
                SDeviceRequest status;
                status.instance = m_device_instance;
                status.device = m_device_test_generation;
                m_test_ok &= m_prep.devices().control(EControl::status, status) == EDeviceOutcome::success;
                if (m_test_ok)
                {
                    m_test = ETest::device_close;
                    continuation = true;
                    break;
                }
            }
            m_prep.devices().return_access();
            m_test = ETest::device_return;
            continuation = true;
            break;
        }
        case ETest::session_run:
        {
            if (m_prep.m_closed)
            {
                // Closure discards local session results. The scalar fixture
                // reply must settle independently of native and remote duties.
                m_test_ok = false;
                m_test = ETest::replying;
                continuation = true;
                break;
            }
            if (m_session_changes && !m_session_stopped) poll_session_stop();
            SSessionResult result;
            if (!m_prep.session().take_result(result)) break;
            MV_LOG(info, "Vulkan session terminal instance {} device {} session {} resource {} outcome {} cleanup {}",
                result.instance, result.device, result.session, result.resource, static_cast<unsigned>(result.outcome), result.session_cleanup_complete);
            MV_LOG(info, "Vulkan session counts acquired {} submitted {} accepted presents {} graphics completed {} presentation released {} rebuilds {}",
                result.acquired, result.submitted, result.accepted_presents, result.graphics_completed, result.presentation_released, result.rebuilds);
            MV_LOG(info, "Vulkan session binding session {} generation {} provider {} window {} surface {} revision {}",
                result.session, result.swapchain_generation, result.binding.provider, result.binding.window,
                result.binding.surface, result.binding.revision);
            MV_LOG(info, "Vulkan session profile session {} graphics {} present {} maintenance {} format {} colour {} width {} height {}",
                result.session, result.graphics_family, result.present_family, static_cast<unsigned>(result.maintenance),
                static_cast<unsigned>(result.format), static_cast<unsigned>(result.colour_space), result.extent.width, result.extent.height);
            MV_LOG(info, "Vulkan session failures session {} first {} native {} cleanup {} native {}",
                result.session, static_cast<unsigned>(result.first_failure.operation), static_cast<int>(result.first_failure.native),
                static_cast<unsigned>(result.cleanup_failure.operation), static_cast<int>(result.cleanup_failure.native));
            const bool interrupted = !m_resuming && (m_session_reopen || m_transition_requested);
            m_test_ok &= (result.outcome == (interrupted ? ESessionOutcome::closing : ESessionOutcome::success)) &&
                result.session_cleanup_complete && (result.graphics_completed == result.submitted);
            if (m_session_changes)
            {
                m_test_ok &= (m_session_stopped != interrupted) && result.accepted_presents &&
                    (result.presentation_released >= result.accepted_presents);
            }
            else
            {
                m_test_ok &= (result.accepted_presents == 600u) &&
                    (result.presentation_released == result.accepted_presents);
            }
            const CByteConstView bytes{ reinterpret_cast<const std::uint8_t*>(&result), sizeof(result) };
            const std::uint64_t hash = session_fixture_hash(bytes);
            m_test_ok &= write_audit_fixture_bytes((m_resuming ? "next-session-result.bin" : "session-result.bin"), bytes);
            MV_LOG(info, "Vulkan session result session {} size {} version {} hash {}",
                result.session, result.size, result.version, hash);
            // Committed replacement closes the old grant and withdraws its
            // readers independently of the application taking this result.
            if (!m_transition_requested || m_resuming)
            {
                m_test_ok &= m_prep.pipelines().withdraw(m_session_resource) == EPipelineOutcome::success;
            }
            m_test = ETest::pipeline_return;
            continuation = true;
            break;
        }
        case ETest::compute_start:
        {
            if (m_prep.m_closed)
            {
                m_test_ok = false;
                m_test = ETest::replying;
                continuation = true;
                break;
            }
            if (m_prep.compute().pending() || (m_prep.devices().m_control_phase != CDevicePrep::EControlPhase::idle))
            {
                break;
            }
            SDeviceRequest request;
            request.instance = m_device_instance;
            request.device = m_device_test_generation;
            request.purposes = k_purpose_compute;
            if (m_device_test_selection == EDeviceSelection::uuid)
            {
                request.selection = EDeviceSelection::uuid;
                std::memcpy(request.uuid, m_device_test_reselect.uuid, VK_UUID_SIZE);
            }
            const EComputeOutcome outcome = m_prep.compute().start(m_compute_resource, request);
            MV_LOG(info, "Vulkan compute fixture start ordinal {} resource {} outcome {}",
                m_compute_runs + 1u, m_compute_resource, static_cast<unsigned>(outcome));
            m_test_ok &= outcome == EComputeOutcome::success;
            if (m_test_ok) m_test = ETest::compute_run;
            else
            {
                (void)m_prep.pipelines().withdraw(m_compute_resource);
                m_test = ETest::pipeline_return;
            }
            continuation = true;
            break;
        }
        case ETest::compute_run:
        {
            compute_result(continuation);
            break;
        }
        case ETest::device_return:
        {
            if (m_prep.devices().m_access_phase != CDevicePrep::EAccessPhase::idle)
            {
                break;
            }
            SDeviceRequest request;
            request.instance = m_device_instance;
            request.device = m_device_test_generation;
            const bool admitted = m_prep.devices().control(EControl::retire, request) == EDeviceOutcome::success;
            MV_LOG(info, "Vulkan device fixture retire admitted {} instance {} device {}", admitted, request.instance, request.device);
            m_test_ok &= admitted;
            m_test = admitted ? ETest::device_retire : ETest::using_access;
            if (!admitted) m_prep.return_access();
            continuation = true;
            break;
        }
        case ETest::device_retire:
        {
            SDeviceResult device;
            if (!m_prep.devices().take_result(device)) break;
            device_fixture_result(device);
            m_test_ok &= (device.failure.outcome == EDeviceOutcome::success) && !device.generation && device.cleanup_complete;
            m_test_ok &= device.old_retired && (device.previous == m_device_test_generation);
            m_prep.return_access();
            m_test = ETest::using_access;
            continuation = true;
            break;
        }
        case ETest::acquiring:
        {
            if (m_prep.m_access_phase == CPrepPeer::EAccessPhase::held)
            {
                m_test_ok = m_prep.query(&query_access, nullptr);
                m_prep.return_access();
                m_test = ETest::using_access;
                continuation = true;
            }
            else if (m_prep.m_access_phase == CPrepPeer::EAccessPhase::idle)
            {
                m_test_ok = false;
                m_test = ETest::replying;
                continuation = true;
            }
            break;
        }
        case ETest::auditing_shutdown:
        {
            audit_shutdown(continuation);
            break;
        }
        case ETest::auditing_current:
        case ETest::auditing_refresh:
        case ETest::auditing_none:
        {
            audit_result(continuation);
            break;
        }
        case ETest::baseline_current:
        case ETest::baseline_refresh:
        {
            baseline_result(continuation);
            break;
        }
        case ETest::baseline_retry:
        {
            SBaselineResult saved;
            if (!m_prep.baseline().take_result(saved)) break;
            m_test_ok &= (saved.outcome == EAuditOutcome::success) && (saved.save == EBaselineSave::saved) &&
                saved.save_admitted && saved.cleanup_complete && m_prep.baseline().status().saved_equivalent;
            m_prep.return_access();
            m_test = ETest::using_access;
            continuation = true;
            break;
        }
        case ETest::using_access:
        {
            if (m_prep.m_access_phase != CPrepPeer::EAccessPhase::idle)
            {
                break;
            }
            const std::uint64_t instance = m_device_test_purposes ? m_device_instance : m_prep.m_generation;
            const bool retiring = m_prep.control(EControl::retire, instance, {}) == EOutcome::success;
            m_test_ok &= retiring;
            m_test = retiring ? ETest::retiring : ETest::replying;
            continuation = true;
            break;
        }
        case ETest::retiring:
        {
            if (!m_prep.take_result(result)) break;
            m_test_ok &= (result.outcome == EOutcome::success) && !result.generation && result.old_retired;
            m_test = ETest::replying;
            continuation = true;
            break;
        }
        case ETest::replying:
        {
            modules::RunTestsResult reply;
            reply.module = module_ids::rendering;
            reply.status = m_test_ok ? modules::ETestRunStatus::success : modules::ETestRunStatus::failed;
            reply.passed = m_test_ok ? 1u : 0u;
            reply.failed = m_test_ok ? 0u : 1u;
            const modules::ESubmission sent = m_communication.submit(
                { modules::SDestination::EKind::connection, {}, m_test_client }, threading::make_pod_message(m_test_slot, reply));
            if (sent == modules::ESubmission::busy) break;
            m_test = ETest::idle;
            return (sent == modules::ESubmission::accepted) || (sent == modules::ESubmission::no_pipe) ||
                (sent == modules::ESubmission::closed);
        }
    }
    return true;
}

}   //  namespace rendering::vulkan
