# Linux Host waiting and the first X11 window

**LP03 and LP04 · Design record · 16 December 2026**

The [Linux parity working list](../backlog/linux_parity.md#lp03) tracks progress.
This record distinguishes the implementation at `bff2e67` from decisions made
during investigation. LP03 is implemented and tested with a synthetic source.
LP04 implements the [shared contract](platform_first_window.md#command-and-descriptor-interface),
Windows modes, [asynchronous establishment](platform_first_window.md#registration-readiness-and-queue-pressure)
and [X11 windows](#x11-implementation).

Target native Linux x86-64, GCC and Clang, C++17, Debug and Release. Preserve
headless operation and Windows behaviour except for the agreed shared window
changes. Wayland and SteamOS are outside this design.

## Scope for implementation

- **LP03** ends when Host can service a borrowed source alongside engine
  wakeups. A synthetic source can demonstrate this independently of XCB.
- **LP04** ends with a Host consumer able to create, observe, use and retire a
  real X11 window. Include the shared contract changes, Windows support and
  updates to affected consumers and fixtures. A second XCB client can verify
  the native descriptor without a Vulkan surface.
- **Later work** includes display inventory and scaling (LP05), desktop input
  acquisition (LP06) and Linux Vulkan presentation (LP08–09). These facilities
  inform the boundaries below. None is a prerequisite for LP03 or LP04.

The register summarises the decisions. Preserve the behaviour and lifetime
guarantees described below. Existing engine interfaces can change to serve
both platforms. Names, layout, internal states, adapter signatures, the order
of independent native requests, tuning and test organisation remain open to
the implementer. There is no need to model each step below as a separate API.

## Decision register

| Decision | Agreed direction |
|---|---|
| 1 and 4. [X11 dependency](#xcb-and-build-boundaries) | Link system XCB directly and privately. Connect on demand. |
| 2. [Linux owner wait](#wake-ordering-and-fair-dispatch) | One persistent `eventfd` per owner wait with `ppoll`. Keep general futex waits. |
| 3. [Native source](#wait-source-and-ownership) | Successful progress lends Host one typed source with a generation until owner re-entry. |
| 5. [Preparation](#establishment-use-and-retirement) | Allow immediate or asynchronous establishment. One dispatch operation serves both preparation and established use. |
| 6a. [Placement](#initial-sizing-and-placement) and [mode](#initial-window-mode) | Support decoration estimates, ordinary and full-screen windowed creation, and explicitly reported windowed fallback. |
| 6b. [Public state](#portable-geometry-and-drawability) and [notifications](#publication-and-notification-interests) | Retain geometry independently of drawability. Report DPI and source, initially 96 DPI on Linux. Use one counter for two 64-bit revisions and filter by interest. |
| 7. [Connections](#x11-connection-ownership) and [descriptor](#borrowed-native-descriptor) | One Platform event connection per window lifetime. Independent clients use the captured display name and verify a fresh 128-bit window identity. |
| 8. [Failure and retirement](#failure-cancellation-and-recovery) | Contain preparation failures within acquisition. Unexpected loss of an established window or its event connection starts controlled engine shutdown. |
| 9. [Unresponsive server](#unresponsive-x-server) | Use cooperative Host-thread dispatch. A blocked XCB call can stall Host and shutdown indefinitely. |

## Findings at the baseline

### Foundation and Host

| Facility | Windows | Linux |
|---|---|---|
| [Wait words](../../foundation/platform/threading/wait_word.cpp) | `WaitOnAddress` with finite millisecond timeouts | Private futexes, absolute `FUTEX_WAIT_BITSET_PRIVATE` deadlines for timed waits |
| [Awake deadlines](../../foundation/platform/threading/wait_deadline.hpp) | `QueryUnbiasedInterruptTimePrecise` | `CLOCK_MONOTONIC`, which excludes suspend |
| [Performance counter](../../foundation/platform/system/performance_counter.cpp) | QPC | `CLOCK_MONOTONIC_RAW`, separate from deadline arithmetic |
| [Thread identity](../../foundation/platform/threading/native_thread_id.cpp) and [lifetime](../../foundation/platform/threading/thread_lifetime.cpp) | Native thread ID, `_beginthreadex` and join | `SYS_gettid`, `pthread_create` and `pthread_join` |
| [Owner wait](../../foundation/platform/threading/owner_wait.cpp) | Manual-reset event and `MsgWaitForMultipleObjectsEx` with `MWMO_INPUTAVAILABLE` | Atomic pending state and futex parking. Native waits return `unsupported`. |

[Host](../../host/runtime/host.cpp) begins a cycle before checking durable work,
runs a fair turn and then calls `wait_for_work`. The [120 Hz cadence](../../host/runtime/host_cadence.hpp)
stays anchored across early wakes and skips missed periods. Earlier applicable
deadlines shorten the wait. See the [timed wait contract](host_timed_wait.md)
and [Linux clock definitions](https://man7.org/linux/man-pages/man2/clock_gettime.2.html).

Related Linux observations for LP02 and LP13 include [thread naming](../../foundation/platform/threading/thread_naming.cpp)
via `prctl` and [priority hints](../../foundation/platform/threading/thread_priority.cpp)
for normal and realtime scheduling only. [Process priority adjustment](../../foundation/platform/system/process_priority.cpp)
is unsupported and [debugger attachment detection](../../foundation/platform/system/debugger.cpp)
returns false. None blocks the combined wait.

[Endpoint activation](../../host/runtime/host_endpoints.cpp) reserves the sole
native owner. The [pumped client](../../host/runtime/execution/pumped_client.cpp)
runs the [module preamble](../../host/runtime/execution/module_preamble.cpp)
on the Host thread. The preamble checks thread identity and native authority,
rejects native ownership by serviced workers and ignores failed callback
progress. At the baseline, [execution progress](../../framework/module/module_execution.hpp)
reports a Boolean `native_events_active`. That suffices for an implicit Windows
queue but cannot identify a Linux descriptor.

### Platform and consumers

The [Platform coordinator](../../platform/module/binding/platform_binding.cpp)
is Host-pumped. Its report child is serviced separately. Loading Platform
creates no window. The [Windows adapter](../../platform/native/windows/window_windows.cpp)
creates, shows and dispatches a window, including maintenance in nested modal
loops. Linux selects the [unsupported adapter](../../platform/native/unsupported/window_unsupported.cpp).

Three assumptions in [Platform](../../platform/runtime/platform_runtime.cpp)
matter for delayed establishment.

- `acquire` assigns controller authority after native creation, and `close_use`
  uses it to trigger closure. Creator cancellation must also clean up a
  partially prepared window.
- `progress_uses` can offer any pending use without a borrow. Hold new offers
  until native establishment. Keep servicing offers already in flight.
- `progress`, `service_async` and [native storage](../../platform/native/window.hpp)
  depend on a handle or class atom. XCB can need dispatch and cleanup before
  either exists. The [borrowed view](../../framework/platform/window.hpp)
  validates Windows handles only.

The existing service supports one live window including closure, up to 32 uses,
a creator with close authority and [provider-scoped availability](../../platform/runtime/window_availability.cpp).
Availability observation can survive window replacement without retaining a
window. [Rendering's Linux window session and surface creation](../../rendering/runtime/vulkan/device/vulkan_window.cpp)
remain unsupported. LP04 can be demonstrated by a Host service consumer
independently of Vulkan.

## LP03 agreed design

**Implementation, 16 December 2026.** [Foundation](host_timed_wait.md#native-integration-and-portability)
implements the typed source and combined wait. [Execution progress](host_pump_foundation.md#execution-boundary)
carries the source by value. The [Host validation record](host_timed_wait.md#lp03-validation--16-december-2026)
covers authenticated failure delivery, replacement and fair dispatch without X11.

### Wait source and ownership

Foundation defines the generic source alongside the owner wait. Framework
carries it by value in execution progress. Platform owns its connection and
reads its event queue. Host validates the borrow and schedules work. Foundation
waits on the descriptor for the duration of the call. Neither Host nor
Foundation reads, duplicates or closes Platform's descriptor.

[`SOwnerWaitSource`](../../foundation/platform/threading/owner_wait.hpp) uses
a kind, signed descriptor and 64-bit generation.

| Kind | Descriptor | Generation | Use |
|---|---:|---:|---|
| `none` | −1 | 0 | Engine work only |
| `owner_queue` | −1 | Nonzero | Windows owner-thread queue |
| `readable_descriptor` | ≥ 0 | Nonzero | Linux descriptor from `xcb_get_file_descriptor`. Zero is valid. |

1. Before re-entering the owner, Host withdraws its prior permission to wait.
   The owner can now retain, replace or release the resource.
2. Only successful, validated progress from the authorised execution can grant
   a fresh borrow. Failure, malformed progress or `none` leaves no source.
   This applies to every callback returning progress, including lifecycle events.
3. Keep one authoritative record in the preamble. The pumped client exposes it
   to Host for the wait. Withdraw it before deactivation, retention or destruction.
   The exclusive owner role survives a gap in the borrow, including during stop.
4. Match any deferred readiness or error to the exact execution instance and
   source generation. Renewing the same source preserves its generation.
   Replacement gets a fresh generation even if Linux reuses the descriptor.
   The window token is independent. Generation checks cannot extend a borrow.

### Wake ordering and fair dispatch

Use a nonblocking, close-on-exec [eventfd](https://man7.org/linux/man-pages/man2/eventfd.2.html)
throughout the Linux owner wait's lifetime, including headless operation.
Worker readiness, completion, capacity returns, notifications and shutdown
share that wake. Keep the pending and released bits authoritative.

1. Publish durable work before setting pending. Every publisher participates in
   the atomic update. Signal the eventfd on the clear-to-pending transition.
2. At cycle start drain the eventfd **before** acknowledging pending, then
   recheck durable state. A racing publication participates in those checks or
   leaves another wake. A delayed write may cause one harmless extra turn.
3. Check release, failure, pending work and the earliest deadline before
   [ppoll](https://man7.org/linux/man-pages/man2/poll.2.html) on the eventfd
   and any borrowed native descriptor. Clear nothing between final checks
   and parking. After interruption recompute remaining
   time from the same awake deadline. Recheck activity before accepting timeout.
   Treat readiness as a hint and service both sources if both have work.
4. Release sticks and wakes the owner. Close the eventfd only after final
   publishers and native joins have settled. Retry interrupted I/O. A saturated
   nonblocking write already has a wake outstanding. Handle genuine failures
   under [decision 8](#failure-cancellation-and-recovery). Never resubmit
   accepted work because signalling failed.

**LP04 integration.** A readable socket and runnable XCB work are separate
observations. Service queued and incoming events, errors and outstanding replies
even when engine work keeps Host awake. Recheck for buffered work after calls
that can read the connection.
[`xcb_poll_for_queued_event`](https://xcb.freedesktop.org/manual/group__XCB__Core__API.html)
removes the event, so process it or retain it for the next turn. Flush required
outgoing work before sleeping. Report `work_pending` if another pass can
progress, including after budget exhaustion. An outstanding reply alone can
wait for readiness or a deadline. Preserve the earliest due work across
callbacks. The [preamble](../../host/runtime/execution/module_preamble.cpp)
keeps the earliest pumped deadline until a due service pass. Each successful
call still needs to renew its source and describe current runnable work.

Preserve fair turns under sustained traffic in either direction. The
[current pass](../../platform/runtime/platform_runtime.cpp#L1199) alternates
priority, budgets 2 ms and 64 commands, and allows native dispatch half the
remaining time up to 500 µs. Windows also limits dispatch to 128 messages.
These are cooperative reference points for X11. Keep ordinary waiting outside
[restriction scopes](host_restriction_maintenance.md) and preserve Windows
queue handling, modal maintenance and durable `WM_QUIT` handling.

## LP04 agreed design

### XCB and build boundaries

[Xlib](https://xorg.freedesktop.org/archive/current/doc/libX11/libX11/libX11.html)
and [XCB](https://xcb.freedesktop.org/manual/group__XCB__Core__API.html) both
expose socket readiness and buffer events. Xlib offers input methods and
convenience functions with more implicit synchronisation and process-wide
error handling. XCB's explicit requests, queued events, replies and errors
fit the Host pump. Platform takes responsibility for window-manager protocols.

Link system `libxcb` directly and privately on Linux wherever the XCB adapter
is built. The adapter builds in `MorphicPlatform`, `MorphicInputPlatform` and
`MorphicTests`. The independent test consumer also uses XCB in the pump
fixtures. [Rendering](linux_x11_vulkan_surfaces.md#private-xcb-verification)
links XCB privately for its independent client. Loading these binaries
requires the shared library even headlessly.
Loading Platform needs no X server. Reconsider dynamic loading if deployment
or CI warrants it. Keep SDK types out of shared
contracts and XCB dependencies out of Foundation, Framework and Host.

- [CMake](../../CMakeLists.txt) extracts Visual Studio source lists. Check
  guarded sources, filters, [fixture parity](../../tests/input_host/check_sources.py),
  [header policy](../../policy/morphic_policy.cfg) for both wait and XCB headers,
  and development dependencies in [Linux CI](../../.github/workflows/linux-ci.yml).
  Refer workstation changes to Morphic Linux Administration.
- Apply the [pre-release contract rules](../../AGENTS.md), including version-1
  layout checks and rebuilt consumers and fixtures. Review the
  [progress size assertion](../../tests/test_suites/ModulePreamble_test_cases.cpp)
  and [window requests and views](../../framework/platform/window.hpp).
  The version-1 creation payload takes 16 bytes. Acquisition and `window_ready`
  each fill the [24-byte request](../../framework/services/service_protocol.hpp).
  Only the creator chooses the mode. Each use chooses interests before readiness.

### Establishment, use and retirement

The following boundaries describe observable behaviour. Windows may complete
native creation in one call. X11 may need several Host turns. One native
dispatch operation handles both outstanding preparation and later events.

| Boundary | What becomes possible |
|---|---|
| Reservation | Start the acquisition budget and reserve the sole window and creator use. A connection may need servicing before a native handle exists. |
| Native establishment | Once the window, identity and initial state are confirmed, Platform can offer the immutable descriptor and accept secondary uses. An initially minimised window can qualify. |
| Prepared borrow | The consumer can access the descriptor, register its notification with Host and send `window_ready`. Retirement obligations already apply. |
| Readiness of each use | Bind and signal current state before completing acquisition. Creator readiness changes [provider availability](../../platform/runtime/window_availability.cpp) to ready. |
| Drawability | Rendering can consider new work subject to lifecycle and surface checks. Losing drawability leaves the borrow valid. |

Provider availability can still report `preparing` between establishment and
creator readiness. It does not gate a valid secondary acquisition by token.
The native preparation state can stay private.

Preserve [ordinary close semantics](../../platform/runtime/window_record.cpp).
Latch a close gesture even during preparation. Repeated requests coalesce.
Only the controller can answer the current sequence. Rejection reopens,
acceptance starts irreversible closing and stale answers have no effect.
Controller departure and Host shutdown bypass the veto.

On closing, stop new uses and retire [borrows](service_borrow_lifetimes.md).
Execution ending alone cannot prove graphics cleanup. Wait for dependent
resources, bindings, retained completions, input, native calls and callbacks
to settle. Withdraw wait permission before destruction. Retain resources
if safe destruction cannot be proved. Replacement gets fresh identities.

### Initial sizing and placement

Support asynchronous decoration estimates where available. Accept that the
[EWMH work area](https://specifications.freedesktop.org/wm/latest-single/)
can span several monitors. LP04 leaves monitor choice to the desktop and
defers RandR and per-monitor fitting on X11 to LP05.

**Suggested ordinary window defaults.** Follow [Windows](platform_first_window.md)
with a decorated, resizable `Morphic Engine` window requesting 1280 × 720 logical
client units. Let the manager place it. For unmanaged use, a centred position
on the selected X screen is sufficient.

Fit proportionally to a valid `_NET_WORKAREA` or root geometry without enlarging.
Where supported, request `_NET_REQUEST_FRAME_EXTENTS` before mapping and allow
a short part of the acquisition budget for `_NET_FRAME_EXTENTS`. Proceed
without an estimate if missing or unusable. Accept manager adjustments and
subsequent resizing. Late estimates need no corrective resize.

### Initial window mode

Support ordinary windowed creation (the default) and full-screen windowed
creation on both platforms. Full-screen windowed is the expected common
case for Locality. It covers the chosen display without decorations or a
display mode change. [Maximisation is distinct](platform_host_pumped_design.md#presentation-state-and-monitor-selection).
Defer explicit monitor selection, interactive switching and exclusive presentation.

Give the controller an immutable result covering the requested mode,
established initial mode and explicit fallback outcome. Later desktop
changes affect only the snapshot. If full-screen is unsupported, declined
or unconfirmed, accept an **established ordinary window** and report the
fallback. Leave time for this within the original budget. An unestablished
window, cancellation or expiry cannot produce success.

**Possible native handling**

- Prepare full-screen before showing the window to avoid a decorated launch.
  On Windows use an undecorated window and the monitor's
  [`rcMonitor`](https://learn.microsoft.com/en-us/windows/win32/api/winuser/ns-winuser-monitorinfo).
  Check the actual client geometry.
- On X11 request [`_NET_WM_STATE_FULLSCREEN`](https://specifications.freedesktop.org/wm/latest-single/)
  before mapping. Look for evidence of manager support and effective state
  after management. Neither reading back the client's own hint nor matching
  a size alone proves acceptance. Without a manager, an ordinary mapped
  window can satisfy fallback. LP04 need not identify the physical monitor.

### Portable geometry and drawability

| Snapshot observation | Meaning |
|---|---|
| Client pixel width and height | Last confirmed native client extent, excluding decorations. This is the authoritative observed size. |
| Logical width and height | Round each pixel dimension × 96 / effective DPI to the nearest integer. Request sizes in logical units. Avoid round-tripping rounded dimensions. |
| Client origin | Signed desktop pixels at the client top-left, with independent origin validity. Use root coordinates on X11. |
| Effective DPI and source | Positive scaling value. Windows uses per-window DPI and source `window`. Linux initially uses 96 and `default_scale`. |
| Current mode | Unknown, windowed or full-screen windowed. Report confirmed state independently of the creation result. |
| Visibility | Unknown, hidden, shown or minimised. |
| Focus and maximisation | A three-state enumeration (unknown, no or yes) for keyboard focus and one for each maximisation axis. |
| Drawability | True only for a confirmed, shown, non-minimised client with current nonzero extent. Rendering separately checks lifecycle, surface and swapchain validity. |

Use positive X right and positive Y down. Keep [pointer coordinates](desktop_input.md)
in signed logical client units at the scale observed. Windows retains Per-Monitor
V2, [per-window DPI](https://learn.microsoft.com/en-us/windows/win32/api/winuser/nf-winuser-getdpiforwindow)
and [DPI change handling](https://learn.microsoft.com/en-us/windows/win32/hidpi/wm-dpichanged).
Report actual geometry after applying the suggested placement. Initial Linux
scaling is 1:1 even on high-density desktops. Revisit effective scaling with LP05.

[Platform](../../platform/runtime/window_record.cpp) retains the last reliable geometry, including its scale. Accept
reliable updates while minimised. Ignore iconic placeholder positions and
zeroes caused solely by minimisation. Distinguish unknown extent and unknown
origin independently from real zeroes. Reconfirm extent on restoration.
Focus loss or occlusion alone leaves drawability unchanged. Focus and input
eligibility are distinct. Windows can report both maximisation axes together.

Update [Rendering admission](../../rendering/runtime/vulkan/session/vulkan_session_owner.cpp)
and [device selection](../../rendering/runtime/vulkan/device/vulkan_device.cpp)
to respect drawability. Keep servicing in-flight work and shutdown. A
[nonzero minimised extent](../../tests/vulkan_audit/device_cases.cpp) is valid
and [Vulkan surface extent](https://docs.vulkan.org/spec/latest/chapters/VK_KHR_surface/wsi.html)
can be zero. Retained window geometry alone cannot authorise presentation.

### Publication and notification interests

Publish one coherent snapshot including phase, close sequence and failure.
Advance one 64-bit `revision` on meaningful publication. Initialise the 64-bit
`presentation_revision` from it and copy the new revision only when presentation
needs revalidation. Compare within one window identity. Values may skip.
Frames and housekeeping alone cause no updates.

| Example | Revision | Presentation revision | Eligible interests |
|---|---:|---:|---|
| Initial state | 1 | 1 | All on readiness |
| Focus lost | 2 | 1 | Focus |
| Move within a display | 3 | 1 | Geometry |
| Minimise, retaining extent | 4 | 4 | Visibility and presentation |
| Confirmed resize while minimised | 5 | 5 | Geometry and presentation |
| Restore at that size | 6 | 6 | Visibility and presentation |
| Close requested | 7 | 6 | Mandatory |

A DPI change alone affects geometry. Preserve presentation invalidation
across coalesced minimise and restore, even at the same size. [Rendering's
surface binding](../../rendering/runtime/vulkan/device/vulkan_window.cpp#L284)
should use the presentation revision. Preserve independent
[capability invalidation](../../tests/vulkan_audit/ownership.cpp#L3814)
without requiring Platform to query Vulkan. Revalidate as needed. A revision
change alone need not force a swapchain rebuild.

Each [use](../../platform/runtime/window_record.hpp) chooses an immutable
interest bitmask at creation or acquisition. The four categories are
presentation (including drawability), geometry (including scale), focus and
visibility (including minimisation and maximisation). Default to all changes.
Allow zero for lifecycle only and reject unknown bits. Cover every public
change, including current mode, in at least one category or a mandatory
notification. Signal a matching use at most once per publication.
Always signal initial readiness, close intent and resolution, closing and
failure to applicable uses.

Keep one [notification](service_notifications.md) per use and the same full
snapshot for everyone. Clear pending then recheck durable state before waiting.
Subscribe to everything that can end a wait. Rendering can select presentation.
Provider availability remains separate.

The [current publication](../../framework/platform/window_state.hpp) uses a
64-bit odd/even sequence and twelve atomic 64-bit payload words. Even coalesced
[signals](../../foundation/threading/CNotification.hpp) have an atomic cost.
Suppress duplicates and coalesce ordinary observations where safe, preserving
lifecycle transitions, presentation invalidation and Windows modal progress.

Use one writer, atomic payload, bounded reads and explicit retry and exhaustion handling. The sequence
protects coherence. It need not be a separate public counter. Verify alignment
and lock-free support on Win32 and x86-64. If a split representation proves
necessary, verify rollover. No performance gains have been measured.

### X11 connection ownership

Platform owns one event connection per window lifetime from preparation
through cleanup. Only the Host-thread adapter services it. Future desktop
input can use the same ordered stream. A replacement gets a new connection
and source generation. Platform needs no connection between windows.

**Later integration.** LP05 reporting and LP08 Rendering open independent
connections as needed. Neither can drain Platform's queue. Rendering keeps
its connection through dependent work on presentable images and surface
destruction, then disconnects before acknowledging quiescence. Observe the
[Vulkan XCB rules](https://docs.vulkan.org/spec/latest/chapters/VK_KHR_surface/wsi.html)
on server grabs across connections.

### Borrowed native descriptor

Keep the [window view](../../framework/platform/window.hpp) immutable per use.
Include size, version, provider, window token, authority, the controller's
creation result and a pointer to coherent state. Tag native fields by backend.

| Backend | Borrowed information |
|---|---|
| Windows | Pointer-sized window and instance handles. |
| X11 | Display name and byte length, 32-bit screen number, root XID, client window XID and visual ID, plus a fresh 128-bit window identifier. |

Platform owns a stable, null-terminated copy of the selected display name.
The length excludes the terminator. Pass the same name explicitly to
[`xcb_connect`](https://xcb.freedesktop.org/manual/group__XCB__Core__API.html).
Leave authentication to XCB. Share no credentials, event connection or
wait descriptor. Copying fields never extends the borrow or transfers control
of the window.

1. Before offering the descriptor, confirm the server processed the identifier
   write to a fixed client-window property such as `_MORPHIC_WINDOW_ID`. A
   flush alone cannot prove this across connections.
2. In LP04 a test consumer opens a separate connection using the borrowed
   name. Platform needs no second connection. Rendering performs its own
   verification in LP08. Check the screen, root, window, visual and
   [property](https://xorg.freedesktop.org/archive/current/doc/xproto/x11protocol.pdf#page=37)
   type, format, exact length and value. Concurrent resize is harmless.
3. Require a matching identifier and valid borrow. This detects accidental
   reuse after replacement or server restart. It provides no authentication
   against other X11 clients and cannot prevent later loss.

### Failure, cancellation and recovery

Native establishment determines how far a native failure propagates.
Descriptor exposure determines the lifetime obligations. Both can precede
the controller's readiness acknowledgement.

| During preparation | Acquisition result |
|---|---|
| No graphical session or connection refused | `unavailable` |
| Invalid parameters or unsupported capability without an agreed fallback | `invalid_request` or `unsupported` respectively |
| Allocation failure | `allocation_failed` |
| Window creation fails, the connection is lost or the identity property cannot be established | `native_failure` |
| Budget expiry or cancellation | `timed_out` or `cancelled` respectively |
| Full-screen request declined and ordinary window established | `success` with explicit fallback once acquisition completes |

An ordinary preparation failure leaves the service running. Window availability
may report `unavailable`. Allow a fresh create after cleanup. While the slot
is reserved, a second create returns `occupied`. A valid secondary request
before native establishment returns `busy`. The [coordinator route](../../host/runtime/services/service_router.cpp)
and [borrow client](../../framework/services/service_borrow_client.cpp) reject
statuses above `delivery_failed`, including `not_ready`.

**Cancellation and expiry.** Start the [five-second Host-eligible budget](platform_first_window.md#operation-and-cleanup-deadlines)
once on reservation and acceptance. It spans connection, creation, properties,
optional frame estimation, mapping, mode confirmation, borrow preparation,
registration and `window_ready`. Ordinary waits count. Native restriction
time is excluded. Check cancellation and expiry before advancing or publishing.
Late replies cannot revive a candidate.

- Stop preparation and unwind callbacks before disposing of unexposed resources.
- Settle offers in flight. Once [Host can deliver a prepared descriptor](../../host/runtime/services/service_borrows.cpp#L230),
  cancellation requires withdrawal and retirement even before readiness.
  Cancelling a secondary use leaves the creator's use intact. Creator departure
  starts closure.
- Record one terminal result per accepted operation. Retry delivery without
  repeating native effects. [Cancellation crossing a success](../../host/runtime/services/service_router.cpp#L341)
  retires the use and preserves that result. Continue any cleanup already underway.

**Established window loss (8c, option C).** Unexpected destruction, loss of
Platform's event connection or irrecoverable access failure stops admission,
even if the creator is still registering. Expected destruction during
cleanup is ordinary retirement.
Publish failure and sticky closing where possible. Follow the [Platform failure path](../../platform/runtime/platform_runtime.cpp#L288)
through [coordinator failure](../../host/runtime/host_endpoints.cpp#L1099) to
[controlled emergency shutdown](../../host/runtime/host.cpp#L960). Give
consumers the opportunity to retire resources. Defer automatic reconnection
and window-local recovery. Ordinary close requests retain their existing policy.

Failure of an independent display reporting connection affects the capture.
Loss of Rendering's connection affects the presentation operation or session,
subject to any wider graphics failure. Neither alone proves the window was lost.

**Wait failure.** On `POLLHUP`, `POLLERR` or `POLLNVAL` for the borrowed
source, Foundation reports a distinct native failure. Host excludes that
source immediately and delivers the details through the authenticated
invocation of the owning execution. Match both execution and generation.
Ignore stale failures. Platform applies the policy for its current phase.
Keep the aggregate wake available for cleanup. Failure of the eventfd,
an unrecoverable wait error or a broken deadline clock invokes
[`CHost::fail_wait`](../../host/runtime/host.cpp#L821).

**Cleanup and diagnostics.** Retain unresolved resources and supporting module
bindings until safe release is proved. Neither expiry nor loss of server-side
resources settles client-side obligations. Keep the [five-second cleanup diagnostic](../../platform/runtime/platform_runtime.cpp#L778)
separate from the [Host emergency deadline](../../host/runtime/host.cpp#L917).
Preserve the first substantive failure in a record containing the domain,
portable reason, native code and operation. Log later failures separately.

### Unresponsive X server

**Agreed (9, option A).** Service Platform's event connection on the Host
thread. Prefer asynchronous replies and let Host wait for readiness or
deadlines. A slow window manager
can exhaust an optional allowance or the acquisition budget while Host
continues servicing other work. Silence from an idle window needs no heartbeat.
Apply [decision 8](#failure-cancellation-and-recovery) on detected loss.

A [connection handshake](https://github.com/NetBSD/xsrc/blob/trunk/external/mit/libxcb/dist/src/xcb_conn.c#L329-L360),
[flush or synchronous request check](https://xcb.freedesktop.org/manual/group__XCB__Core__API.html)
can block indefinitely. The eventfd wakes Host in `ppoll` but cannot interrupt
XCB. Host checks its own ten-second emergency deadline. Even shutdown can
stall, and time under native restriction does not consume the acquisition
budget. Accept this limitation initially.

Keep requests durable. On return check cancellation, shutdown, connection
health and applicable deadlines before advancing or publishing. Make the
operation identifiable in diagnostics and report unusually long calls on
return. Preserve ownership throughout. Do not close a live connection from
another thread or force thread termination. Revisit isolation if required.

### X11 implementation notes

- Check connection health even with a non-null XCB object. Account for
  partial resources, outstanding replies, errors and allocated events.
- Set title, class, size hints and close protocol before mapping. Translate a
  valid `WM_DELETE_WINDOW` into ordinary close intent. Route focus changes to
  [input eligibility](../../platform/runtime/platform_input.cpp).
- Interpret map, unmap, configure, property and focus events using
  [ICCCM](https://www.x.org/releases/current/doc/xorg-docs/icccm/icccm.html)
  and [EWMH](https://specifications.freedesktop.org/wm/latest-single/).
  An unmap alone cannot establish minimisation. Real configure coordinates
  may be parent-relative after reparenting. Use reliable root coordinates
  when available.

## X11 implementation

[Platform](../../platform/native/x11/window_x11.cpp) captures the display name
in the same allocation as its private connection state. Each new lifetime
starts a fresh connection and wait generation. Only Platform services this
connection. The adapter resolves atoms and reads placement information in
batches. It gives a supported frame estimate up to 100 ms and at most one
eighth of the remaining budget. The client requests up to 1280 × 720
pixels at 96 DPI. The manager can override size and position.

The client advertises its title, class, normal window type, size and input
hints and close protocol. A fresh `getrandom` identifier is written as four
32-bit `CARDINAL` values to `_MORPHIC_WINDOW_ID`. Platform reads it back and
checks root, visual, client state and geometry before lending the descriptor.
The [test consumer](../../tests/host_pump/x11_probe.hpp) changes `DISPLAY`,
connects by the retained name and checks the metadata and property separately.
It exercises mismatched values, type, format, length and trailing data and
settles an outstanding verification before acknowledging quiescence.

For a supported full-screen request, set the state before mapping. Confirmation
requires manager state and a post-map update to `_NET_WM_STATE` as well as the
full-screen atom. Allow up to 750 ms and at most one quarter of the remaining
budget. Replace an unconfirmed candidate with a fresh ordinary client on
the same connection. Report fallback only once that client qualifies.
A desktop without advertised support goes directly to ordinary creation.

Dispatch limits a pass to 64 steps and the available cooperative time slice.
The adapter retains a removed event across turns, polls pending replies and
checks for newly queued events after socket reads. It flushes requests before
returning. Timer expiry is consumed even if replies are outstanding. An
unmap suspends drawing immediately. Recheck map state, geometry, root
translation and manager properties before restoring drawability. Only
manager evidence establishes minimisation. Teardown frees buffered data and
disconnects after the lifetime checks. The server's default close-down mode
destroys the connection's remaining resources.

## Portable validation · 17 December 2026

The GCC Debug [window fixture](../../tests/test_suites/PlatformWindow_test_cases.cpp)
uses the Host router and a delayed adapter. It exercised a wait source before
handle allocation, buffered work, restriction read retries across creation and
dispatch, deadline expiry, creator and secondary cancellation, close before
readiness, held borrows during shutdown and a late source fault after replacement.
A matching fault before establishment failed only the acquisition. The same
fault after establishment failed the callback and kept the descriptor alive
until quiescence. The fixture also crossed cancellation with registration,
pending completion delivery and previously delivered success.

Review caught a potential dispatch before creation on a transient restriction
read. Creation now uses the accepted budget anchor and holds a completed native
step until the budget can be checked. A late dispatch failure can withdraw
the only wait source. Flush its terminal completion before returning to Host.

## Native qualification · 17 December 2026

| Environment | Observed result |
|---|---|
| External Linux builds, `DISPLAY` unset | GCC and Clang each passed 43/43 CTests in Debug and Release, including `MorphicX11Headless` and Host tests with one and two workers. Policy reported zero errors and warnings. All 11 Visual Studio extraction tests passed. In each build only Platform, Input Platform, MorphicTests and the two pump consumers linked XCB. |
| GCC Debug, loaded Host and Platform, X11 desktop | Both one and two requested workers were effective. Both ordinary launches reported 1280 × 720 clients. Focus, movement, 512 × 320 resize, both maximisation axes and restoration were observed. Minimisation retained 512 × 320 while drawability was false. Restoring at that size advanced the presentation revision. |
| Same desktop, full-screen windowed | Both worker counts established a 3840 × 2160 client at (0, 0), without fallback. Both modes exercised close intent, controller acceptance, retirement and replacement. The server reused the numeric XID. The independent consumer rejected the old identity and validated the new one. An outstanding verification settled during shutdown before quiescence. |
| Missing and invalid `DISPLAY` | Ordinary shell operation stayed headless. Explicit creation returned `unavailable`. The consumer and Platform retired and unloaded. |
| Disposable Xephyr, GCC Debug | The [runner](../../tests/host_pump/run_x11.py) exercised 18 scenarios across targeted runs. These included buffered close, a configure flood, no manager, manager-confirmed and declined full-screen, missing frame estimate, initial minimisation, close before mapping, malformed identity, stalled mapping, shutdown during verification, destruction and disconnect. |
| Failure boundary | Before establishment, destruction and disconnect failed acquisition. A withheld map exhausted the five-second budget. After establishment, external destruction and connection loss produced a Platform failure and controlled Host shutdown. The runner required retirement and module unload with the expected failure exit. |
| Suspended disposable server | With a frame reply outstanding, an idle restriction feedback loop initially used about 550 ms of Host CPU in 550 ms. With the readiness guard the observed Host CPU was 80 ms during a 550 ms suspension. Separately the connection handshake blocked until the external driver resumed the server. Platform logged about 1.715 s on return. |
| Windows [CI for the shared contract](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/49941171837) | Debug and Release passed on x64 and Win32 at `f544cac`, including the aligned 64-bit publication and controlled Vulkan window tests. The hosted jobs exclude visible-window and interactive modal acceptance. |

The test manager checks the title and class without counting transport
padding. It verifies both `WM_NORMAL_HINTS` and the dimensions requested
in `ConfigureWindow`, including placement within an offset work area.
The [build guide](../project/building_and_testing.md#linux-x11-window-acceptance)
gives repeatable commands. The desktop checks are scripted. No manual visual
assessment, cross-monitor DPI test, Windows interactive modal run or Linux
Vulkan presentation is claimed here. Display reporting, scaling and input
acquisition remain separate.

## Proposed validation

These are evidence goals. See the [progress log](../backlog/linux_parity.md#progress-log)
for completed checks and outstanding work.

| Stage | Evidence to collect |
|---|---|
| LP03 [Foundation](../../tests/owner_wait/run_tests.py) and [Host](../../tests/test_suites/HostWait_test_cases.cpp) | Deterministic races at drain, acknowledgement and park. Delayed signals, simultaneous readiness, interruption, expiry, release, failure and final joins. |
| LP03 pump | Synthetic descriptor including fd 0, number reuse with a new generation, stale failure, invalid progress, failed invocation and owner rejection. Check idle parking and fairness under sustained traffic in both directions. |
| LP04 [portable fixture](../../tests/test_suites/PlatformWindow_test_cases.cpp) | Delay establishment and check that no borrow escapes. Cancel creation before exposure and during registration. Cross cancellation with success and delivery retries. Verify one result, retirement, preparation failure and established loss. |
| Shared behaviour | Cover secondary acquisition before creator readiness, initially minimised windows, retained geometry, restore at unchanged size, filtered notifications and clear/recheck races, close decisions and replacement. |
| Headless Linux | With the XCB runtime present and `DISPLAY` unset or invalid, exercise ordinary module use without connecting, explicit request failure and clean shutdown. |
| Isolated X11 | Exercise buffered-only work, missing or slow manager, failed mapping, external destruction, disconnect and retirement without spinning. Use a disposable server and external test timeout for suspension and recovery. Distinguish an outstanding reply from a blocked library call. |
| Independent X11 consumer | Verify the descriptor after a change to `DISPLAY`. Cover malformed or stale identity, replacement and shutdown during verification. |
| Desktop and Host | Exercise ordinary and full-screen windowed launch, explicit fallback, placement, focus, move, resize, minimise, maximise, restore, close, retained borrows and shutdown. Request one and two workers and record effective counts. Use the [Windows](../../tests/platform/run_native.py) and [X11](../../tests/host_pump/run_x11.py) runners. |
| Qualification | GCC and Clang Debug and Release, affected Windows x64 and Win32 paths including modal maintenance, policy, manifests and final contract layouts. Record visible-window evidence separately from Vulkan presentation. |
