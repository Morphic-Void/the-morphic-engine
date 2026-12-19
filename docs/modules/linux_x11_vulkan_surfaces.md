# Linux X11 Vulkan surfaces and device selection

**LP08 · Decisions agreed 18 December 2026 · Investigation at `6200e24`**

[LP08](../backlog/linux_parity.md#lp08) covers a verified X11 window, a Vulkan
surface, device and queue selection against that surface, safe retirement
and explicit recreation. Target native Linux x86-64 with XCB, initially AMD
RADV on the RX 7600. Preserve Windows and headless Core behaviour. Wayland
and SteamOS are deferred. Ritchie authorised implementation, independent
review, documentation and delivery in [seven sections](#review-and-validation-sections)
on 18 December 2026. Each reviewed push to main is checked in both CI workflows.

## Discussion and decisions

Ritchie agreed A, B and C1, then D–G, on 18 December 2026.

| Decision | Agreed behaviour |
|---|---|
| A. Audit | Reuse existing extension records for the enabled backend. Keep live surface support, capabilities and selection with the device operation and qualification evidence, outside the saved baseline. |
| B. Verification waits | Poll XCB replies on Rendering's existing worker with a one-millisecond delayed check. Continue servicing control and cleanup. Connect, flush and driver calls can still block. |
| C1. [Recovery after surface loss](#recovery-after-surface-loss) | Retire the affected window session. Only explicit setup creates a fresh ordinary window, identity, Rendering connection and surface. Reuse a healthy device if it meets the new requirements. |
| D. Reply scheduling | Keep an absolute deadline across callbacks. Check buffered replies, honour earlier worker deadlines and service cancellation promptly. Park while only waiting. |
| E. Native retirement | Track outstanding connection and verification work even without a surface. Settle dependent work before surface destruction and disconnect before quiescence, including partial setup, withdrawal and late success. |
| F. Failure evidence | Preserve the first substantive failure. Distinguish negative support, incomplete or malformed evidence, cancellation and confirmed surface loss. Skip dependent queries without support, consider unresolved competitors and reject undefined driver formats. |
| G. Device retention | Prove the held device remains usable after ordinary surface retirement. Revalidate against the new surface on explicit setup. Require an explicit transition if the device is insufficient. Correct the close fixtures on both systems. |

[LP03 and LP04](linux_host_wait_and_x11_window.md#x11-connection-ownership)
reserve the event connection and Host wait source for Platform.
[LP05](linux_x11_display_reporting.md#identity-and-audit) owns independent
report capture and hardware correlation. [LP06](linux_x11_desktop_input.md)
keeps ordered input on Platform's stream.

### Recovery after surface loss

C1 follows [Rendering's existing lifetime rules](rendering_vulkan.md#device-and-surface-authority).
On confirmed `VK_ERROR_SURFACE_LOST_KHR`, the [device owner](../../rendering/runtime/vulkan/device/vulkan_device_owner.cpp#L98)
already [stops window reads](../../rendering/runtime/vulkan/device/vulkan_window.cpp#L77).
After native retirement, [controller release](../../platform/runtime/platform_runtime.cpp#L647)
starts ordinary closure. Other uses can keep the old window alive. Wait for
Platform availability before explicit setup and obtain fresh surface evidence.
Never automatically reopen after close or shutdown.

**Trade-off.** [Surface loss](https://docs.vulkan.org/refpages/latest/refpages/source/VkResult.html)
leaves the cause open. [Destroying the surface](https://docs.vulkan.org/refpages/latest/refpages/source/vkDestroySurfaceKHR.html)
leaves the native window intact. Platform's window normally survives a fault
confined to Rendering's [separate X11 connection](https://xorg.freedesktop.org/archive/current/doc/xproto/x11protocol.pdf#page=92).
Mesa 25.2.8 reports surface loss for both a [missing geometry reply](https://github.com/chaotic-cx/mesa-mirror/blob/mesa-25.2.8/src/vulkan/wsi/wsi_common_x11.c#L683-L697)
and a [window-destroyed event](https://github.com/chaotic-cx/mesa-mirror/blob/mesa-25.2.8/src/vulkan/wsi/wsi_common_x11.c#L1206-L1219).
An [unsupported visual](https://github.com/chaotic-cx/mesa-mirror/blob/mesa-25.2.8/src/vulkan/wsi/wsi_common_x11.c#L609-L641)
can instead give a successful query with support false. Recreating the same
visual may repeat that failure. These source examples give no failure rates
on the RX 7600.

C1 can therefore close a healthy window. Replacement may change placement
or focus and interrupt [capture](../../platform/runtime/platform_input.cpp#L489) or
[text composition](linux_x11_desktop_input.md#focus-failure-and-retirement).
Desktop input needs a new attachment. Ritchie chose the existing lifecycle
over C2, which could preserve continuity but would require handling close,
input and failed retries while retaining a window without a usable surface.
LP08 has no same-window retry or automatic fallback.

[Unexpected loss of Platform's established window or connection](linux_host_wait_and_x11_window.md#failure-cancellation-and-recovery)
still triggers controlled shutdown. Resize, minimisation, a stale observation
or an out-of-date swapchain alone do not trigger C1. See [LP09](../backlog/linux_parity.md#lp09).

## Findings at the baseline

The source line references in the investigation and plan refer to
[`6200e24`](https://github.com/Morphic-Void/the-morphic-engine/tree/6200e2434e58a638e1f65c73867c797df9d88c17).
See [implementation and validation](#implementation-and-validation)
for the resulting behaviour.

### Bootstrap and window

- [The loader](../../rendering/runtime/vulkan/vulkan_loader.cpp#L67) already
  opens `vulkan-1.dll` or `libvulkan.so.1` on demand and resolves
  `vkGetInstanceProcAddr` and emergency destruction. The private
  [`windows_wsi` flag](../../rendering/runtime/vulkan/vulkan_instance.hpp#L38)
  makes [presentation fail before loading](../../rendering/runtime/vulkan/vulkan_instance.cpp#L152)
  on Linux. [Configuration](../../rendering/runtime/vulkan/vulkan_instance.cpp#L278)
  names Win32 explicitly. Vulkan 1.1 is the minimum and 1.3 the application
  ceiling. The [owner](../../rendering/runtime/vulkan/vulkan_owner.cpp#L99)
  can satisfy Core from a compatible presentation instance. Upgrading a
  Core instance needs an explicit transition with [drain before replacement](../../rendering/runtime/vulkan/vulkan_owner.cpp#L188).
- [Rendering's window session](../../rendering/runtime/vulkan/device/vulkan_window.cpp#L50)
  rejects Linux at entry. It [requests an ordinary creator use](../../rendering/runtime/vulkan/device/vulkan_window.cpp#L524)
  with presentation interest, [accepts only a Windows view](../../rendering/runtime/vulkan/device/vulkan_window.cpp#L178),
  registers a notification and sends `window_ready`. [Surface creation](../../rendering/runtime/vulkan/device/vulkan_window.cpp#L583)
  resolves Win32 creation and common destruction on the instance and uses
  `HINSTANCE` and `HWND`. [Device admission](../../rendering/runtime/vulkan/device/vulkan_device_owner.cpp#L37)
  checks Win32 again and [failure reporting](../../rendering/runtime/vulkan/device/vulkan_device_owner.cpp#L403)
  always names the Windows call.
- [Platform](../../platform/native/x11/window_x11.cpp#L122) retains the selected
  display name, generates the identifier, writes it and [checks the reply](../../platform/native/x11/window_x11.cpp#L275)
  before [offering a view](../../platform/runtime/platform_runtime.cpp#L408).
  [`SWindowViewV1`](../../framework/platform/window.hpp#L127) already validates
  the tagged layout, inactive fields, name length, screen range and nonzero
  identifiers. The [LP04 test client](../../tests/host_pump/x11_probe.hpp#L58)
  demonstrates the independent check that Rendering lacks.
- [Readiness](../../rendering/runtime/vulkan/device/vulkan_window.hpp#L31)
  does not guarantee a fresh open observation. A [bounded read](../../framework/platform/window_state.hpp#L107)
  can return `retry` with the previous snapshot intact. [Device recheck](../../rendering/runtime/vulkan/device/vulkan_device_owner.cpp#L294)
  uses cached state. [Pipeline admission](../../rendering/runtime/vulkan/pipeline/vulkan_pipeline_consumer.cpp#L92)
  and [session refresh](../../rendering/runtime/vulkan/session/vulkan_session_owner.cpp#L322)
  already require a current read. [Closing](../../rendering/runtime/vulkan/device/vulkan_window.cpp#L77)
  drops read access immediately. The [release path](../../rendering/runtime/vulkan/device/vulkan_window.cpp#L473)
  and [retirement trigger](../../rendering/runtime/vulkan/device/vulkan_device_owner.cpp#L569)
  currently use the surface handle to represent native window work. An XCB
  connection can exist before any handle does.

### Discovery and actual support

[RenderPrep](../../rendering/runtime/vulkan/device/vulkan_selection_peer.cpp#L31)
uses typed audit discovery under protected instance access. A
[current selector](../../rendering/runtime/vulkan/device/vulkan_device_prep.cpp#L56)
can reuse matching live facts or pin a publication. No Platform capture or
saved report is needed for selection. [Graphics eligibility](../../rendering/runtime/vulkan/device/vulkan_audit_selection.hpp#L161)
checks preparation, swapchain, dependencies and maintenance feature support.
It leaves actual surface eligibility unresolved. [Selection](../../rendering/runtime/vulkan/device/vulkan_device.cpp#L683)
then queries candidates. [Automatic preference](../../rendering/runtime/vulkan/device/vulkan_audit_selection.hpp#L195)
ranks discrete then integrated GPUs, considers unresolved competitors and
requires explicit selection for software. UUID and current-capture selectors
have separate identity checks.

Two shared issues matter for Linux and Windows.

1. [`CSurfaceQuery`](../../rendering/runtime/vulkan/device/vulkan_device.cpp#L301)
   proceeds to capabilities even with zero families or
   [every support answer false](../../rendering/runtime/vulkan/device/vulkan_device.cpp#L340).
   [Vulkan WSI](https://docs.vulkan.org/spec/latest/chapters/VK_KHR_surface/wsi.html)
   requires support before capabilities, formats or modes (VUIDs 06211 and
   06525). The [selector](../../rendering/runtime/vulkan/device/vulkan_device.cpp#L761)
   currently treats query failures as unresolved. A completed negative
   support result needs its own handling.
2. [Format choice](../../rendering/runtime/vulkan/device/vulkan_device.cpp#L154)
   accepts one `VK_FORMAT_UNDEFINED` as a wildcard. The current
   [format query contract](https://docs.vulkan.org/refpages/latest/refpages/source/vkGetPhysicalDeviceSurfaceFormatsKHR.html)
   excludes that value. The engine also uses undefined as a local
   [status sentinel](../../rendering/runtime/vulkan/device/vulkan_device.hpp#L189).
   These have distinct meanings.

### Existing hardware evidence

The saved GCC Debug Core refresh export on
this workstation (`vulkan-audit-native/native-iv4bdowz/vulkan-audit-refresh.json`,
SHA-256 `a0d7530c039011e7d8801c73a8f95e8c2a99fd662a2d98e81de52ec3b7abe20f`)
records XCB, surface, capabilities2 and EXT surface maintenance advertisements.
Mesa 25.2.8 RADV reported three families, graphics on family 0, swapchain,
EXT swapchain maintenance and its feature. The KHR maintenance pair was absent.
The [LP05 match](rendering_vulkan.md#lp05-core-audit--18-december-2026)
links RADV to adapter 1. llvmpipe had no match. Neither device had a surface
query and the instance enabled no WSI extensions. Neither correlation nor
graphics flags establish which family can present. The export also lacks
`VK_EXT_layer_settings`, which the [synchronisation option](../../rendering/runtime/vulkan/vulkan_instance.cpp#L310)
requires. This is historical evidence, with no new driver or display probe.

### Audit and qualification gaps

[The audit](../../rendering/runtime/vulkan/audit/vulkan_audit_query.cpp#L194)
records advertisements by source and enabled names. Its [surface row](../../rendering/runtime/vulkan/audit/vulkan_audit_query.cpp#L746)
is `not_requested`. [Offline admission](../../rendering/runtime/vulkan/audit/vulkan_audit_report.cpp#L844)
checks common surface dependencies and maintenance but does not require a
native surface extension. [Synthetic presentation reports](../../tests/vulkan_audit/audit_cases.cpp#L840)
can omit one. [Baseline classification](../../rendering/runtime/vulkan/baseline/vulkan_baseline_fields.def#L268)
already covers extension names and enabled state.

- [Bootstrap fixtures](../../tests/vulkan_audit/bootstrap_cases.cpp#L83)
  advertise Win32 and [model Linux as unsupported](../../tests/vulkan_audit/bootstrap_cases.cpp#L418).
  The [combined window fixtures](../../tests/test_suites/PlatformWindow_test_cases.cpp#L926)
  substitute unsupported assertions on Linux. Shared [queue and configuration cases](../../tests/vulkan_audit/device_cases.cpp#L273)
  and [loss and recreation cases](../../tests/vulkan_audit/ownership.cpp#L2840)
  supply much of the required logic.
- The [native runner](../../tests/vulkan_audit/run_tests.py#L575) and
  [restart runner](../../tests/vulkan_audit/baseline_native.py#L33) restrict
  Linux to Core. [Profile checks](../../tests/vulkan_audit/run_tests.py#L316)
  require Win32. [Close monitoring](../../tests/vulkan_audit/device_runner.py#L22)
  uses User32. [Session validation](../../tests/vulkan_audit/session_runner.py#L66)
  looks for a DLL. The existing device fixture [logs selected facts](../../rendering/runtime/vulkan/vulkan_qualification.cpp#L408)
  but the runner largely counts queue records.
- The native [close fixture](../../rendering/runtime/vulkan/vulkan_qualification.cpp#L640)
  holds device access, [waits for idle](../../rendering/runtime/vulkan/vulkan_qualification.cpp#L1078)
  and [expects zero generation](../../rendering/runtime/vulkan/vulkan_qualification.cpp#L1187).
  [Ordinary close does not drain the device](../../rendering/runtime/vulkan/device/vulkan_device_owner.cpp#L170)
  or [recall that grant](../../rendering/runtime/vulkan/device/vulkan_device_owner.cpp#L794).
  The [runner](../../tests/vulkan_audit/device_runner.py#L143) also requires
  device destruction before surface destruction. This is a source-level
  mismatch and potential stall. No runtime failure was reproduced here.

## Integration guidance

Reuse the existing loader, window session, selector, audit and qualification
fixtures. The decisions above constrain behaviour. Private types, file layout,
request batching and diagnostic formatting are implementation choices.

### Instance and build

Keep the backend consistent across extension selection, native descriptor
checks, dispatch and diagnostics. First-use Core needs no WSI extension,
window or Rendering X connection. Presentation bootstrap and audit alone
also need no Rendering window.

Keep the existing presentation profile. Enable `VK_KHR_surface`, the native
extension ([`VK_KHR_xcb_surface`](https://docs.vulkan.org/refpages/latest/refpages/source/VK_KHR_xcb_surface.html)
on Linux or `VK_KHR_win32_surface` on Windows), `VK_KHR_get_surface_capabilities2`
and each advertised `surface_maintenance1` branch, requiring at least one.
[Device creation](../../rendering/runtime/vulkan/device/vulkan_device.cpp#L528)
already requires `VK_KHR_swapchain`, a matching
[KHR](https://docs.vulkan.org/refpages/latest/refpages/source/VK_KHR_swapchain_maintenance1.html)
or [EXT](https://docs.vulkan.org/refpages/latest/refpages/source/VK_EXT_swapchain_maintenance1.html)
maintenance extension and `swapchainMaintenance1` for presentation completion.
Retain the preference for a complete KHR path and accept complete EXT.

Reuse [private XCB linkage](../../CMakeLists.txt#L134) for `MorphicRendering`.
This adds a library dependency even headlessly. `MorphicTests` already links it
and [Linux CI](../../.github/workflows/linux-ci.yml#L62) installs it. Retain
`VK_NO_PROTOTYPES` and the [pinned headers](../../tools/acquire_vulkan_headers.py#L17).
Keep XCB types private to guarded native code. Rendering needs no RandR,
DRI3, input, Xlib or linked Vulkan dependency. Check [header policy](../../policy/morphic_policy.cfg#L301)
and source extraction from the [Rendering](../../visual_studio/MorphicRendering.vcxproj#L105)
and [test](../../visual_studio/MorphicTests.vcxproj#L464) projects if includes
or sources change. Refer workstation changes to Morphic Linux Administration.

### Window verification and ownership

- **Before creation** use the existing creator handshake and require the
  correct tagged descriptor, provider, token, authority, requested mode and
  a current open snapshot. Resolve `vkCreateXcbSurfaceKHR` and
  `vkDestroySurfaceKHR` on the enabled [instance](https://docs.vulkan.org/refpages/latest/refpages/source/vkGetInstanceProcAddr.html).
- **Verify the client** against the [LP04 descriptor](linux_host_wait_and_x11_window.md#borrowed-native-descriptor).
  Rendering opens its [own XCB connection](https://xcb.freedesktop.org/manual/group__XCB__Core__API.html)
  using the borrowed display name. Check connection status, screen, root,
  client XID, geometry root, visual and input/output class. Read the existing
  [property](https://xorg.freedesktop.org/archive/current/doc/xproto/x11protocol.pdf#page=38)
  `_MORPHIC_WINDOW_ID` without deletion. Require exactly four 32-bit
  `CARDINAL` values matching all 128 bits with no trailing data. Reject
  errors and mismatches. Use that connection and client XID for creation.
  A resize leaves identity intact. The check detects accidental reuse
  but cannot prevent subsequent loss.
- **While waiting** use decision B with the [worker's wake path](../../rendering/runtime/render_worker.hpp#L452).
  The [report worker](../../platform/native/x11/report_x11.cpp#L159)
  illustrates [reply polling](https://xcb.freedesktop.org/manual/xcbext_8h_source.html).
  Honour earlier deadlines and avoid spinning. Leave Platform's events and
  Host waits alone. Never hold a server grab across Vulkan work.
- **Across creation and selection** check the open borrow, connection and
  cancellation before creation, on return and before publishing. Defer on
  read retry and refresh support on a changed presentation revision. Respect
  the existing [close sequence](../../rendering/runtime/vulkan/device/vulkan_window.cpp#L337)
  and [generations](../../rendering/runtime/vulkan/device/vulkan_window.cpp#L589).
  A late success needs cleanup and cannot revive a closed session.
- **On retirement** stop window reads and new work. Settle pending verification,
  dependent calls, image work and presentation. Retire any [swapchains](../../rendering/runtime/vulkan/session/vulkan_session_owner.cpp#L75).
  [Destroy the surface](https://docs.vulkan.org/refpages/latest/refpages/source/vkDestroySurfaceKHR.html)
  on its creating instance, disconnect, then allow local release and
  [quiescence](service_borrow_lifetimes.md). The connection needs cleanup
  even if creation failed or Platform withdrew the borrow. [Platform](../../platform/runtime/platform_runtime.cpp#L961)
  alone destroys its window once input and all other uses settle.

[WSI](https://docs.vulkan.org/spec/latest/chapters/VK_KHR_surface/wsi.html)
can use the connection during command recording and submission. Keep parents
and bindings alive across blocked calls and recheck state on return. A timeout
cannot establish quiescence or justify disconnecting from another thread.

### Selection and failure

- Query [actual-surface support](https://docs.vulkan.org/refpages/latest/refpages/source/vkGetPhysicalDeviceSurfaceSupportKHR.html)
  per family. No separate XCB visual support query is needed. If every
  answer is false, skip dependent calls and consider other devices.
  Missing family data, failed, malformed or exhausted queries leave support
  unresolved. Surface loss ends selection. Apply the same rules to rechecks
  and session refresh.
- Keep the existing bounded enumeration, [family choice](../../rendering/runtime/vulkan/device/vulkan_device.cpp#L69)
  and [configuration](../../rendering/runtime/vulkan/device/vulkan_device.cpp#L125).
  Prefer a common graphics/present family and allow split families. Check
  actual format and colour-space pairs, attachment support, FIFO, image counts,
  usage, transforms, alpha and the XCB current extent against limits. Reject
  undefined formats from the driver. Zero extent or loss of drawability
  suspends drawing. Recheck before committing a transition and after
  draining. Reuse a device only if its [created queues and enabled features](../../rendering/runtime/vulkan/device/vulkan_device.cpp#L227)
  suffice. Otherwise require explicit transition.
- Preserve the first failing operation and distinguish Platform status,
  XCB or protocol errors and a real Vulkan result. The [device owner](../../rendering/runtime/vulkan/device/vulkan_device_owner.cpp#L370)
  can currently report `surface_lost` even on failed acquisition. That label
  alone cannot establish native loss. Use existing results and diagnostics
  where sufficient. Failure of Rendering's private connection closes affected
  presentation through the same serviced cleanup as [C1](#recovery-after-surface-loss).
  Keep healthy device grants unless already committed to retirement. Device
  loss and [Platform failure](../../platform/runtime/platform_runtime.cpp#L289)
  retain their existing paths. Report failure stays local to capture.

### Reporting and replay

Validate enabled extension **names** against the captured instance profile.
Require one recognised native backend for presentation and none for a Core
instance. Both can be advertised. Check dependencies and consistent enabled
claims across sources. A Core request can reuse a presentation instance.
Replay must work independently of the reader's OS, current GPU and LP05
correlation. Preserve `surface = not_requested` for windowless audits.

Use existing device results and fixture output to demonstrate live support,
configuration and retirement. Add only missing evidence. No new report layout
is expected. Follow the [version-1 rules](../../AGENTS.md#versioning-and-compatibility)
if any contract changes.

## Review and validation sections

Follow the [LP05 approach](linux_x11_display_reporting.md#review-and-validation-sections).
Leave a buildable checkout after each section. Present the change, focused
evidence, findings and remaining limits for independent coordinator review
and discussion with Ritchie. Address findings before moving on. Reuse
existing checks wherever they already establish the required behaviour.

1. **Presentation bootstrap.** Adapt the [loader and instance](#bootstrap-and-window)
   and [bootstrap fixtures](../../tests/vulkan_audit/bootstrap_cases.cpp#L83)
   for XCB and Win32. Review the native extension choice separately from
   window acquisition. Verify missing backends, extensions and entry points,
   complete and incomplete KHR/EXT paths, Core reuse and explicit instance
   transition. Neither bootstrap profile needs a Rendering window.
2. **Audit and replay (A).** Update [admission and synthetic reports](#audit-and-qualification-gaps)
   together with the [audit runner](../../tests/vulkan_audit/run_tests.py#L316)
   and [restart checks](../../tests/vulkan_audit/baseline_native.py#L33).
   Allow opt-in Linux presentation bootstrap, audit and restart without
   window setup. Review the [captured profile and enabled names](#reporting-and-replay).
   Replay Win32 and XCB records on both systems, including both backends
   advertised, missing or conflicting enablement, Core reuse of a presentation
   instance and historical loading before loader access. Windowless audits
   must make no surface claim.
3. **Shared surface queries and selection.** Correct [query ordering and
   format handling](#discovery-and-actual-support) in selection, recheck and
   session refresh. Review how a negative answer, an unresolved competitor
   and a lost surface affect the whole selection. Prove zero dependent calls
   without support. Extend [controlled device cases](../../tests/vulkan_audit/device_cases.cpp#L273)
   for gaps in competing devices, common and split families, format pairs,
   modes, limits, `VK_INCOMPLETE`, zero extent and reuse versus transition.
4. **Private XCB connection and verification (B).** Add [private linkage](#instance-and-build)
   and [worker verification](#window-verification-and-ownership). Check source
   extraction, header policy and headless loading. Use controlled failures
   and an [isolated X11 server](../../tests/host_pump/run_x11.py#L30) to check
   the borrowed name after `DISPLAY` changes, tagged fields, exact identity,
   delayed replies, cancellation and disconnect before any surface exists.
   Review worker progress and ownership from the first connection attempt.
   Leave Rendering's Linux window setup disabled until section 5.
5. **Surface lifetime and explicit recreation (C1).** Integrate creation,
   device admission, fresh observations and retirement together. Enable Linux
   window setup and replace the [unsupported fixture expectations](../../tests/test_suites/PlatformWindow_test_cases.cpp#L926).
   Extend [ownership cases](../../tests/vulkan_audit/ownership.cpp#L2840)
   across partial setup, read retries, close or withdrawal during calls,
   late success, blocked cleanup and loss before and after commitment.
   Verify that acquisition failure retains its cause. Review the order
   from dependent work through destruction, disconnect and quiescence.
   Prove [C1](#recovery-after-surface-loss) requires explicit setup, rejects
   stale results even on XID reuse and retains a sufficient healthy device.
6. **Native device and close fixtures.** Extend the opt-in [native runner](../../tests/vulkan_audit/run_tests.py#L575)
   to Linux device cases and correct the [held-device close expectations](#audit-and-qualification-gaps)
   on both platforms. Review actual support, selected queues and configuration
   against the fixture evidence. Target only the verified test window for
   close. Demonstrate local surface retirement and continued grant usability
   before returning the grant and explicitly retiring the device. Preserve
   [input ordering](../../tests/input_host/execution_availability.cpp#L168)
   independently of local cleanup.
7. **Integrated qualification.** Run the completed path through the real
   Host. Review [completion evidence](#completion-evidence) against the
   [LP08 checklist](../backlog/linux_parity.md#lp08). Record the configuration,
   results and outstanding limits in the module documentation and
   [parity log](../backlog/linux_parity.md#progress-log).

### Completion evidence

- **Headless and isolated X11.** With `DISPLAY` unset or invalid, verify
  startup, Core and standalone audit without Rendering XCB access and clean
  failure of explicit window setup. On authenticated Xephyr or Xvfb, check
  close and replacement during report refresh and ordered input with one
  and two requested workers. Record the effective counts. Distinguish
  private disconnect from server loss. Use controlled Vulkan dispatch
  where WSI is unavailable and label it accordingly.
- **Physical RADV.** Confirm RX 7600 UUID, driver, maintenance branch,
  actual surface support, queue choices and configuration with Khronos
  validation active through destruction. Exercise ordinary close, fresh
  setup, device reuse and clean shutdown. Distinguish injected loss from
  observed driver failures. Record synchronisation validation separately.
- **Cross-platform regression.** Follow [LP16](../backlog/linux_parity.md#lp16)
  for effective workers and coverage. Use [Linux](../project/linux_ci.md)
  GCC and Clang x86-64 and [Windows](../project/windows_ci.md) x64 and Win32
  Debug and Release. Record native Windows desktop creation, device reuse
  and close separately from hosted checks. Repeat passing configurations
  only for a relevant change or unresolved concern.

[LP09](../backlog/linux_parity.md#lp09) uses the same [surface query](../../rendering/runtime/vulkan/session/vulkan_session_owner.cpp#L308)
and [split-family path](../../rendering/runtime/vulkan/session/vulkan_session_native.cpp#L553).
It owns hardware evidence for live swapchains and images, presentation
completion, resize and recovery during rendering, compute readback, shaders
and visible output. LP08 can prove dependent teardown with controlled holds.

## Implementation and validation

### Presentation bootstrap

The [native loader](../../rendering/runtime/vulkan/vulkan_loader.cpp) selects
XCB on Linux and Win32 on Windows. The private backend choice controls only
presentation bootstrap. An unavailable backend fails before library access.
Neither profile creates a window or opens a Rendering connection.

GCC Debug rebuilt Rendering and MorphicTests. With `DISPLAY` unset,
`MorphicVulkanBootstrap` passed. Review checked the enabled names with
both native extensions advertised, each shared or native dependency missing,
neither, either or both maintenance branches, and missing dispatch.
A failed probe preserved the Core generation. Explicit transition replaced
it and subsequent Core use retained the presentation generation.
These were controlled calls. Native audit and window setup follow separately.

### Windowless audit and replay

[Offline admission](../../rendering/runtime/vulkan/audit/vulkan_audit_report.cpp)
checks enabled names against the captured instance and diagnostic settings,
independently of the reader OS. Both backends may be advertised. Sources
must agree on enablement. Presentation requires exactly one supported backend
and every advertised maintenance branch. Review caught acceptance of an
extra enabled backend. The corrected reader accepts a Wayland advertisement
but rejects enablement alongside Win32 or on Core. Complete and partial audits
cannot report a live surface result. The version-1 layout is unchanged.

GCC Debug passed 343 assertions in `audit-controlled --case profiles`,
including Win32, XCB and Core captures. Both workflows run this case.
Use the [LP05 commands](rendering_vulkan.md#lp05-core-audit--18-december-2026)
with `--profile presentation` and fresh output directories for the desktop,
standalone and restart checks. For bootstrap alone use `--suite bootstrap-native`
without `--standalone-only`.

The workstation passed required Khronos validation with zero errors.
With `DISPLAY` unset, presentation bootstrap and standalone Core and
presentation audits succeeded. Both standalone runs made zero Platform
acquisitions. Presentation enabled XCB and EXT surface maintenance. On
`:0`, the combined run acquired two Platform reports. Its standalone Core
follow-up retained presentation generation 1. The isolated restart read
the exact saved block before loader access (SHA-256
`a3892585b70ca64d4facfe6a5184ca9f4c57a65fbb2ed7cbb3a62913770926f9`).
The ordinary baseline remained untouched. These runs created no surface.

The complete GCC Debug controlled audit run passed 151 cases with 144,500
assertions. The native member and baseline inventories checked 216 and 575
entries respectively and rejected all 18 deliberate mismatches.

### Actual surface queries

[Selection and recheck](../../rendering/runtime/vulkan/device/vulkan_device.cpp)
and [session refresh](../../rendering/runtime/vulkan/session/vulkan_session_owner.cpp)
use the same bounded query. Every family needs a valid answer. A complete
set of negatives excludes that device. Missing families, malformed replies
and exhausted enumeration leave unresolved evidence. Surface loss ends
selection. The selector keeps candidate failures and applies the existing
ranking and explicit identity rules.

Review found that contradictory fixed extents could wrongly favour another
GPU. A nonzero fixed extent outside the surface's own bounds now fails at
the capabilities call. A valid extent exceeding the GPU's limits is
ineligible. A zero extent suspends drawing. Review also checked that retries
discard incomplete rows, unwritten colour spaces cannot imply sRGB and
a budget stop before a call carries no stale Vulkan result.

Seven GCC Debug controlled cases passed 2,851 assertions, including zero
dependent calls for missing, negative, failed and malformed support,
common and split queues, competing devices, configuration and reuse.
For the main case run `--suite device-controlled --case device` with
[the runner](../../tests/vulkan_audit/run_tests.py) and `--binary` pointing
to MorphicTests. The combined recheck and session cases still require the
window fixture. Linux window admission remains disabled at this checkpoint.

### Private XCB verification

[Rendering's verifier](../../rendering/runtime/vulkan/device/vulkan_window_xcb.cpp)
uses the borrowed display name and checks geometry, attributes, the existing
atom and the exact four-word property. Verification runs on the owner lane.
The first unanswered reply schedules a one-millisecond check. Earlier work
can run without moving that deadline. Cleanup retains the instance and
window borrow until the private connection is gone, even without a surface.

GCC Debug passed all 11 source extraction tests, policy checks and both
standalone profiles headlessly with required validation and zero Platform
acquisitions. The Rendering ELF depends on `libxcb.so.1` directly. It has
no direct Vulkan, Xlib, RandR, DRI3 or input library dependency. This
checkpoint still rejects production Linux window setup.

On authenticated Xephyr the [isolated fixture](../../tests/vulkan_audit/run_xcb.py)
passed 476 checks. It changed `DISPLAY`, resized the client, varied the
descriptor, class and identity property and exercised buffered replies,
cancellation during a server pause and loss before surface creation.
Review separated the real one-millisecond scheduling check from two sets
of 64 early callbacks under an injected future deadline. This avoids
depending on how long CI leaves a process scheduled. The runner controls
only its own disposable server. Linux CI uses Xvfb.

```sh
python3 -B tests/vulkan_audit/run_xcb.py --binary "$bin/MorphicTests" \
  --output-directory "$out/verification" --server Xephyr
```

### Surface lifetime and recreation

Production Linux setup uses the creator handshake and the verified client
for `vkCreateXcbSurfaceKHR`. A retry defers the next dependent operation.
The owner rereads after dispatch lookup, after native creation and before
sending a successful result. A new presentation revision restarts selection
across candidates under the remaining native call budget. During idle use
a live Linux surface schedules a one-second connection check. The zero-time
socket check observes hangup without reading Platform or WSI events.

Cancellation during a committed reselection now stops further queries.
Review also covered generation exhaustion and a close while result delivery
was busy. Unpublished success remains provisional. Missing or mismatched
bindings give a stale result and closure can cancel the request. A
`surface_lost` result requires `VK_ERROR_SURFACE_LOST_KHR`. On retirement
dependent native work drains before surface destruction and disconnect.
Release and quiescence follow local cleanup. A healthy device can remain
granted through this sequence.

The GCC Debug fixtures used real XCB clients on authenticated Xephyr and
controlled Vulkan dispatch. The 23 focused runs passed 76,673 checks.
Five focused runs after the binding corrections passed 29,532 checks.
The tests included a changed winning device, stale identity with numeric
XID reuse, withdrawal and close during creation, delayed reads and output,
blocked retirement, private disconnect and injected surface loss before
and after commitment. Explicit setup reused a sufficient device. Changed
queue requirements needed an explicit transition. Review corrected a
test dispatch overlap that had sent reuse scenario 20 to a pipeline case.

For the combined cases use `--suite device-controlled --controlled-server Xephyr`
with `--case platform-device-window`, `platform-device-window-loss` or
`platform-device-reuse-0` through `platform-device-reuse-3`. The Linux
workflow uses Xvfb and includes controlled session refresh. Physical
driver qualification follows separately.

### Native device and close fixtures

The [runner](../../tests/vulkan_audit/device_runner.py) checks the owner’s
final surface recheck against the device results, enabled extensions,
protected grant and retirement log. Each explicit fixture operation writes
its evidence in the isolated run directory. The saved capability audit
does not change. The ordinary close targets only the reported client after
checking the complete X11 identity and WM protocol, or the exact Win32
handle, process and class.

Set `bin` to the external executable directory and `out` to a fresh parent.
Use the private audio wrapper path in the [workstation setup](rendering_vulkan.md#lp05-core-audit--18-december-2026).
The UUID below belongs to this workstation. Check local identity before use.

```sh
python3 -B tests/audio/run_headless.py python3 -B tests/vulkan_audit/run_tests.py \
  --suite device-native --host "$bin/MorphicEngine" --allow-linux-native \
  --profile presentation --validation required --workers 2 \
  --device-scenario presentation-close --device-selection uuid \
  --device-uuid 00000000230000000000000000000000 \
  --output-directory "$out/radv-close"
```

| GCC Debug on the physical X11 desktop | Observed result |
|---|---|
| Identity | AMD Radeon RX 7600, RADV NAVI33, Mesa 25.2.8. A separate `vulkaninfo --summary` agreed on device UUID and driver. Two requested and effective background workers. |
| Maintenance | EXT surface maintenance, `VK_KHR_swapchain`, `VK_EXT_swapchain_maintenance1` and the enabled maintenance feature. |
| Actual support | Families 0 and 1 supported presentation, family 2 did not. Family 0 supplied graphics and presentation on queue 0. |
| Configuration | Fixed 1280 × 720, B8G8R8A8 sRGB with nonlinear sRGB colour space, FIFO, colour attachment, identity transform and opaque alpha. Minimum three images with no reported upper bound. Selected four and one layer. No swapchain created. |
| Ordinary close | Surface 1 destroyed and client disconnected. Protected `vkGetDeviceQueue` succeeded with device 1 and grant 1 still held. |
| Explicit setup | Window and surface 2 had fresh identities. Capture 3 revalidated support. The same grant worked again. Grant return preceded explicit device retirement, then final surface destruction, disconnect and instance teardown. |
| Diagnostics | Khronos validation 1.3.275 through destruction, zero reported errors, drops or truncations. Separate synchronisation preflight stopped before creation because `VK_EXT_layer_settings` was unavailable. |

For explicit failure use `--device-scenario presentation-unavailable`
without selection options, with `DISPLAY` unset or set to `invalid-display`.
Both returned Platform `unavailable` and completed cleanup without a surface
or a Vulkan device. On authenticated Xephyr, llvmpipe exercised explicit
transition and replacement. The availability variants use
`--availability-server Xephyr` with `--availability-order before` or
`after` and `--retire-order graphics-first` or `input-first`. They
observe retirement without requesting another window.

An unfocused client initially blocked input readiness. Review retained the
settled-ingress requirement. The runner verifies the disposable server PID,
client identity and focus before proceeding. Both orders recorded zero
pending ingress and retained the independent controller and observer.
The one-worker run retired graphics first and the two-worker run retired
input first. Five saved runs passed evidence replay and 25 deliberate
corruptions failed. Native Windows desktop execution remains separate.

### Integrated qualification

GCC Debug ran the real Host and Rendering with the Input Executive and
[Platform fixture](../../tests/input_host/platform_fixture.cpp) on
authenticated Xephyr. The fixture pauses the second RandR capture after
its first native call for up to five seconds. The fixture still uses
the native adapters for capture, the window and input. The pause makes the
overlap repeatable. Only the disposable server received XTEST input.
The [runner](../../tests/vulkan_audit/device_runner.py) verified the
server PID, client identity and focus before sending the key events.

| Requested workers | Effective background workers | Dedicated conditioning workers | Key press and release | Refreshed report |
|---|---|---|---|---|
| 1 | 1 | 0 | Sequences 3 and 4 | Revision 2, 47,252 bytes |
| 2 | 2 | 1 | Sequences 3 and 4 | Revision 2, 47,252 bytes |

In both runs the desktop input pipe delivered the pair before close.
Rendering destroyed the first surface, disconnected and used the held
device. Explicit setup verified a different 128-bit identity even though
Xephyr reused XID 2097152. Surface 2 passed the new check and the same
grant worked again. The refresh stayed pending through Rendering cleanup.
Platform then completed capture 2 and published its report. Review caught
a service route still held at unload. The fixture now releases both
snapshots and closes the route before unloading Platform. Both saved runs
passed replay and all 20 deliberate evidence changes failed.

These runs used llvmpipe with required Khronos validation and no reported
errors, drops or truncations. Use the [native setup](#native-device-and-close-fixtures)
with an authorised parent display. The UUID below selects llvmpipe on
this workstation. Check it locally before running the test.

```sh
for n in 1 2; do
  python3 -B tests/audio/run_headless.py python3 -B tests/vulkan_audit/run_tests.py \
    --suite device-native --host "$bin/MorphicEngine" --allow-linux-native \
    --profile presentation --validation required --workers "$n" --watchdog 45 \
    --device-scenario presentation-close --device-selection uuid \
    --device-uuid 6d65736132352e322e382d3075627500 --availability-server Xephyr \
    --availability-order before --retire-order input-first --refresh-overlap \
    --output-directory "$out/overlap-$n" || break
done
```

A separate [Host loss case](../../tests/host_pump/run_x11.py) with one
effective worker terminated a disposable Xephyr server. Platform lost
its connection. The [private disconnect](#surface-lifetime-and-recreation)
case left Platform's connection intact. Vulkan surface loss was injected
through controlled dispatch. No spontaneous driver loss occurred.

Review also found that the shared runner read a device-only option during
baseline restart. With that access restricted to device runs, presentation
restart restored the exact saved bytes before loading Vulkan and left the
normal baseline unchanged. The combined save needed an available desktop.
The [standalone audits](#windowless-audit-and-replay) cover headless use.

### Regression coverage

With `DISPLAY` unset, the external GCC and Clang x86-64 builds each
passed 43/43 CTests in both Debug and Release. The four builds included
the engine, modules, tests and policy checks. The policy validator
reported zero errors and warnings with the two existing test suppressions.
The private device fixture uses the rebuilt Rendering control structure.
The saved audit and baseline layouts remain at version 1.

The [Linux](../project/linux_ci.md#x11-window-checks) and
[Windows](../project/windows_ci.md) workflows cover GCC and Clang x86-64
and MSVC x64 and Win32 in Debug and Release. For example, all four
[Linux jobs](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50291766927)
and four [Windows jobs](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50291767133)
passed the cross-platform profile replay at `c2b9b33`. Their Host pump
logs reported one effective worker for both requests. The workstation
runs above exercised the dedicated conditioning worker separately.

Hosted Windows coverage leaves native Windows desktop creation, close
and reuse unverified for this revision. Synchronisation validation was
outstanding at the LP08 checkpoint. See [LP09](linux_x11_vulkan_rendering.md#implementation-and-qualification)
for subsequent workstation validation, rendering and live swapchain work.
