
//  Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
//  License: MIT (see LICENSE file in repository root)
//
//  File:    window_x11.cpp
//  Authors: Ritchie Brannan / OpenAI Codex
//  Date:    17 Dec 26
//
//  Host-owned X11 window lifetime, asynchronous establishment and observation.

#include "platform/platform_defines.hpp"
#if MV_PLATFORM_LINUX
#include "native/window.hpp"
#include "native/x11/input_x11.hpp"
#include "runtime/platform_runtime.hpp"
#include "platform/threading/awake_clock.hpp"
#include <cerrno>
#include <cstdlib>
#include <new>
#include <poll.h>
#include <sys/random.h>
#include <xcb/xcb.h>
#include <xcb/xcbext.h>

namespace platform::native
{

using namespace windows;

enum EAtom : unsigned
{
    protocols, delete_window, wm_state, title, utf8, type, normal, identity, supported, desktop, workarea,
    request_frame, frame, state, fullscreen, hidden, horizontal, vertical, atom_count
};

static constexpr const char* k_names[atom_count]{
    "WM_PROTOCOLS", "WM_DELETE_WINDOW", "WM_STATE", "_NET_WM_NAME", "UTF8_STRING",
    "_NET_WM_WINDOW_TYPE", "_NET_WM_WINDOW_TYPE_NORMAL", "_MORPHIC_WINDOW_ID", "_NET_SUPPORTED",
    "_NET_CURRENT_DESKTOP", "_NET_WORKAREA", "_NET_REQUEST_FRAME_EXTENTS", "_NET_FRAME_EXTENTS",
    "_NET_WM_STATE", "_NET_WM_STATE_FULLSCREEN", "_NET_WM_STATE_HIDDEN",
    "_NET_WM_STATE_MAXIMIZED_HORZ", "_NET_WM_STATE_MAXIMIZED_VERT"
};

enum class EStage { atoms, placement, estimate, observing, sampling, capture };

struct SWindowBackend
{
    SX11Input input;
    SX11Capture capture;
    SX11Focus focus;
    bool prefer_refresh{};
    xcb_connection_t* connection{};
    xcb_generic_event_t* event{};
    xcb_generic_error_t* reply_error{};
    xcb_atom_t atoms[atom_count]{};
    unsigned sequences[atom_count]{}, count{}, next{};
    void* replies[atom_count]{};
    EStage stage{};
    std::uint32_t left{}, top{}, width{}, height{}, decorations_x{}, decorations_y{};
    bool expired{}, interrupted{}, managed_state{}, try_full{}, dirty{}, estimate_ready{}, estimating{};
    xcb_window_t previous{};
    unsigned identity_sequence{}, map_sequence{};

    void reset() noexcept
    {
        for (unsigned i = 0u; i < next; ++i)
        {
            std::free(replies[i]);
            replies[i] = nullptr;
        }
        count = next = 0u;
    }

    void property(const xcb_window_t target, const EAtom name, const unsigned words) noexcept
    {
        sequences[count++] = xcb_get_property(connection, false, target, atoms[name],
            XCB_GET_PROPERTY_TYPE_ANY, 0u, words).sequence;
    }

    const std::uint32_t* words(const unsigned slot, const xcb_atom_t expected, const unsigned length) const noexcept
    {
        const auto* const reply = static_cast<const xcb_get_property_reply_t*>(replies[slot]);
        if ((reply->type != expected) || (reply->format != 32u) || reply->bytes_after ||
            (reply->value_len != length))
        {
            return nullptr;
        }
        return static_cast<const std::uint32_t*>(xcb_get_property_value(reply));
    }

