# Linux X11 desktop input

**LP06 · Agreed design and implementation record · 17 December 2026**

[LP06](../backlog/linux_parity.md#lp06) extends the Host-pumped X11 window
and portable input processing at `0596cd7` to deliver keyboard and mouse
input through the existing reader. The approved scope includes recovery,
replacement and shutdown. The [implementation record](#implementation-record)
distinguishes completed work from the design below.

## Decision register

| Agreed direction | Consequence |
|---|---|
| Require [XInput 2.1 or later and XKB](#native-choices) on the X server | If either is unavailable, desktop acquisition returns `unsupported` and window-only operation continues. |
| One logical desktop per window lifetime | Use the client's master pointer and paired master keyboard. Keep the exclusive reader and private source-device details. |
| [Preserve reliable physical state](#physical-controls-and-layouts) | A keyboard map refresh alone should not cancel a mouse drag. |
| [Keep ordinary text available](#repeat-and-composition) | Missing Compose data disables composition only. |
| [Use the baseline replies for cutover](#native-cutover) | Order older input against the sample and retry only inconsistent samples. |
| [Track Morphic's own capture](#capture-and-release) | Track at most one outstanding operation and confirmed ownership. A text change alone leaves both intact. |
| [Reuse desktop epochs](#ownership-and-readiness) | Keep additional identifiers only for native facts the runtime cannot establish. |
| [Give each validation layer a purpose](#validation-layers) | Reuse portable and pressure coverage. Exercise native delivery through real Host consumers. |

Keep consumer behaviour consistent on Linux and Windows. Preserve the existing
[Windows adapter](../../platform/native/windows/input_windows.cpp)
and [message pump](../../platform/native/windows/window_windows.cpp),
including their [qualification limits](desktop_input.md#acceptance-record-9-november-2026).

Keep [input service 2 version 4](../../framework/platform/input.hpp),
configuration format 1, control IDs and 48/40-byte records unchanged.
No public API or stored format changes are required. Raise any necessary contract
change for review under the [repository rules](../../AGENTS.md#versioning-and-compatibility).

LP05 display inventory and scaling, LP07 controllers and LP08–09 Vulkan
presentation remain independent. Defer Wayland, SteamOS, independent seats,
raw relative mouse mode, cursor locking, layout-dependent printable bindings
and full input methods.

## Native choices

[Core X11](https://www.x.org/releases/current/doc/xproto/x11protocol.pdf)
can report a side-button press but its state mask covers only buttons 1–5.
Core wheel events lose fractional movement and [detectable repeat](https://xorg.freedesktop.org/archive/current/doc/kbproto/xkbproto.html#Detectable_Autorepeat)
is optional. [XI2](https://xorg.freedesktop.org/archive/current/doc/inputproto/XI2proto.txt)
provides extended button masks, repeat flags, source IDs and fractional
coordinates. Version 2.1 adds scroll classes and emulation information.

Select XI2 keys, buttons and motion once on the client pair. Keep core
window events and XKB notifications. Selecting equivalent core, master
and source events risks duplicate input and competing automatic grabs.
Root raw events are unnecessary.

Use [libxkbcommon-x11](https://xkbcommon.org/doc/current/group__x11.html)
on the same XCB connection for the server's keymap and state. Use local
[Compose](https://xkbcommon.org/doc/current/group__compose.html) for dead keys
and sequences. [Xlib XIM](https://xorg.freedesktop.org/archive/current/doc/libX11/libX11/libX11.html)
and [xcb-imdkit](https://github.com/fcitx/xcb-imdkit/blob/master/src/imclient.h)
would require additional filtering, input contexts and ordering of asynchronous
commits and pre-edit.

## Ownership and readiness

[LP04](linux_host_wait_and_x11_window.md#x11-connection-ownership) owns one
connection per window. The Host-thread adapter remains its sole reader.
The [X11 window](../../platform/native/x11/window_x11.cpp)
selects structure, focus and property changes. Keep [desktop preparation](../../platform/runtime/platform_input.cpp)
independent of optional capture support.

On a valid request, use the existing exclusive reservation and five-second
eligible readiness budget. Prepare the mapper, negotiate capabilities,
select events and initialise translation storage. Confirm selection and
handle errors before [offering the endpoint](../../platform/runtime/platform_input.cpp).
Keep [reader registration and both initial markers](input_connections.md#readiness-and-authority).
Acquisition can complete unfocused. Publication additionally requires
eligibility, acknowledged barriers and [native cutover](#native-cutover).

Use [desktop ingress](../../platform/runtime/desktop_input.cpp) as the
authority for generations, suppression and recovery. Use its desktop epoch
for pending baseline work and its text epoch for composition and unfinished
commits. Action-only recovery preserves text. Keep native identifiers where
needed to match a request reply, event target or source axis. Avoid a second
set of generation counters in the adapter.

Follow hierarchy and device changes. Switching between a mouse and touchpad
can change axis metadata without changing the desktop owner. Discard affected
history on removal, ID reuse or capability change. If the master pair changes,
re-establish it through existing desktop recovery. Close the desktop if a
trustworthy pair cannot be established.

## Host dispatch and ordering

Extend [X11 dispatch](../../platform/native/x11/window_x11.cpp) to merge
input with window events and replies. Check extension, event type, lengths,
masks, device and target before decoding. Preserve synthetic-event filtering
and legitimate manager messages. Route checked desktop errors to the owning
operation. Keep queue order for events sharing a request sequence. Use the
existing wrap-aware reply ordering, retain removed events across turns,
recheck [buffered XCB work](https://xcb.freedesktop.org/manual/group__XCB__Core__API.html)
after socket reads and flush before parking.

The [readiness guard](../../platform/runtime/platform_runtime.cpp)
can skip dispatch on a quiet socket. Report [runnable work](../../platform/runtime/platform_runtime.cpp)
when attachment, capture, epoch changes or unfinished translation need service,
including after a late command or mapper turn. Host can park
while waiting solely for a reply, focus or reader acknowledgement. Preserve [LP03 source
renewal and deadlines](linux_host_wait_and_x11_window.md#wait-source-and-ownership).

Keep alternating service priorities and the 2 ms Platform allowance. Count
all native work within 64 steps and half the remaining time up to 500 µs.
Retain [mapper budgets](input_mapping.md#work-budgets-and-pressure) and
[bounded ingress](desktop_input.md#ingestion-and-ordering). Prefer asynchronous
requests. Confine potentially blocking [keymap imports](https://github.com/xkbcommon/libxkbcommon/blob/xkbcommon-1.6.0/src/x11/keymap.c)
to preparation and map changes. The [LP04 blocking limitation](linux_host_wait_and_x11_window.md#unresponsive-x-server)
and long-call diagnostics apply. Recheck authority and buffered work on return.

Stamp observations with [Platform awake nanoseconds](../../platform/runtime/platform_input.cpp).
Keep wrapping X timestamps private. Equal times retain observation order.
Keep [grouped transitions and raw-before-semantic order](../../platform/runtime/input_mapper.cpp)
and the [reader's shared action/text sequence and watermark](../../framework/platform/input_reader.hpp).

## Keyboard and committed text

### Physical controls and layouts

Map verified XKB position names and aliases to [existing controls](../../platform/runtime/input_plan.hpp).
For example, `AC01` remains `key_a` when the active layout produces another
letter. Leave ambiguous positions unknown. An unmapped position can still
produce text.

Translate with the press's pre-event [XKB modifiers and group](https://xkbcommon.org/doc/current/group__state.html).
Apply server state notifications once. Track left/right Shift, Ctrl, Alt
and Meta with either-side controls and AltGr. Recognise level selection from the
active mapping, preserve genuine Ctrl and leave synthetic Ctrl pairing to
Windows. Publish resulting modifier masks even when the pointer is stationary.
Lock positions remain physical keys. Effective locks influence translation.

| Change | Handling |
|---|---|
| Layout group | Update translation in order, reset unfinished composition and refresh modifier interpretation without inventing presses. |
| Keyboard map, relevant names or keyboard replacement | Refresh the server map, state and position lookup. Discard stale translation and preserve reliable held controls. A refresh alone leaves capture and unrelated actions intact. |
| Physical state or event continuity becomes unreliable | Use existing desktop cancellation and [baseline recovery](#native-cutover). Avoid a separate keyboard recovery protocol. |

### Repeat and composition

Use XI2 `KeyRepeat`. Preserve native text repeat and [opt-in editing pulses](../../platform/runtime/input_configuration.cpp).
A repeat cannot start a new press, qualify a release or revive a cancelled
action. Translate each eligible press once. Resolve its physical transaction
and resulting text before later input. Editing actions produce no extra
control characters. Respect layout selectors such as AltGr when suppressing
shortcut text.

Load Compose data for the user's effective character locale without changing
the process locale. If no usable table is available, report the limitation
once and continue [ordinary XKB text translation](https://xkbcommon.org/doc/current/group__state.html).
Text enablement still succeeds under the usual authority checks. Dead-key
and Compose sequences are unavailable in this case.

With Compose active, retain a partial sequence without blocking dispatch.
On an invalid sequence, allow the cancelling key's printable result
through once. Windows dead-key cancellation can differ. Validate completed
UTF-8 with SuiteUTF and submit complete scalars through the [existing path](../../platform/runtime/desktop_input.cpp).
Bound multi-scalar expansion across turns. Discard stale remainder when the
text epoch changes. Discard malformed text, report valid text lost to storage
pressure and never log typed content.

## Pointer and scrolling

Use signed fractional client coordinates, +X right and +Y down, including
outside the client during capture. LP04's 96 DPI gives 1:1 logical units
on Linux. Keep Windows conversion at the observation's DPI. Preserve unknown
state. Map logical buttons 1, 3, 2, 8 and 9 to primary, secondary, middle,
X1 and X2. Group each change with position and resulting known/value masks.

Preserve [fractional wheel steps](desktop_input.md#pointer-packets-and-capture)
with positive horizontal right and positive vertical wheel-up. Respect server
remapping. Include both axes, position and observed state together.

- Decode sparse [XI2 scroll valuators](https://xorg.freedesktop.org/archive/current/doc/inputproto/XI2proto.txt)
  by source and axis. Divide the change by the signed increment and reverse
  the XI vertical convention. Reject non-finite values and zero increments.
- Reset affected history after delivery gaps, uncaptured re-entry, action
  cutover or device changes. Use a trustworthy starting value when available.
  Otherwise the first sample establishes history and its movement is lost.
- Prefer a usable scroll axis and ignore its emulated button copies. Otherwise
  use XI button presses 4/5 for vertical +1/−1 and 6/7 for horizontal −1/+1.
  Count each occurrence once. Releases and baselines produce no scroll.

## Capture and release

Track only Morphic's outstanding operation and confirmed native ownership.
An automatic X11 grab creates no Morphic grant. Pointer leave alone gives
no evidence of loss. Keep [public grant checks](desktop_input.md#pointer-packets-and-capture)
and [revocation reporting](../../platform/runtime/input_connection.cpp).

1. Apply [existing admission checks](../../platform/runtime/platform_input.cpp)
   and serialise capture operations. Issue `XIGrabDevice` on the master pointer
   with the client as grab window, owner-events false, appropriate pointer
   masks and both devices asynchronous. Windows can confirm immediately.
2. Process earlier events before the reply. Recheck the owner, transition,
   action generation, eligibility and shutdown. A text-only change leaves
   a pending request or current grant intact. Publish the request ID as grant
   only on authorised success. Denial fails just the request.
3. An explicit release requires the exact grant. Withdraw logical authority
   immediately.
   Order `XIUngrabDevice` before a subsequent reply and check for errors
   before completing cleanup or admitting another grab. Settle superseded
   successful grabs the same way. Preserve unresolved cleanup on failure.
4. Revoke on action invalidation, focus loss or closure. Use reliable evidence
   such as loss of viewability or device removal. For unexpected loss of a
   valid grant, use [action-only cancellation](../../platform/runtime/platform_input.cpp).
   Avoid double cancellation on expected release. Never reacquire automatically.

**Example.** Focus is lost before a successful grab reply arrives. Release
the native grab and complete the request without a grant. Returning with the
button held cannot restart the drag or turn its release into a click.

## Native cutover

Keep [native cutover](desktop_input.md#native-cutover-and-recovery) and
[reader acknowledgement](input_connections.md#publication-ordering-and-recovery).
A reader can acknowledge while old input is still buffered in XCB.

1. Gate affected publication immediately. On eligible action recovery, batch
   `QueryKeymap` for the verified core keyboard and [`XIQueryPointer`](https://xorg.freedesktop.org/archive/current/doc/inputproto/XI2proto.txt)
   for the paired master pointer. The latter supplies extended buttons, signed
   position and the paired keyboard's XKB modifiers and group. Reuse current
   focus confirmation or include a focus query if needed.
2. Use the batch's last reply as the ordering point. No preliminary round
   trip or separate modifier query is needed. For text-only cutover use a
   reply to a request issued after the change, issuing a small query if
   necessary. Leave the action baseline alone.
3. Process or suppress older input in order, including any event retained
   across turns. Discard superseded work. Retry a sample only if intervening
   events make it inconsistent. Later motion or unrelated window traffic
   should not trigger a retry. Host never blocks waiting for an empty queue.
4. Report the valid point to [desktop_quiet](../../platform/runtime/desktop_input.cpp)
   with the applicable epoch. Let ingress and the mapper finish the baseline
   or selective text change. For a text-only change, drain the
   [prefix already in ingress](desktop_input.md#native-cutover-and-recovery)
   without waiting for later pointer motion to stop. Continue in bounded turns. Never resample on
   ordinary idle passes.

Preserve [per-binding rearming](input_mapping.md#rearming-and-cancellation).
Held primaries produce no initial press or release pulse and must return
to neutral. A held modifier may qualify a fresh primary. Ingress history
loss cancels once with durable accounting. Output overflow recovers the
affected stream. Never replay a published prefix.

**Example.** During a drag, a dead key for field A has a following key queued
when field B becomes the text target. Discard the unfinished sequence and
old text even if B is acknowledged first. Keep the mouse contribution,
capture and permitted keyboard actions. A fresh press can enter text into B.

## Focus, failure and retirement

Keep LP04 focus reporting separate from delivery eligibility. Use
[X11 focus mode and detail](https://www.x.org/releases/current/doc/xproto/x11protocol.pdf)
to recognise actual focus loss, unmap and temporary keyboard-grab interruptions.
A stale query cannot reopen a later interruption. Reconfirm eligibility and
recover before resuming. Continue servicing input during manager movement
and resizing. Geometry or occlusion alone cannot cancel a gesture. Keep
Windows modal handling unchanged.

- Preserve headless loading and `unavailable` for window creation without a
  display. Contain desktop preparation failures within acquisition while
  the window is healthy. Close an active desktop if reliable recovery fails.
- Preserve controller veto for ordinary close and [LP04 controlled shutdown](linux_host_wait_and_x11_window.md#failure-cancellation-and-recovery)
  on unexpected established window or connection loss.
- Follow [input retirement](input_connections.md#wakes-and-retirement).
  Settle native operations, end reader and notification access and establish
  quiescence before reclaiming storage. Keep [the dependent window](../../platform/runtime/platform_runtime.cpp)
  alive through desktop retirement. Timeout cannot prove cleanup.
- On the same window, reacquire with a fresh desktop token and cutover.
  Discard old events, composition, scroll history and grants. Keep the wait
  source. Window replacement gets a new connection, identity and wait
  generation even if the XID or descriptor is reused.

## Portability and dependencies

Apple's [key events](https://developer.apple.com/library/archive/documentation/Cocoa/Conceptual/EventOverview/HandlingKeyEvents/HandlingKeyEvents.html)
also separate text insertion from editing. Qualify [drag delivery](https://developer.apple.com/library/archive/documentation/Cocoa/Conceptual/EventOverview/EventArchitecture/EventArchitecture.html)
and [precise scrolling](https://developer.apple.com/documentation/appkit/nsevent/hasprecisescrollingdeltas)
on macOS when hardware is available. Avoid assuming a fixed conversion
from trackpad distance to wheel steps. No macOS qualification is claimed.

Follow [LP04 private linking](linux_host_wait_and_x11_window.md#xcb-and-build-boundaries)
for the adapter in Platform, the acceptance variant and MorphicTests. Keep
XTEST test-only. Direct linking requires the runtime libraries even headlessly.
Window-only fallback applies to missing server capabilities.

Linux System Administrator verified XI 2.4 and XKB 1.0 on the workstation
and installed `libxcb-xinput-dev`, `libxcb-xkb-dev`, `libxcb-xtest0-dev`
(1.15-1ubuntu2), `libxkbcommon-dev` and `libxkbcommon-x11-dev` (1.6.0-1build1).
Keep machine setup with Administration. Isolate the `explicit` field in the
installed `xcb/xkb.h` inside the Linux adapter. Leave system headers unchanged.

Check [CMake](../../CMakeLists.txt), Visual Studio projects and filters,
[fixture parity](../../tests/input_host/check_sources.py), [header policy](../../policy/morphic_policy.cfg)
and [Linux CI](../../.github/workflows/linux-ci.yml), including layout and
Compose data.

## Validation layers

Keep synthetic, injected and physical evidence separate. Record effective
workers, source mode and gaps.

| Layer | Evidence to collect |
|---|---|
| Existing portable and [Host pressure suites](input_host_integration.md#queue-pressure-scenarios) | Reuse coverage of mapping, ring limits, loss, marker acknowledgement, cancellation, rearming and reader retirement. Add only missing regressions for changed behaviour. |
| Build and headless | Linux x86-64 C++17, GCC and Clang Debug and Release. Check source extraction, policy, dependencies and existing headless cases for absent and invalid `DISPLAY`. Retain Windows x64 and Win32 regression coverage. |
| Deterministic adapter cases | Layout, lock, AltGr and repeat translation, missing Compose data, malformed and multi-scalar commits, sparse axes, emulated scroll, source switches, timestamp and request wrap, split budgets, inconsistent samples and late capture replies. |
| [Isolated X11](../../tests/host_pump/run_x11.py) | Use an independent [XTEST client](https://www.x.org/docs/Xext/xtest.pdf) only on authenticated Xephyr locally or Xvfb in CI. Check actual selection, held controls, focus, remapping during a drag, competing grabs, resize traffic and buffered cutover. Simulate missing server capabilities in the adapter if necessary. |
| Physical desktops | Check ordinary and full-screen windowed use, available layouts, dead keys, Compose, independent Ctrl and AltGr, buttons, fractional scrolling on both axes, outside-client drag, Alt+Tab, move, minimise and restore. Compare [Windows behaviour](desktop_input.md#running-the-harness) on changed paths. Use transient feedback without logging typed text. |

### Real Host acceptance

[The runner](../../tests/input_host/run_tests.py),
[setup](../../tests/input_host/execution.cpp) and [native scenario](../../tests/input_host/execution_scenarios.cpp)
provide a desktop-only path. The Executive verifies the X11 descriptor
and skips controller setup. Windows and synthetic modes remain available.
No rendering session is needed. The [build guide](../project/building_and_testing.md#linux-x11-input-acceptance)
covers isolated servers and passive desktop runs.

Run production Platform with **one and two effective Host workers**. Verify
idle acquisition, unfocused readiness, actual ordered text, editing, pointer,
wheel and action payloads through the [consumer](../../tests/input_host/execution.cpp).
Check text retargeting, capture, progress under traffic, idle parking,
desktop and window replacement, and shutdown with unread input. Require
retirement and unload. Use the instrumented native variant only when private
observations are needed. Leave exact capacity and timing exercises to the
existing fixtures.

## Implementation record

### Desktop preparation

The [window adapter](../../platform/native/x11/window_x11.cpp) services
attachment and retirement on the existing connection. The
[private input adapter](../../platform/native/x11/input_x11.cpp) checks the
XI version, core keyboard and client pointer, verifies both directions of
the master pairing and selects XI and XKB events. A later reply orders the
two checked selections before keymap and state import. Extension discovery
and xkbcommon setup can still block inside a native dispatch call.

The first section kept successful preparation gated while native delivery
was under construction. With capture integrated, acquisition can proceed
to the reader handshake after preparation. Missing server capabilities
still return `unsupported` and leave window-only use available.

On 17 December 2026, GCC Debug passed 39,084 PlatformInput checks,
including the five-second eligible deadline, time remaining after three
seconds, late failure and cleanup across eight mapper pages. The
[preparation fixture](../project/building_and_testing.md#x11-desktop-preparation)
passed 15 checks on authenticated Xephyr, including a forced selection
error between two successful imports on one window. No input was injected.
An XI1-only version request rejection is covered by compile-time checks.
Missing server capabilities were simulated in the runtime fixture.

The headless window test, policy and 11 source extraction tests passed.
ELF inspection found XI and XKB dependencies only in Platform, Input
Platform and MorphicTests.

### Ordering and recovery

The [X11 pump](../../platform/native/x11/window_x11.cpp) uses the window
reply queue for action baselines and text ordering points. Window refresh
and recovery alternate when both are ready. A non-repeat key change between
the keyboard and pointer samples invalidates the pair. Motion does not.
Events with the same sequence as a reply follow it in their original
queue order. An interrupted focus query cannot reopen delivery during a
keyboard grab. Eligibility also requires a viewable, non-iconic client.

[Desktop ingress](../../platform/runtime/desktop_input.cpp) retains the
first certified point for the current cutover. A text-only change drains
the prefix under keyboard inhibition before accepting later work for
mapping. The adapter can queue new transactions behind that prefix.
The [mapper regression](../../tests/test_suites/InputMapper_test_cases.cpp)
retargets during a captured drag, queues stale and fresh text, adds motion
on every turn and checks shortcut rearming on exit from text mode.

GCC Debug passed 39,436 PlatformInput checks on 17 December 2026, including
sequence wrap, malformed event masks, focus interruption, stale samples
and parking while a reply or acknowledgement is outstanding. The Xephyr
probe passed 27 checks including baseline replies and malformed lengths.
The real Host passed the buffered, flood and iconic window cases on Xephyr
with two effective workers. These cases tested window progress without
injecting desktop input.

### Keyboard and text implementation

The [keyboard adapter](../../platform/native/x11/keyboard_x11.cpp) resolves
the existing physical positions by name, including XKB aliases, and leaves
collisions unknown. Layout changes can alter the AltGr interpretation of
a held key. A private mapper flag distinguishes that update from a physical
edge. Normal symbol changes leave the physical lookup and capture intact.

Translation uses the XI press's modifier and group state. The adapter
consults the character locale in `LC_ALL`, `LC_CTYPE`, `LANG` order and
falls back to `C`. It suppresses library diagnostics that could expose
Compose strings. A missing table leaves ordinary layout translation
available. Each commit has room for 256 UTF-8 bytes. SuiteUTF validates
the entire string before any scalar goes to ingress. An oversized commit
uses text overflow recovery. Dispatch drains one scalar per native step
before taking the next event or reply and checks the text epoch each time.

On 17 December 2026 GCC Debug passed 39,753 PlatformInput checks.
Deterministic tests covered US and German layouts, Caps Lock, independent
Ctrl and AltGr, repeat admission, a missing Compose table, cancelled
composition, malformed and oversized commits, retargeting between scalars
and modifier reconciliation during a drag. Authenticated Xephyr passed
71 preparation, baseline and map refresh checks. These results precede
end-to-end X11 delivery and physical keyboard qualification.

### Pointer and device changes

The [pointer adapter](../../platform/native/x11/pointer_x11.cpp) interprets
signed 16.16 client positions and retains scroll history separately for
each source and axis. Within the 256 source slots it selects a preferred
class per direction when available. Sources without usable classes use
wheel buttons. A first sample without a trustworthy predecessor establishes
history. Subsequent deltas subtract integral and fractional parts separately
before dividing by the signed increment. The adapter skips emulated copies
in either direction between wheel buttons and scroll valuators.

The button mask reflects the pre-event state. Apply the changed button
before publishing its packet. A conflicting mask can repair another
button's state without creating a press or release pulse. Delivery gaps,
action baselines and changes to a source invalidate scroll history.

A change to the master pair starts recovery on the existing connection.
Clear old selections independently so a vanished device cannot prevent
clearing the others. Retain the first post-selection notification while
the new selection is being confirmed. Discard stale input from the previous
selection and recheck the pair before resuming.

GCC Debug passed 39,822 PlatformInput checks on 17 December 2026.
Deterministic cases covered fractional movement, buttons, sparse axes,
signed increments, gaps, source changes, emulation and sequence wrap.
Authenticated Xephyr passed 259 checks including simulated pair removal
and actual reselection with reused IDs. A separate isolated probe created
and removed a master, changed a slave attachment and used XTEST motion.
It confirmed the XCB event layout and a zero source ID during detach.
Physical scrolling remains unqualified.

#### Xorg pointer query padding

On 19 December 2026 an [LP07 observation](linux_controller_input.md#desktop-setup-and-boundary-acknowledgement)
failed while checking the selected master pointer. Ritchie authorised
one read-only XI 2.1 class metadata query and approved the following
correction. The master pointer reply was 81 words long. Its seven
classes started at word 8 and occupied 71 words. Their lengths were
15, 11, 11, 11, 11, 6 and 6. Two words remained. The diagnostic
collected class counts, types, lengths and identifiers. It did not
inspect the tail.

In [Xorg 21.1.12](https://www.x.org/releases/individual/xserver/xorg-server-21.1.12.tar.xz),
`Xi/xiquerydevice.c` includes space for an eight-byte gesture class
when sizing the device. `ShouldListGestureInfo` omits that class from
the list for a client negotiating XI 2.1. The server allocates zeroed
storage and transmits the original length. This explains how an
eight-byte zero tail can arise.

Accept an exact reply or precisely two zero words after the declared
classes of a single master pointer query. Keep the class bounds and
the XI 2.1 negotiation. Reject all other extra bytes and retain exact
consumption for device change events.

The [controlled reply](../../tests/test_suites/PlatformInput_test_cases.cpp)
with the observed lengths and a synthetic zero tail failed before
correction. GCC Debug then passed 112,132 PlatformInput checks. Exact
and zero-padded replies selected the same scroll axes. One or three
extra words, either nonzero word, truncated or malformed classes,
multiple devices, the wrong master type and padded events failed.

### Native capture and delivery

The [runtime](../../platform/runtime/platform_input.cpp) retains the
command completion and checks authority when issuing a grab and when
receiving the reply. A change affecting only text leaves the request
valid. The [X11 adapter](../../platform/native/x11/input_x11.cpp) keeps
the requested master ID until ownership is settled, even if the active
pair changes. Grab denial ends the command without closing the desktop.
An unauthorised success still needs a checked ungrab.

An explicit release removes the grant before native cleanup. A later
focus reply orders the ungrab check. Until that check finishes, another
grab cannot begin and the desktop cannot retire normally. Unexpected
loss of a confirmed grab cancels actions and preserves text. Ordinary
crossings leave the grant intact.

If native cleanup fails, the failure closes the window and starts
controlled shutdown. The non-reusable window retains unresolved ownership
until its dedicated connection disconnects. Quiescent input can retire
so its consumer can then relinquish the window. No timeout substitutes
for consumer quiescence.

On 17 December 2026 GCC Debug passed 41,841 PlatformInput checks,
including delayed grants across focus loss, replacement, request
cancellation, text enablement and closure. The text test confirmed a
pending text marker at grant time and checked the grant after reader
acknowledgement. Deterministic cases covered connection and release
failure. Authenticated Xephyr passed 462 checks. A competing XCB client
verified exclusion, release, denial, reacquisition and release at
retirement. These checks used the Platform fixture before Host acceptance.

### Host integration

The [independent driver](../../tests/input_host/x11_driver.py) checks the
server process behind the XCB socket before injecting events. The Executive
signals test steps and the window ID, compares expected text in memory and
checks the action and text sequence through the public reader. A second
desktop acquisition reuses the window. A third requires a new window and
a fresh connection token. Shutdown deliberately leaves input unread.

The [desktop lifetime regression](../../tests/test_suites/PlatformInput_test_cases.cpp)
delays the provider's offer result until the consumer has already released
its prepared view and reported quiescence. Platform retains the proof,
checks the returned borrow and retires it. A cancellation received before
desktop dispatch prevents starting a native attachment.

On 17 December 2026 the PlatformInput suite passed 41,999 checks in each
of GCC and Clang Debug and Release. These include queued cancellation,
early return and exact Platform awake timestamps across an XI timestamp
wrap. The GCC Debug isolated probe also verified competing grabs. Production Platform ran without
input tracing or controller acquisition. All four external Linux builds
passed 43/43 CTests each with `DISPLAY` unset, including missing and
invalid display names and synthetic pressure coverage. Policy reported
zero errors and warnings. In each build the XI2 and XKB libraries appeared
only in Platform, Input Platform and MorphicTests. XTEST appeared in no
engine binary.

The local matrix preceded the final timestamp assertions. After adding
them, all four builds passed the focused suite above. Authenticated
Xephyr also passed the reader's nondecreasing timestamp check on GCC
Debug with one worker and Clang Release with two.

| Mode | Effective workers | Evidence |
|---|---|---|
| Authenticated Xephyr and XTEST, GCC and Clang Debug and Release | 1 and 2 in each | All eight runs started unfocused, then verified actions, editing and text ordering, wheel and button payloads, retargeting with unread text, a US to German layout change during a captured outside drag, resizing and held-key recovery. The final window closed with unread actions. Both modules unloaded. |
| Idle interval on Xephyr | 1 and 2 | The Host process used 10–50 ms of CPU over a 350 ms sample. GCC Debug recorded two consumer service passes for each worker count. The measurements do not identify individual system calls. |
| Workstation X11 desktop, passive GCC Debug | 1 and 2 | Both ordinary and full-screen windowed requests established the requested mode without fallback. Each run acquired two desktop connections on the first window and another on its replacement, then unloaded both modules. No injected input or grab on the workstation. |

Shutdown with unread input returns consumer access and leaves configuration
retirement to Platform shutdown. The fixture verifies unload without claiming
an explicit configuration retirement acknowledgement for that case.
Physical keyboards and pointing devices, actual smooth scrolling and the
interactive Windows desktop remain outside this automated evidence.

### LP05 display refresh · 18 December 2026

Both Debug jobs in the [hardware identity run](https://github.com/Morphic-Void/the-morphic-engine/actions/runs/50220615732)
passed all 43 CTests, then exceeded the 150 ms idle CPU limit. GCC used
170 ms and Clang used 180 ms in 350 ms. The sample included work on the
cold display report. The isolated input consumer now acquires that report
before sampling and retains it throughout the idle interval.

After sampling, the consumer requests a refresh. The driver resizes the
window and supplies ordered key, wheel and button input while the request
is pending. The consumer records the observation time and saves the refreshed
report. GCC Debug used 40–50 ms of idle CPU with one and two effective
workers on authenticated Xephyr and Xvfb. The limit and duration are unchanged.