    bool contains(const unsigned slot, const EAtom name) const noexcept
    {
        const auto* const reply = static_cast<const xcb_get_property_reply_t*>(replies[slot]);
        const std::uint32_t* const values = words(slot, XCB_ATOM_ATOM, reply->value_len);
        if (!values) return false;
        for (unsigned i = 0u; i < reply->value_len; ++i)
        {
            if (values[i] == atoms[name]) return true;
        }
        return false;
    }
};

static bool failure(SWindow& window, const EWindowDomain domain, const EWindowOperation operation,
    const std::uint32_t code) noexcept
{
    window.domain = domain;
    window.operation = operation;
    window.error = code;
    return false;
}

static bool healthy(SWindow& window) noexcept
{
    const int code = xcb_connection_has_error(window.backend->connection);
    return !code || failure(window, EWindowDomain::connection, window.operation, code);
}

static services::EServiceStatus create(SWindow& window) noexcept
{
    using services::EServiceStatus;
    window.kind = ENativeWindow::x11;
    window.operation = EWindowOperation::connect;
    const char* const display = std::getenv("DISPLAY");
    if (!display || !*display)
    {
        window.domain = EWindowDomain::connection;
        return EServiceStatus::unavailable;
    }
    const std::size_t length = std::strlen(display);
    const std::size_t size = sizeof(SWindowBackend) + length + 1u;
    if ((length >= (UINT32_MAX - sizeof(SWindowBackend))) ||
        !window.storage.reallocate(size, size, 16u))
    {
        return EServiceStatus::allocation_failed;
    }
    window.backend = ::new (window.storage.data()) SWindowBackend{};
    SWindowBackend& b = *window.backend;
    char* const copy = reinterpret_cast<char*>(window.backend + 1);
    std::memcpy(copy, display, (length + 1u));
    SX11Window& x = window.x11;
    x.display = copy;
    x.length = static_cast<std::uint32_t>(length);
    int screen{};
    b.connection = xcb_connect(copy, &screen);
    if (!b.connection)
    {
        return EServiceStatus::allocation_failed;
    }
    if (!healthy(window))
    {
        return (window.error == XCB_CONN_CLOSED_MEM_INSUFFICIENT) ?
            EServiceStatus::allocation_failed : EServiceStatus::unavailable;
    }
    xcb_screen_iterator_t it = xcb_setup_roots_iterator(xcb_get_setup(b.connection));
    for (int i = 0; (i < screen) && it.rem; ++i) xcb_screen_next(&it);
    if (!it.rem || (screen < 0))
    {
        return EServiceStatus::unavailable;
    }
    x.screen = static_cast<std::uint32_t>(screen);
    x.root = it.data->root;
    x.visual = it.data->root_visual;
    window.wait_source = { threading::EOwnerWaitSourceKind::readable_descriptor,
        xcb_get_file_descriptor(b.connection), 0u };
    window.work_pending = true;
    return EServiceStatus::success;
}

static bool flush(SWindow& window) noexcept
{
    const int result = xcb_flush(window.backend->connection);
    return healthy(window) && ((result > 0) || failure(window, EWindowDomain::connection, window.operation, 0u));
}

static bool prepare_client(SWindow& window) noexcept
{
    SWindowBackend& b = *window.backend;
    SX11Window& x = window.x11;
    window.operation = EWindowOperation::identity;
    ssize_t bytes{};
    do
    {
        bytes = getrandom(x.identity, sizeof(x.identity), 0);
    }
    while ((bytes < 0) && (errno == EINTR) && !window.runtime->acquisition_stopping());
    if ((bytes != sizeof(x.identity)) || !x.identified())
    {
        return failure(window, EWindowDomain::platform, window.operation, ((bytes < 0) ? errno : 0));
    }
    window.operation = EWindowOperation::create;
    x.client = xcb_generate_id(b.connection);
    if (!healthy(window)) return false;
    if (window.runtime->acquisition_stopping())
    {
        return true;
    }
    const std::uint32_t mask = XCB_EVENT_MASK_STRUCTURE_NOTIFY | XCB_EVENT_MASK_FOCUS_CHANGE |
        XCB_EVENT_MASK_PROPERTY_CHANGE;
    xcb_create_window(b.connection, XCB_COPY_FROM_PARENT, x.client, x.root, 0, 0, 1, 1, 0,
        XCB_WINDOW_CLASS_INPUT_OUTPUT, x.visual, XCB_CW_EVENT_MASK, &mask);
    const auto set = [&](const xcb_atom_t name, const xcb_atom_t kind, const std::uint8_t format,
        const unsigned size, const void* const value)
    {
        return xcb_change_property(b.connection, XCB_PROP_MODE_REPLACE, x.client, name, kind, format, size, value);
    };
    static constexpr char name[] = "Morphic Engine", classes[] = "morphic\0Morphic";
    set(XCB_ATOM_WM_NAME, XCB_ATOM_STRING, 8u, (sizeof(name) - 1u), name);
    set(b.atoms[title], b.atoms[utf8], 8u, (sizeof(name) - 1u), name);
    set(XCB_ATOM_WM_CLASS, XCB_ATOM_STRING, 8u, sizeof(classes), classes);
    set(b.atoms[type], XCB_ATOM_ATOM, 32u, 1u, &b.atoms[normal]);
    set(b.atoms[protocols], XCB_ATOM_ATOM, 32u, 1u, &b.atoms[delete_window]);
    const std::uint32_t hints[9]{ 3u, 1u, 1u }; // InputHint, StateHint, NormalState.
    set(XCB_ATOM_WM_HINTS, XCB_ATOM_WM_HINTS, 32u, 9u, hints);
    b.identity_sequence = set(b.atoms[identity], XCB_ATOM_CARDINAL, 32u, 4u, x.identity).sequence;
    return true;
}

static void refresh(SWindow& window) noexcept
{
    SWindowBackend& b = *window.backend;
    const SX11Window& x = window.x11;
    b.interrupted = b.dirty = false;
    b.focus.stale = false;
    b.prefer_refresh = false;
    window.desktop_waiting = true;
    b.sequences[b.count++] = xcb_get_window_attributes(b.connection, x.client).sequence;
    b.sequences[b.count++] = xcb_get_geometry(b.connection, x.client).sequence;
    b.sequences[b.count++] = xcb_translate_coordinates(b.connection, x.client, x.root, 0, 0).sequence;
    b.sequences[b.count++] = xcb_get_input_focus(b.connection).sequence;
    b.property(x.client, wm_state, 2u);
    b.property(x.client, state, 256u);
    b.property(x.client, identity, 4u);
}

static bool map_client(SWindow& window, const std::uint64_t now) noexcept
{
    SWindowBackend& b = *window.backend;
    const xcb_window_t id = window.x11.client;
    window.operation = EWindowOperation::map;
    b.estimating = b.expired = false;
    window.wake_at_ns = UINT64_MAX;
    const std::uint32_t width = b.width - b.decorations_x;
    const std::uint32_t height = b.height - b.decorations_y;
    const std::uint32_t units = std::min(80u, std::min((width >> 4u), (height / 9u)));
    const std::uint32_t w = units ? (units << 4u) : std::min(width, 16u);
    const std::uint32_t h = units ? (units * 9u) : std::min(height, 9u);
    const std::uint32_t geometry[]{ (b.left + ((width - w) >> 1u)), (b.top + ((height - h) >> 1u)), w, h };
    xcb_configure_window(b.connection, id, (XCB_CONFIG_WINDOW_X | XCB_CONFIG_WINDOW_Y |
        XCB_CONFIG_WINDOW_WIDTH | XCB_CONFIG_WINDOW_HEIGHT), geometry);
    const std::uint32_t hints[18]{ (1u << 3u), 0u, 0u, w, h }; // PSize, manager chooses position.
    xcb_change_property(b.connection, XCB_PROP_MODE_REPLACE, id, XCB_ATOM_WM_NORMAL_HINTS,
        XCB_ATOM_WM_SIZE_HINTS, 32u, 18u, hints);
    if (b.try_full)
    {
        xcb_change_property(b.connection, XCB_PROP_MODE_REPLACE, id, b.atoms[state],
            XCB_ATOM_ATOM, 32u, 1u, &b.atoms[fullscreen]);
        window.wake_at_ns = now + std::min(UINT64_C(750000000), (window.remaining_ns >> 2u));
    }
    b.managed_state = false;
    b.map_sequence = xcb_map_window(b.connection, id).sequence;
    b.stage = EStage::observing;
    refresh(window);
    return flush(window);
}

static bool observe(SWindow& window) noexcept
{
    SWindowBackend& b = *window.backend;
    const auto* const attributes = static_cast<const xcb_get_window_attributes_reply_t*>(b.replies[0]);
    const auto* const geometry = static_cast<const xcb_get_geometry_reply_t*>(b.replies[1]);
    const auto* const origin = static_cast<const xcb_translate_coordinates_reply_t*>(b.replies[2]);
    const auto* const focus = static_cast<const xcb_get_input_focus_reply_t*>(b.replies[3]);
    const std::uint32_t* const manager = b.words(4u, b.atoms[wm_state], 2u);
    const std::uint32_t* const id = b.words(6u, XCB_ATOM_CARDINAL, 4u);
    if (!id || std::memcmp(id, window.x11.identity, sizeof(window.x11.identity)))
    {
        return failure(window, EWindowDomain::protocol, EWindowOperation::identity, 0u);
    }
    if ((attributes->visual != window.x11.visual) || (geometry->root != window.x11.root))
    {
        return failure(window, EWindowDomain::protocol, EWindowOperation::geometry, 0u);
    }
    //  Remapping requires fresh attributes and geometry. Other changes
    //  schedule a follow-up without starving publication during live resize.
    if (b.interrupted || b.expired) return true;
    const bool iconic = (manager && (manager[0] == 3u)) || b.contains(5u, hidden);
    const bool shown = attributes->map_state == XCB_MAP_STATE_VIEWABLE;
    const auto* const states = static_cast<const xcb_get_property_reply_t*>(b.replies[5]);
    const bool known = (states->type == XCB_ATOM_NONE) || b.words(5u, XCB_ATOM_ATOM, states->value_len);
    const bool full = b.contains(5u, fullscreen);
    SWindowObservation value = window.runtime->observation();
    value.visibility = iconic ? EVisibility::minimised : (shown ? EVisibility::shown : EVisibility::hidden);
    value.focus = (focus->focus == window.x11.client) ? EObservation::yes : EObservation::no;
    value.maximised_x = b.contains(5u, horizontal) ? EObservation::yes : EObservation::no;
    value.maximised_y = b.contains(5u, vertical) ? EObservation::yes : EObservation::no;
    value.pixel_width = geometry->width;
    value.pixel_height = geometry->height;
    value.extent_valid = 1u;
    if (!iconic && shown)
    {
        value.origin_valid = origin->same_screen;
        value.origin_x = origin->dst_x;
        value.origin_y = origin->dst_y;
    }
    value.mode = full ? EWindowMode::fullscreen_windowed : EWindowMode::windowed;
    if (!known)
    {
        value.mode = EWindowMode::unknown;
        value.maximised_x = value.maximised_y = EObservation::unknown;
    }
    if (!window.established)
    {
        if (!known || (!shown && !iconic) || (b.try_full != full))
        {
            return true;
        }
        //  A manager must take responsibility (WM_STATE) and rewrite
        //  _NET_WM_STATE after MapWindow. Our own pre-map hint is insufficient.
        if (full && (!manager || ((manager[0] != 1u) && (manager[0] != 3u)) || !b.managed_state))
        {
            return true;
        }
        window.creation.established = value.mode;
        window.creation.fallback = window.creation.requested != value.mode;
        window.established = true;
        window.wake_at_ns = UINT64_MAX;
    }
    window.runtime->native_observation(value);
    window.runtime->input_focus(b.focus.eligible((value.focus == EObservation::yes), (shown && !iconic)));
    return true;
}

static void cancel_sample(SWindow& window) noexcept
{
    SWindowBackend& b = *window.backend;
    for (unsigned i = b.next; i < b.count; ++i)
    {
        if (b.replies[i]) std::free(b.replies[i]);
        else if ((i != b.next) || !b.reply_error) xcb_discard_reply(b.connection, b.sequences[i]);
        b.replies[i] = nullptr;
    }
    std::free(b.reply_error);
    b.reply_error = nullptr;
    b.reset();
    b.input.sample = {};
    b.stage = EStage::observing;
    window.desktop_waiting = false;
}

static bool advance(SWindow& window, const std::uint64_t now) noexcept
{
    SWindowBackend& b = *window.backend;
    const SX11Window& x = window.x11;
    switch (b.stage)
    {
        case EStage::atoms:
        {
            for (unsigned i = 0u; i < atom_count; ++i)
            {
                b.atoms[i] = static_cast<const xcb_intern_atom_reply_t*>(b.replies[i])->atom;
            }
            b.reset();
            b.stage = EStage::placement;
            b.property(x.root, supported, 4096u);
            b.property(x.root, desktop, 1u);
            b.property(x.root, workarea, 1024u);
            b.sequences[b.count++] = xcb_get_geometry(b.connection, x.root).sequence;
            return flush(window);
        }
        case EStage::placement:
        {
            const auto* const root = static_cast<const xcb_get_geometry_reply_t*>(b.replies[3]);
            b.width = root->width;
            b.height = root->height;
            const std::uint32_t* const index = b.words(1u, XCB_ATOM_CARDINAL, 1u);
            const auto* const areas = static_cast<const xcb_get_property_reply_t*>(b.replies[2]);
            const std::uint32_t* const data = b.words(2u, XCB_ATOM_CARDINAL, areas->value_len);
            if (data && !(areas->value_len & 3u) && ((index ? *index : 0u) < (areas->value_len >> 2u)))
            {
                const std::uint32_t* const area = data + (index ? (*index << 2u) : 0u);
                if (area[2] && area[3] && (area[0] < b.width) && (area[1] < b.height) &&
                    (area[2] <= (b.width - area[0])) && (area[3] <= (b.height - area[1])))
                {
                    b.left = area[0];
                    b.top = area[1];
                    b.width = area[2];
                    b.height = area[3];
                }
            }
            b.try_full = (window.creation.requested == EWindowMode::fullscreen_windowed) &&
                b.contains(0u, state) && b.contains(0u, fullscreen);
            b.estimating = b.contains(0u, request_frame);
            b.reset();
            if (!prepare_client(window)) return false;
            if (window.runtime->acquisition_stopping())
            {
                return true;
            }
            if (!b.estimating)
            {
                return map_client(window, now);
            }
            xcb_client_message_event_t message{};
            message.response_type = XCB_CLIENT_MESSAGE;
            message.window = x.client;
            message.format = 32u;
            message.type = b.atoms[request_frame];
            xcb_send_event(b.connection, false, x.root,
                (XCB_EVENT_MASK_SUBSTRUCTURE_REDIRECT | XCB_EVENT_MASK_SUBSTRUCTURE_NOTIFY),
                reinterpret_cast<const char*>(&message));
            b.stage = EStage::estimate;
            window.wake_at_ns = now + std::min(UINT64_C(100000000), (window.remaining_ns >> 3u));
            return flush(window);
        }
        case EStage::estimate:
        {
            const std::uint32_t* const extent = b.words(0u, XCB_ATOM_CARDINAL, 4u);
            if (!b.expired && extent && (extent[0] < b.width) && (extent[1] < (b.width - extent[0])) &&
                (extent[2] < b.height) && (extent[3] < (b.height - extent[2])))
            {
                b.decorations_x = extent[0] + extent[1];
                b.decorations_y = extent[2] + extent[3];
            }
            b.reset();
            return map_client(window, now);
        }
        case EStage::capture:
        {
            const unsigned error = b.capture.settle(window, b.connection, b.replies[0]);
            b.reset();
            b.stage = EStage::observing;
            window.desktop_waiting = false;
            return !error || failure(window, EWindowDomain::protocol, EWindowOperation::dispatch, error);
        }
        case EStage::sampling:
        {
            const SX11Sample& sample = b.input.sample;
            if (sample.valid(window.runtime->desktop_epoch()) && window.runtime->desktop_cutover_pending())
            {
                runtime::SInputObservation baseline;
                if (sample.actions && !b.input.baseline(window, b.replies[0], b.replies[1], baseline))
                {
                    window.runtime->desktop_failure();
                }
                else window.runtime->desktop_quiet(baseline, sample.epoch);
            }
            cancel_sample(window);
            return true;
        }
        case EStage::observing:
        {
            window.desktop_waiting = false;
            const bool result = observe(window);
            b.reset();
            return result;
        }
    }
    return false;
}

static bool event(SWindow& window, const xcb_generic_event_t& incoming) noexcept
{
    SWindowBackend& b = *window.backend;
    const xcb_window_t client = window.x11.client;
    const unsigned kind = incoming.response_type & 127u;
    if (!kind)
    {
        const auto& error = reinterpret_cast<const xcb_generic_error_t&>(incoming);
        const EWindowOperation operation = (error.full_sequence == b.identity_sequence) ? EWindowOperation::identity :
            ((error.full_sequence == b.map_sequence) ? EWindowOperation::map : window.operation);
        return failure(window, EWindowDomain::protocol, operation, error.error_code);
    }
    //  Structure and property changes come from the server. Synthetic
    //  ConfigureNotify is legitimate for top-level moves after reparenting.
    if ((incoming.response_type & 128u) && (kind != XCB_CLIENT_MESSAGE) && (kind != XCB_CONFIGURE_NOTIFY))
    {
        return true;
    }
    if ((kind == XCB_GE_GENERIC) || (kind == b.input.xkb_event))
    {
        if ((window.attachment == EDesktopAttachment::complete) &&
            (window.desktop_status == services::EServiceStatus::success) && !b.input.event(window, &incoming, b.connection))
        {
            window.runtime->desktop_failure();
        }
        if (b.input.recovering)
        {
            if (b.stage == EStage::sampling) cancel_sample(window);
            //  A window batch can still be outstanding. Send the old mask
            //  clears before parking for its replies.
            return flush(window);
        }
        return true;
    }
    if (kind == XCB_CLIENT_MESSAGE)
    {
        const auto& message = reinterpret_cast<const xcb_client_message_event_t&>(incoming);
        const bool candidate = (message.window == client) || (b.previous && (message.window == b.previous));
        if (candidate && (message.format == 32u) && (message.type == b.atoms[protocols]) &&
            (message.data.data32[0] == b.atoms[delete_window]))
        {
            window.runtime->native_close();
        }
        return true;
    }
    if (kind == XCB_PROPERTY_NOTIFY)
    {
        const auto& property = reinterpret_cast<const xcb_property_notify_event_t&>(incoming);
        if (property.window != client) return true;
        if (b.estimating && (property.atom == b.atoms[frame])) b.estimate_ready = true;
        if ((property.atom != b.atoms[state]) && (property.atom != b.atoms[wm_state]) &&
            (property.atom != b.atoms[identity]))
        {
            return true;
        }
        if ((property.atom == b.atoms[state]) && (b.stage == EStage::observing) &&
            ((incoming.full_sequence - b.map_sequence) < 0x80000000u))
        {
            b.managed_state = true;
        }
    }
    else if ((kind == XCB_FOCUS_IN) || (kind == XCB_FOCUS_OUT))
    {
        const auto& focus = reinterpret_cast<const xcb_focus_in_event_t&>(incoming);
        if (focus.event != client) return true;
        if (b.focus.interrupt((kind == XCB_FOCUS_IN), focus.mode, focus.detail))
        {
            window.runtime->input_focus(false);
        }
    }
    else
    {
        //  StructureNotify events have the target XID at byte offset 8.
        std::uint32_t target{};
        std::memcpy(&target, (reinterpret_cast<const char*>(&incoming) + 8u), sizeof(target));
        if ((kind == XCB_DESTROY_NOTIFY) && (target == b.previous)) b.previous = XCB_NONE;
        if (target != client) return true;
        if (kind == XCB_DESTROY_NOTIFY)
        {
            return failure(window, EWindowDomain::protocol, EWindowOperation::destroy, XCB_WINDOW);
        }
        if ((kind == XCB_MAP_NOTIFY) || (kind == XCB_UNMAP_NOTIFY)) b.interrupted = true;
        if ((kind == XCB_UNMAP_NOTIFY) && window.established)
        {
            SWindowObservation value = window.runtime->observation();
            value.visibility = EVisibility::hidden;
            window.runtime->native_observation(value);
            window.runtime->input_focus(false);
        }
        if ((kind != XCB_UNMAP_NOTIFY) && (kind != XCB_MAP_NOTIFY) &&
            (kind != XCB_CONFIGURE_NOTIFY) && (kind != XCB_REPARENT_NOTIFY))
        {
            return true;
        }
    }
    b.dirty = true;
    return true;
}

//  Poll both queues after socket reads. Either poll can consume the last
//  readable byte while buffering work for the other queue.
static bool poll(SWindow& window) noexcept
{
    SWindowBackend& b = *window.backend;
    if (!b.event) b.event = xcb_poll_for_event(b.connection);
    if ((b.next < b.count) && !b.replies[b.next] && !b.reply_error)
    {
        //  Hold checked errors like replies so earlier unchecked errors
        //  on the event queue keep their original diagnostic precedence.
        if (xcb_poll_for_reply(b.connection, b.sequences[b.next], &b.replies[b.next], &b.reply_error) &&
            !b.reply_error && !b.replies[b.next])
        {
            return healthy(window) && failure(window, EWindowDomain::protocol, window.operation, 0u);
        }
        if (!b.event) b.event = xcb_poll_for_queued_event(b.connection);
    }
    return healthy(window);
}

static bool dispatch(SWindow& window, const std::uint64_t budget_ns) noexcept
{
    SWindowBackend& b = *window.backend;
    window.work_pending = false;
    std::uint64_t start{};
    if (threading::query_awake_nanoseconds(start).code != threading::EWaitError::none)
    {
        return failure(window, EWindowDomain::platform, EWindowOperation::budget, 0u);
    }
    for (unsigned turn = 0u; ; ++turn)
    {
        if (!poll(window)) return false;
        if (!window.established && window.runtime->acquisition_stopping())
        {
            return true;
        }
        std::uint64_t now{};
        if (threading::query_awake_nanoseconds(now).code != threading::EWaitError::none)
        {
            return failure(window, EWindowDomain::platform, EWindowOperation::budget, 0u);
        }
        const bool reply = (b.next < b.count) && (b.replies[b.next] || b.reply_error);
        //  Consume the timer once even when the server still owes replies.
        //  Settle that batch in sequence before replacing its candidate.
        if (now >= window.wake_at_ns)
        {
            b.expired = true;
            window.wake_at_ns = UINT64_MAX;
        }
        const bool expired = b.expired;
        const bool capture = !b.count && (b.stage == EStage::observing) &&
            ((window.capture == ECaptureOperation::acquire) || (window.capture == ECaptureOperation::release));
        const bool sample = !b.count && (b.stage == EStage::observing) && !expired &&
            (!b.dirty || !b.prefer_refresh) && window.runtime->desktop_cutover_pending();
        const bool selection_wait = (window.attachment == EDesktopAttachment::preparing) && b.input.selected;
        const bool start_batch = !selection_wait && !b.count && (capture || sample || (b.stage == EStage::atoms) ||
            (b.estimating && (expired || b.estimate_ready)) ||
            ((b.stage == EStage::observing) && (expired || b.dirty)));
        const bool retiring = window.attachment == EDesktopAttachment::retiring;
        const bool preparing = !b.count && (window.attachment == EDesktopAttachment::preparing);
        if (!reply && !b.event && !start_batch && !preparing && !retiring && !b.input.keys.commit.pending())
        {
            return true;
        }
        if (x11_yield(turn, (now - start), budget_ns))
        {
            window.work_pending = true;
            return true;
        }
        //  Complete the current press before any later event or reply.
        if (!retiring && b.input.keys.commit.pending())
        {
            b.input.drain(window);
            continue;
        }
        if (capture)
        {
            if (!window.runtime->begin_capture()) continue;
            b.stage = EStage::capture;
            window.desktop_waiting = true;
            b.sequences[b.count++] = b.capture.begin(window, b.connection, b.input.pointer);
            if (!flush(window)) return false;
            continue;
        }
        //  Finish a window reply batch before polling desktop replies.
        //  Either poll can move socket traffic into XCB's internal queues.
        if (preparing || retiring)
        {
            if (retiring && (b.stage == EStage::sampling)) cancel_sample(window);
            if (b.input.advance(window, b.connection))
            {
                if (!flush(window)) return false;
                continue;
            }
            if (!healthy(window)) return false;
            if (!b.event) b.event = xcb_poll_for_queued_event(b.connection);
            if (!b.event && !start_batch) return true;
            //  Preserve the first post-selection notification until its
            //  owner is ready. No refresh can start behind the held event.
            //  The selection reply alone now wakes the Host.
            if (selection_wait && b.event && !x11_before(b.event->full_sequence, b.input.xi_selection) &&
                ((b.event->response_type == XCB_GE_GENERIC) || (b.event->response_type == b.input.xkb_event)))
            {
                return true;
            }
        }
        if (b.event && !start_batch && (!reply || x11_before(b.event->full_sequence, b.sequences[b.next])))
        {
            const bool success = event(window, *b.event);
            std::free(b.event);
            b.event = nullptr;
            if (!success) return false;
        }
        else if (reply)
        {
            if (b.reply_error && (b.stage == EStage::capture))
            {
                //  A failed grab denies just that command. An error on
                //  the fence also orders the earlier checked ungrab.
                std::free(b.reply_error);
                b.reply_error = nullptr;
            }
            if (b.reply_error)
            {
                if (b.stage == EStage::sampling)
                {
                    if (b.input.sample.epoch == window.runtime->desktop_epoch()) window.runtime->desktop_failure();
                    cancel_sample(window);
                    continue;
                }
                return failure(window, EWindowDomain::protocol, window.operation, b.reply_error->error_code);
            }
            ++b.next;
            if ((b.next == b.count) && !advance(window, now))
            {
                return false;
            }
        }
        else if (sample)
        {
            const std::uint64_t epoch = window.runtime->desktop_epoch();
            if (!window.runtime->desktop_cutover_pending())
            {
                continue;
            }
            b.stage = EStage::sampling;
            b.prefer_refresh = true;
            window.desktop_waiting = true;
            b.count = b.input.begin_sample(b.connection, window.x11.client, epoch,
                window.runtime->desktop_needs_baseline(), b.sequences);
            if (!flush(window)) return false;
        }
        else if (b.stage == EStage::atoms)
        {
            window.operation = EWindowOperation::create;
            for (const char* const name : k_names)
            {
                b.sequences[b.count++] = xcb_intern_atom(b.connection, false,
                    static_cast<std::uint16_t>(std::strlen(name)), name).sequence;
            }
            if (!flush(window)) return false;
        }
        else if (b.estimating)
        {
            if (expired)
            {
                if (!map_client(window, now)) return false;
            }
            else
            {
                b.property(window.x11.client, frame, 4u);
                if (!flush(window)) return false;
            }
        }
        else if (expired)
        {
            //  Discard the unconfirmed candidate. A fresh ordinary client
            //  avoids accepting a delayed manager response to the old hint.
            //  Retain the old XID through its ordered DestroyNotify so
            //  already queued close intent survives candidate replacement.
            b.previous = window.x11.client;
            xcb_destroy_window(b.connection, b.previous);
            b.try_full = false;
            if (!prepare_client(window)) return false;
            if (window.runtime->acquisition_stopping())
            {
                return true;
            }
            if (!map_client(window, now)) return false;
        }
        else
        {
            window.operation = EWindowOperation::geometry;
            refresh(window);
            if (!flush(window)) return false;
        }
    }
}

static bool destroy(SWindow& window) noexcept
{
    if (window.backend)
    {
        SWindowBackend& b = *window.backend;
        std::free(b.event);
        std::free(b.reply_error);
        for (void* const reply : b.replies) std::free(reply);
        b.input.release();
        //  The dedicated connection uses DestroyAll close-down mode.
        //  Disconnect also releases unread replies and queued events.
        if (b.connection) xcb_disconnect(b.connection);
        b.~SWindowBackend();
        window.backend = nullptr;
        window.storage.deallocate();
        window.x11 = {};
    }
    return true;
}

static bool readable(const SWindow& window) noexcept
{
    pollfd source{ window.wait_source.descriptor, POLLIN, 0 };
    return ::poll(&source, 1u, 0) != 0;
}

const SWindowAdapter& window_adapter() noexcept
{
    static const SWindowAdapter adapter{ &create, &dispatch, &destroy, nullptr, &readable, true, true };
    return adapter;
}

}   //  namespace platform::native
#endif
