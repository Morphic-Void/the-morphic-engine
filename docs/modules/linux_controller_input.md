# Linux controller input

**[LP07](../backlog/linux_parity.md#lp07) · Implementation and USB observations · 19 December 2026**

LP07 adds Linux acquisition of standard gamepad reports. Platform
already owns discovery publication, assignment, mapping and delivery. Linux
x86-64 comes first. A window can affect eligibility, but finding and reading
a controller must work without X11. Preserve Windows and headless operation.
SteamOS, Steam Input, wireless qualification and vendor extensions are separate.

The [witnessed runs](#witnessed-usb-observations) cover the Xbox Series
and DualSense over USB, including two-pad overlap, disconnect isolation
and closing with input active. See the [held unplug](#held-unplug-and-reconnection)
for the release observed before disconnect. Ritchie [deferred](#deferred-hardware)
the Xbox One and the three-pad runs.

## Discussion and decisions

**Direction from Ritchie, 19 December.** Prefer a route that will minimise
changes for SteamOS. Keep the initial implementation simple and leave room
for non-standard controllers used by disabled players. All three USB pads
can be connected together. Simultaneous operation is physically awkward.
Plan short overlaps and let automated checks carry the sustained load.

**Agreed on 19 December.** Ritchie chose A–F below.
The initial recommendation for udev-assisted discovery changed after
reviewing [Steam runtime behaviour](#steamos-and-accessibility). After
considering the [first-press tradeoff](#preserving-the-first-press),
Ritchie preferred accepting the first deliberate press even at some risk
of a false action. He requested independent design review in the originating
chat. After that review he authorised implementation, including the three
safeguards below.

| Area | Direction | Tradeoff |
|---|---|---|
| A. [Acquisition](#acquisition-options) | Direct evdev and directory discovery without udev | No new library. Morphic owns hotplug, report assembly and recovery. |
| B. [Mapping](#standard-controls) | Separate layout selection, initially the Xbox pair and DualSense over USB | Smaller coverage than SDL. Avoid guessing button positions. |
| C. [Availability](#discovery-and-lifetime) | Keep a functioning catalogue ready through individual access failures | Consumers can distinguish access errors from clean absence, with one aggregate error. |
| D. [First press](#preserving-the-first-press) | Accept the first eligible press after a complete initial baseline, without requiring prior movement | A late initial report of a held control can cause a false action. |
| E. [Scheduling](#host-and-shutdown) | Check live devices at existing Host opportunities and scan periodically for arrivals | No controller wake while parked. Measure before revisiting the wait design. |
| F. [Evidence](#review-and-validation) | Four review sections and a separate witnessed pass with brief overlaps | Automated results can stand independently of hardware availability. |

### Independent review

1. **Superseding baselines.** An outstanding request can stay pending
   while its owner changes. Invalidate unfinished acquisition on assignment,
   context change, eligibility change or renewed recovery. A pending bit
   alone cannot distinguish a continuation from a new request.
2. **Recovery boundary.** Use controlled reports and queries to prove
   that input incorporated into a baseline cannot replay and that the
   first genuine eligible press afterwards survives. Continuous movement
   must allow recovery or produce an observable failure. A second loss
   invalidates unfinished recovery. Retain partial packets across ordinary
   budget stops and discard them on invalidation. Keep the first-open
   ambiguity separate from known holds, focus return and history loss.
3. **Discovery diagnostics.** Distinguish clean absence, a denied candidate
   open, insufficient information to classify a visible node and failure of
   discovery itself. Missing or inaccessible metadata cannot establish clean
   absence. Keep usable devices available through individual failures and
   report degraded discovery in the existing catalogue snapshot.

The comparison and rejected options explain the decisions. The proposed
mapping details, scan interval, fixture display and test sequences below
are guidance for review. Preserve the existing [controller contract](controller_input.md)
apart from the documented Linux first-open limitation.

## Evidence at the baseline

- At `badf30e` Linux selected the [unavailable adapter](../../platform/native/unsupported/controllers_unsupported.cpp).
  The [private interface](../../platform/native/controllers.hpp) has startup,
  dispatch, read, destruction and an optional synchronous eligibility hook.
  [Catalogue subscription](../../platform/runtime/controller_catalogue.cpp)
  or [controller acquisition](../../platform/runtime/platform_input.cpp) starts
  it once, even for an explicitly unassigned pipe. Ordinary window creation
  needs no controller. Subscription readiness says nothing about device readiness.
- The [Windows adapter](../../platform/native/windows/controllers_windows.cpp)
  manually dispatches GameInput, checks the standard layout, owns references
  and walks ordered readings. It distinguishes an expired cursor still pointing
  to the current reading from missing history. The [USB record](controller_input.md#usb-physical-acceptance-10-november-2026)
  documents a false neutral after focus loss. A held button reactivated when
  the stick moved, despite passing assertions. Windows now waits for a reading
  strictly newer than the return cutoff. Keep that guard and its [tests](../../tests/test_suites/GameInput_test_cases.cpp).
- [Shared ingestion](../../platform/runtime/controller_input.cpp) turns a
  [complete reading](../../platform/native/controller_types.hpp) into 14 digital
  controls, two vectors and two independent scalars. It skips a busy mapper.
  [Mapping](../../platform/runtime/input_mapper.cpp) handles conditioning,
  suppression and binding-local rearming. The [connection](../../platform/runtime/input_connection.cpp)
  owns cancellation, generations and the 256-record ring. The
  [reader](../../framework/platform/input_reader.hpp) validates the boundary
  and supplies device and clock identity for each event.
- Keep [input service 2 version 4](../../framework/platform/input.hpp),
  [catalogue V1](../../framework/platform/controllers.hpp), configuration
  format 1, control IDs and 48-byte action records. No public contract change
  appears necessary. Bring any such need back for discussion under the
  [versioning rules](../../AGENTS.md#versioning-and-compatibility).

### Available hardware

Ritchie confirmed that one Xbox pad is attached to the server and both
Xbox pads and the DualSense are available in any combination. On 19 December
read-only sysfs metadata showed the Microsoft Xbox Series S|X Controller
(`045e:0b12`, USB) using `xpad`. Its absolute-axis mask `0x3003f` advertises
X, Y, Z, RX, RY, RZ and both hat axes. Kernel `6.8.0-155-generic` has evdev
built in and the installed module aliases match `hid_playstation` to the
[DualSense USB ID](https://codebrowser.dev/linux/linux/drivers/hid/hid-ids.h.html#1274)
`054c:0ce6`. No device was opened. Access, mappings, physical response
and simultaneous operation on Linux remained unverified at that checkpoint.

During implementation, sysfs showed both the Series and DualSense USB
gamepad interfaces with axis mask `0x3003f`. The session had read access
to both gamepad nodes. The DualSense also exposed separate motion and
touchpad nodes without read access. Their key masks lack the gamepad
controls, so discovery can exclude both before opening a node. These
checks used metadata and filesystem access queries only.

## Acquisition options

Discovery tells us which nodes might be usable. Reading and mapping them
are separate choices. None requires taking ownership of the X11 event stream.

| Approach | What it provides | Cost or gap |
|---|---|---|
| [evdev](https://docs.kernel.org/input/event-codes.html) with sysfs and directory scans | Kernel interfaces only. Capability bits, current values, ordered packets and explicit overrun. | Own filtering, directory absence, permissions, rescans and layout exceptions. Optional [inotify](https://man7.org/linux/man-pages/man7/inotify.7.html) requires handling watch replacement and overflow. |
| evdev plus [libudev](https://man7.org/linux/man-pages/man3/libudev.3.html) | Device properties, parent information and a [monitor descriptor](https://github.com/systemd/systemd/blob/main/src/libudev/libudev-monitor.c). Filter candidates before opening input nodes. | Adds a development and runtime dependency. Properties cannot establish a layout, access or continuous identity. Upstream favours [sd-device](https://man7.org/linux/man-pages/man3/sd-device.3.html) in libsystemd for new projects. |
| [libevdev](https://www.freedesktop.org/software/libevdev/doc/latest/group__events.html) with either discovery route | Wraps queries and tracks state through [synchronisation](https://www.freedesktop.org/software/libevdev/doc/latest/syn_dropped.html). | Another library. Still need discovery, profiles, framing, timing and cancellation. Recovered differences cannot be played as actions. |
| [SDL3 Gamepad](https://wiki.libsdl.org/SDL3/CategoryGamepad) | Broad maintained mappings, hotplug, [connection IDs](https://wiki.libsdl.org/SDL3/SDL_JoystickID) and driver selection. [Gamepad initialisation](https://wiki.libsdl.org/SDL3/SDL_Init) brings joystick and events without requiring video. | Own SDL subsystem lifetime, event pumping, background policy and mapping updates. Prove coherent reports, bounded draining, loss detection and freshness per driver. [Axis event time](https://wiki.libsdl.org/SDL3/SDL_GamepadAxisEvent) uses SDL's clock. |
| [GLFW gamepad polling](https://www.glfw.org/docs/3.3/input_guide.html#gamepad) | Standard state and a mapping database. | Sampling current state alone loses a press and release between polls and supplies no report history or source timestamps. |

**Decision A.** Use direct evdev and one discovery path based on visible
`/dev/input/event*` nodes and sysfs. No new runtime library.

Keep Linux headers private, limit the unavailable fallback to other targets
and mirror project/filter entries through the [source check](../../tests/input_host/check_sources.py).
Check the [three consumers](../../CMakeLists.txt) MorphicPlatform,
MorphicInputPlatform and MorphicTests. Refer any workstation packages,
session permissions and hardware prerequisites to **Morphic Linux Administration**.

### SteamOS and accessibility

The initial libudev proposal offered candidate filtering and a monitor.
A [Steam Runtime maintainer's investigation](https://github.com/ValveSoftware/steam-runtime/issues/550)
describes missed udev hotplug messages across container namespaces and
direct enumeration in SDL and Proton. This risk depends on the launch
environment. Direct enumeration avoids relying on that channel.

SDL has the strongest ready-made mapping and [Steam filtering](https://partner.steamgames.com/doc/features/steam_controller/getting_started_for_devs)
support. Its [Linux evdev path](https://github.com/libsdl-org/SDL/blob/main/src/joystick/linux/SDL_sysjoystick.c)
can consume several packets in one update and handle `SYN_DROPPED` internally
by polling current values. The [joystick update notification](https://github.com/libsdl-org/SDL/blob/main/src/joystick/SDL_joystick.c)
does not prove a one-to-one match with kernel reports. A missed release and
repress can look like a continuous hold. That leaves Morphic without a
reliable cancellation signal on this path. Revisit SDL if those guarantees
can be demonstrated for the selected drivers.

[Steam Input emulation](https://partner.steamgames.com/doc/features/steam_controller/steam_input_gamepad_emulation_bestpractices)
can expose a virtual Xbox controller on Linux. Later verify the runtime's
visible nodes, virtual layout, hotplug and simultaneous mouse input with
Steam Input enabled and disabled. Check that one pad cannot drive two pipes
via physical and emulated views. Keep source selection and duplicate
filtering private. Identical vendor/product IDs do not prove duplication.
No promise of zero changes, native Steam Input actions or Deck qualification.

Keep device lifetime and packet assembly independent of layout rules.
The first three pads are qualification targets. Avoid a product whitelist
in discovery. A future adaptive device or external remapper presenting a
known standard layout can reuse that path. An arbitrary switch bank or a
partial pad needs a separate decision on representing available controls
and user assignments. The current complete-reading interface gives no
per-control presence mask. Never assume a missing control was released.
Defer new configuration formats and multi-device composition.

## Standard controls

**Decision B.** [Layout selection and mapping](../../platform/native/evdev/evdev_layout.cpp)
cover the USB models in the Windows record. Physical confirmation on
Linux is separate.

Identify a layout by transport, vendor/product, driver evidence and actual
event capabilities and ranges. Use small reviewable exceptions per layout.
List readable but unsupported gamepads
as ineligible. Ignore unrelated interfaces, including separate touchpad
and motion nodes. Do not merge devices by name, model or USB parent.

The [kernel specification](https://docs.kernel.org/input/gamepad.html)
describes positions, but [Linux aliases](https://codebrowser.dev/linux/linux/include/uapi/linux/input-event-codes.h.html#387)
make `BTN_X` equal to `BTN_NORTH` and `BTN_Y` equal to `BTN_WEST`.
[xpad](https://codebrowser.dev/linux/linux/drivers/input/joystick/xpad.c.html#1114)
reports Xbox labels. [hid-playstation](https://codebrowser.dev/linux/linux/drivers/hid/hid-playstation.c.html#1474)
reports positions. Capability bits alone cannot settle the distinction.
These upstream examples guide the checks on the target kernel.

| [Morphic control](../../tests/support/input_schema.hpp) | Source and checks |
|---|---|
| South, East, West, North | Xbox `045e:02ea` and `045e:0b12` with xpad use `BTN_A/B/X/Y` respectively. DualSense `054c:0ce6` uses Cross, Circle, Square, Triangle in positional order. |
| Shoulders, stick clicks, Menu, View | `BTN_TL/TR`, `BTN_THUMBL/R`, `BTN_START/SELECT`. Check Options/Create on DualSense. Ignore Guide and extra buttons. |
| Up, Down, Left, Right | Use one complete representation. Prefer four `BTN_DPAD_*` keys, otherwise `ABS_HAT0X/Y` with negative left/up. Preserve diagonals and simultaneous changes. Never double-count both. |
| Left and right sticks | `ABS_X/Y` and `ABS_RX/RY`. Scale either side of the layout centre to −1…1 using checked ranges. Preserve positive right and invert Y to positive up. Check signed asymmetric and unsigned centred ranges. |
| Left and right triggers | Independent `ABS_Z/RZ` for these profiles, rest to full travel 0…1. Ignore digital duplicates. A shared axis or two digital buttons cannot represent both analogue values. |

Reject missing controls and degenerate ranges. Check arithmetic and clamp
normalised values. Keep radial dead zones, projections, trigger scaling,
hysteresis and neutral decisions in the [portable mapper](input_mapping.md).
Do not apply a second dead zone based on device `flat` values. Additional
axis conventions need their own evidence.

## Discovery and lifetime

**Decision C.** Start a bounded directory scan on demand. Keep a cursor
across pumps and schedule later passes at a modest interval. About half
a second is a starting point for measurement. Arrival can wait for that
pass. Consider directory notifications only if measured discovery delay
or scan cost warrants them. Check sysfs capabilities before opening event
nodes. Exclude desktop devices and avoid opening unrelated nodes. Open
read-only, nonblocking and close-on-exec, without grabbing. Verify the opened character device
against current discovery and query its ID, capabilities, ranges and
bounded UTF-8 name. Reconcile scan results with live handles before
declaring the initial pass complete.

- Give each admitted live handle a checked, increasing private instance.
  Let Platform issue its own session token. Repeated discovery of that
  live instance is harmless. Never inherit an assignment because a path,
  descriptor number, device number or descriptive ID matches. On replacement,
  retire the old instance first. A late removal must not detach its successor.
  If continuity cannot be proved, retire affected identities and rescan.
- Check disconnect and revocation even for unclaimed, suppressed or blocked
  devices. On hangup, removal or lost access discard retained input, close
  once and report departure. A read returning `failed` alone clears the
  pipe but leaves the catalogue entry. Withdraw unusable entries too.
  Preserve unrelated claims, contexts and the disconnected pipe's borrow.
- Use the existing [selection rules](controller_input.md#acquisition-and-assignment).
  Four exclusive pipes can share the catalogue of 16 devices. On excess
  arrivals record durable overflow and rescan when space returns. Keep discovery
  order for default selection. An empty pipe stays empty on arrival until
  the consumer assigns it. A reconnect requires a fresh token. Repeat
  enumeration on revision change, including claim changes.
- [evdev hangup and error](https://codebrowser.dev/linux/linux/drivers/input/evdev.c.html#619)
  on the old file distinguish an unplug and rapid replug between scans.
  Prioritise these over buffered input. Rescan promptly after a loss or
  capacity return. Do not infer departure from an incomplete scan. A pad
  attached and removed entirely between scans may never be catalogued.
  A [release delivered before detected removal](#release-before-detected-removal)
  can trigger an action even if the player kept the button held.

| Condition | Observable outcome |
|---|---|
| Discovery pending | `initialising`. Default and exact requests can return `busy`. Explicit unassigned is valid. |
| Healthy discovery, no visible devices | `ready`, count zero, error zero. Include an absent input directory on a headless host and retry discovery. Default succeeds unassigned. |
| One or all likely gamepads denied | Keep `ready` with an access error in the existing catalogue snapshot, even with count zero. No token for an unopened node. Keep healthy pads usable. Retry on change or bounded backoff and clear the diagnostic after a clean reconciliation. |
| Visible nodes with insufficient metadata | Keep `ready` with a distinct classification error. Skip uncertain candidates, preserve known usable devices and retry. |
| Discovery itself cannot start or fails irrecoverably | `unavailable` at startup or `failed` during service, with a native error. Existing shared failure handling revokes claims. Catalogue inspection and explicitly unassigned pipes remain possible. |

Keep diagnostics stable between changes. No permission alterations, elevated
execution or access to keyboard input as a fallback. Treat access restoration
after retirement as a new arrival.

### Linux discovery

The [adapter](../../platform/native/evdev/controllers_evdev.cpp) owns
the directory cursor, the candidate being examined and up to 16 live
files. It checks for hangup and error on the old descriptors before
advancing discovery. A completed scan schedules another after 500 ms.
Departure requests an earlier pass. If a directory walk misses an existing
entry, a direct path check distinguishes disappearance from an omission.

The [probe](../../platform/native/evdev/evdev_probe.cpp) compares the
sysfs device number with the character node and checks the key bitmap
before open. It checks the filesystem, inode and device number again
on the opened file and before admission. A new handle gets a new
instance even if all descriptive metadata matches its predecessor.

Read the backend state first. For a `ready` catalogue, `EACCES` or
`EPERM` takes priority over `ENODATA` for insufficient metadata, then
other per-device errors. Only one error is visible at a time. A clean
pass clears it. The count includes readable pads with unsupported layouts,
so check the eligibility and claim flags before choosing a device.

## Reports, time and recovery

The [decoder](../../platform/native/evdev/evdev_reports.cpp) uses the
[evdev packet boundary](https://docs.kernel.org/input/event-codes.html#ev-syn)
as the unit of observation. Accumulate changed keys and absolute axes in a
bounded working copy. Ignore key repeat as a press. Retain partial packets
across reads and budget stops. Commit the full state at `SYN_REPORT`, with
no invented order inside a report. Preserve consecutive reports even at
equal time. Never reduce an ordinary backlog to the latest state.

Select [`EVIOCSCLOCKID`](https://codebrowser.dev/linux/linux/include/uapi/linux/input.h.html#243)
with `CLOCK_MONOTONIC` before accepting history. Handle a
[clock selection flush](https://codebrowser.dev/linux/linux/drivers/input/evdev.c.html#194)
during setup. Reject a candidate if the required clock cannot be established.
Use the report timestamp, validate seconds and microseconds and convert to
nanoseconds with overflow checks. Increment a checked ordinal per delivered
observation. Keep the opaque domain and epoch separate from receipt awake
time and desktop order. Compare unread age against that same source clock.
A rollback invalidates continuity. Stop delivery, advance the affected epoch
through `controller_arrived` in dispatch and rebaseline behind the shared
clock boundary. Never clamp time or wrap identifiers.

1. **Open and recover.** Query current keys and every required absolute
   value. [Key queries can flush queued key events](https://codebrowser.dev/linux/linux/drivers/input/evdev.c.html#871).
   Separate queries are not one atomic report. Discard pre-cutover buffers,
   fold concurrent complete packets into the candidate state without actions
   and reach a clean packet boundary with the nonblocking queue drained.
   Retry inconsistent samples in bounded turns. Keep ingress inhibited if
   values are missing, invalid or inconsistent. Mark query-only baselines
   without source time.
2. **First open.** Begin [establishing a baseline](#preserving-the-first-press)
   during discovery. Do not wait for a new physical report every time an
   existing connection needs a current state.
3. **Assignment, context and focus.** Retain a trustworthy current state
   separately from unread history. Discard superseded work on each new
   baseline request. Latch aggregate focus/modal return synchronously,
   including between pumps and during discovery. Reconcile current state
   after return on a continuous handle. Suppressed input cannot replay.
   Keep delivery inhibited until fresh trustworthy state is available.
   Preserve independent neutral rearming and marker acknowledgement.
   Text focus alone does not suppress controllers.
4. **Loss.** On `SYN_DROPPED`, discard the partial packet through the
   next `SYN_REPORT` inclusive and resynchronise state. An overfull private
   buffer or unread history **older than 100 ms** also needs the shared
   history-loss path. Signal loss once per incident, cancel without release
   pulses, retain a proven connection and establish a fresh baseline.
   Never replay reconstructed edges. An idle current state does not expire.
   A lost connection instead requires departure and explicit assignment.

### Preserving the first press

The [first input user](https://codebrowser.dev/linux/linux/drivers/input/input.c.html#592)
can cause [xpad to start reading](https://codebrowser.dev/linux/linux/drivers/input/joystick/xpad.c.html#1899).
The [state queries](https://codebrowser.dev/linux/linux/include/uapi/linux/input.h.html#173)
do not date the last physical sample. The [input core](https://codebrowser.dev/linux/linux/drivers/input/input.c.html#341)
can omit an otherwise empty sync. A zero snapshot followed by A down
therefore has two possible explanations. The pad was held before open and
its first hardware state arrived late, or it was neutral and the player
just pressed A. Waiting a fixed interval, reading zero twice or checking
the timestamp of A down alone cannot distinguish those histories.

| Approach | Consequence |
|---|---|
| Accept the first eligible transition after a complete initial snapshot | Preserves a quick first press but can activate a held control whose initial report was delayed. |
| Always consume the first report after assignment or refocus | Discards a deliberate press even when the same open device has already supplied reliable state. |
| Require evidence of a normal report since discovery | Earlier activity can establish readiness, but a quiet pad's first deliberate press may still be lost. |

**Decision D.** Open during discovery and reconcile current keys and axes
when a baseline is requested. A complete, consistent initial state is
sufficient even if every value is neutral and no change has yet arrived.
Do not require a movement, delay or extra press. The baseline itself
publishes no actions. A control observed held stays suppressed until its
own neutral threshold. Once the pipe is eligible and its barriers are
clear, accept the first fresh press of a neutral binding, even after long
idle. Never replay pre-assignment or suppressed input.

**Accepted limitation.** The delayed held-A case above can produce a
false press. The same ambiguity can apply to a stick or trigger on a
newly opened device, including a reconnect. This preference does not
authorise treating missing values as neutral, bypassing focus or history
recovery, or changing Windows GameInput freshness handling.

Test both indistinguishable histories with the same expected first edge.
Contrast with A already down in the baseline, input queued before assignment,
another control still held, long idle and an old path reused for a new pad.
On each real pad record the first deliberate press and held startup separately.
Record any false activation explicitly so the frequency and impact can be
reviewed without weakening unrelated recovery checks.

## Host and shutdown

**Decision E.** Use [normal Host service opportunities](host_timed_wait.md)
including the anchored 120 Hz cadence. An idle controller may wait until
the next opportunity. There is no 8.33 ms latency guarantee. Platform's
[one borrowed source](../../platform/runtime/platform_runtime.cpp) belongs
to the window and its failure is routed to window handling. Keep controllers
out of that loan. Window replacement retains the existing rule requiring
a fresh wait generation even if the descriptor number is reused.
Only reconsider multiplexing readiness if measured loss, latency or cost
justifies the additional ownership and fault routing.

- Keep startup lazy and light. No new thread. Check live handles and
  progress discovery in dispatch even without a focused window or an
  assigned pipe. Bound raw events, lookup work and retries as well as
  complete readings. Treat `EAGAIN` as drained and retry interruptions
  within the remaining allowance. Retain cursors
  between turns. A nonblocking descriptor cannot bound time inside every
  system or library call. Measure overruns under churn.
- Preserve Platform's 2 ms ceiling and alternation with window dispatch.
  Controllers receive up to 500 µs, with half the granted slice offered
  to adapter dispatch and up to 64 shared read attempts. Mapping has its
  own shared ceiling of 500 µs, 2,048 credits and 64 output attempts.
  Rotate among devices. Advertise immediately serviceable work through
  `work_pending`. Clear it on drain. Never spin for a future report,
  permission retry, incomplete packet, suppressed queue or blocked reader.
- Keep the existing aggregate [eligibility path](../../platform/runtime/platform_input.cpp).
  A windowless start is initially eligible. The [X11 window](../../platform/native/x11/window_x11.cpp)
  can subsequently signal loss and return. A desktop borrow, capture or
  text session does not own the controller. Exercise window retirement and
  replacement with a surviving pipe. Do not assume closing a window grants focus.
- Stop admission and publication on shutdown. Platform calls controller
  progress even with zero budget during stop. Retire discovery, handles
  and pending buffers without waiting for another report or neutral.
  Roll back partial startup and release native ownership exactly once.
  Retain borrowed endpoints and catalogue state until [quiescence](input_connections.md#wakes-and-retirement).
  Verify actual module unload separately from a successful close.

## Review and validation

**Decision F.** Review four sections before witnessed qualification.
Reuse the [portable tests](../../tests/test_suites/PlatformInput_test_cases.cpp)
for claims, stale tokens, capacity, recovery and retirement. The
[Host matrix](../../tests/input_host/README.md) already exercises synthetic
pressure, expiry, fairness and cleanup with one and two requested workers.
Follow the [runtime audit](../project/runtime_test_instrumentation_audit.md#reading-the-remaining-work)
by comparing the exact trigger, retained state and observable outcome.
These tests do not establish Linux native delivery.

| Section | Focused automated evidence |
|---|---|
| 1. Native boundary and discovery | Guarded sources and projects. Control discovery and open results below the adapter. Check startup rollback, absent directory, empty and denied scans, mixed access, retries, repeated scans, identical models, capacity and interrupted scans. Replace a device at the same path and descriptor number. Verify stale tokens and explicit reassignment. |
| 2. Reports and mapping | Feed raw records and state queries through the production decoder. Check both face layouts, unsupported and composite interfaces, each D-pad form, diagonals, simultaneous triggers, axis endpoints, centre, partial and multiple packets, equal times, overflow and epoch reset. Assert complete mapped actions through the reader. |
| 3. Recovery and scheduling | Race queries with reports, including held startup, focus return between pumps, delayed discovery and repeated drops. Test exactly 100 ms and just over, idle state, no release pulses and independent rearming. Verify no idle spin, quiet-pipe and desktop progress beside noise, and stop during recovery, blocked delivery and hotplug. |
| 4. Host integration and regression | Exercise windowless catalogue and four-pipe startup and teardown. Separate a real native smoke from deterministic empty and denied fixtures. Check loaded-module delivery with concurrent desktop input, window replacement, stale requests, quiescence and unload. Record effective workers. Keep synthetic and X11-only runs independent of local devices. |

Use controlled native calls in test builds only. Avoid privileged injection
or a physical-device requirement in CI. Run focused checks as sections
change, then cover the final Linux GCC/Clang Debug and Release builds,
headless and isolated X11 paths, and Windows x64/Win32 regressions once.
Reuse passing results for unchanged work. Capture environment, backend
status, evidence and limits separately.

### Section 1 · Native boundary and discovery

GCC Debug built all three consumers. The source check compares their
native items and filters. All 11 CMake source extraction tests passed.
The [controlled calls](../../tests/support/evdev.hpp) exercise production
discovery through [PlatformInput](../../tests/test_suites/PlatformInput_test_cases.cpp).
The focused suite passed 47,476 checks after review.

- Allocation failure, an absent directory, an empty directory, access
  failures, interrupted scans, capacity return and shutdown during a probe
  exercise the different ownership paths.
- A keyboard replaced a candidate between classification and open in a
  controlled scan. The changed inode prevented the open. Another case
  reused event number, descriptor zero and model after hangup. The old
  token became stale, a late departure left the replacement intact and
  the other claim survived.
- Review found that a denied query after a successful open could report
  an open denial. The correction maps that case to `ENODATA`. Tests change
  the same candidate from a denied open to denied range and clock queries,
  then a native error and a successful retry. Each failed probe closes
  its file once. The peer retains its token.

At this checkpoint production discovery lists devices as ineligible.
The replacement test enables claims in the fixture for the assignment
checks. Actual mapping and report delivery follow in the next section.

### Section 2 · Reports and mapping

The Linux adapter now offers eligible layouts for assignment. The
temporary test override from section 1 is gone. GCC Debug rebuilt
MorphicPlatform, MorphicInputPlatform and MorphicTests. PlatformInput
passed 60,705 checks.

- Controlled Xbox and DualSense inputs passed through the ordinary mapper
  and public reader. The checks inspect action IDs, values, source times,
  tokens, generations, domains and epochs. They cover the face-button
  aliases, D-pad keys and hats, diagonals, stick centres and endpoints,
  one radial dead zone and independent trigger returns from full travel.
- A press and release in one read with equal timestamps produced two
  ordered records. A split report produced none before its terminator.
  Hangup with a readable tail discarded the old packet. Only an explicit
  assignment let the replacement publish.
- Invalid timestamps and queue overrun caused history loss. A backwards
  report or source clock crossed an epoch boundary on the same token.
  Tests include the last representable whole microsecond, conversion
  overflow and a direct decoder test at ordinal exhaustion.

### Section 3 · Recovery and scheduling

The [shared reader loop](../../platform/runtime/controller_input.cpp)
passes the connection token, action generation, ingress loss count, barrier
state and remaining service constraints through the [private adapter](../../platform/native/controllers.hpp).
An assignment, context change or recovery can supersede an unfinished
baseline while the request bit stays set. Linux discards the previous
candidate when the identity changes. The eligibility hook also invalidates
it on focus and modal changes between pumps. Only packet framing survives
invalidation so the decoder can discard an incomplete tail.

The decoder drains old input, samples the required controls twice, folds
one batch of concurrent reports into both copies and checks for an empty
queue at a packet boundary. The copies must agree and values must be
in range. A key flush that leaves disagreeing samples forces another
attempt. The baseline publishes no actions. A subsequent eligible press
can publish immediately. A budget stop can suspend the query sequence,
including the final drain check. Ordinary reads preserve unfinished
packets without asking for more work once the file would block.

Review corrected two cases. Prolonged sampling difficulty on a verified
file now preserves its claim. A repeated drop or failure to converge for
more than 100 ms during recovery increments ingress loss once behind the
barrier. The adapter retries on Host opportunities, limiting immediate
continuation for an inexhaustible queue. Actual removal or loss of access
retires the device. The read path also checks elapsed time before starting
each additional read or query in the same controller slice.

GCC Debug passed 100,754 focused PlatformInput checks after review.

- Tests suspended a sample and changed context, assignment, pipe owner,
  eligibility, clock epoch or loss state. A second pipe with the same
  action generation could not reuse its predecessor's work. Renewed loss
  invalidated the candidate without generating a release pulse.
- Controlled reports covered known holds and independent rearming,
  both indistinguishable first-press histories, long idle, concurrent key
  flushing and stick motion. Unread history at 100 ms was delivered.
  At 100 ms plus one nanosecond the next report caused loss. A source
  that never drained reported its stall and later recovered on the same
  token without replay.
- Charging a full grant per call split two samples across 18 queries,
  with separate reads for the drain, concurrent packet and verification.
  Rotation also gave each of four ready files a turn. Three continuous
  controllers, a quieter fourth and desktop input progressed over 272
  turns while the first reader stopped draining.
- During completed hotplug the survivor held two buttons and a trigger
  while its stick moved. Its generation and claim survived the other
  pad's cancellation and explicit replacement. Separate zero-budget
  stops closed files during discovery, unfinished recovery and a full
  pipe with another candidate open.

### Section 4 · Host integration

The [Host fixture](../../tests/input_host/execution_evdev.cpp) acquires
the catalogue and four distinct controller connections before creating
a window. It checks backend status independently of acquiring the service.
The [runner](../../tests/input_host/run_tests.py) records requested and
effective workers and verifies borrow quiescence, endpoint retirement
and actual module unload in order. Existing synthetic, X11 desktop and
Windows observation cases retain their separate source selections.

GCC Debug passed six controlled cases with one and two effective workers.
These load a test Platform with controlled calls beneath the evdev adapter.

- Empty and denied discovery both left a usable catalogue. The denied
  case reported `EACCES`. Both closed four unassigned pipes without a
  window.
- Delivery progressed through 64 desktop actions and 128 actions on
  each controller. The test replaced the window and one controller,
  rejected stale requests and explicitly assigned the replacement.
  The other controllers kept their connections and device tokens.
- Public readers exercised all 14 buttons, opposite diagonals, both
  sticks and simultaneous triggers. The test selected pipe two, switched
  context, unassigned and reassigned it, then used Escape while the
  first pipe was recovering from history loss. Each run retained 284
  button edges and 272 axis transitions.

A separate two-worker `evdev-smoke` run loaded ordinary Platform on
the workstation with no display. The ready catalogue reported two
devices, zero error and zero overflow. All four pipes stayed unassigned.
This establishes discovery and shutdown only.

Review tightened the exit check to require the Escape action during
pending recovery. A timeout fails controlled delivery. If drawing the
observer panel fails, the runner waits for the Host within the original
watchdog and reports the panel failure separately. Simulations covered
panel creation, drawing and watchdog failures.

### Physical qualification

The procedure below describes the intended coverage. The
[observations](#witnessed-usb-observations) record which checks ran.

Use [`evdev-observe`](../../tests/input_host/README.md#linux-usb-controllers)
with the operator's agreement. It loads ordinary Platform and uses the
[all-control schema](../../tests/support/input_schema.hpp), desktop
commands and public readers. Each pipe can show a pending baseline
independently while others remain usable. Compare the panel with
ordered button edges, axis transitions and per-assignment summaries.
The overlap check requires drained readers and repeated observations
at least 10 ms apart. It measures overlapping visible state, without
establishing simultaneous hardware report times.

1. Start with the attached Xbox pad. Record kernel, driver, USB IDs,
   permissions and actual observations. Check held startup separately
   on each pad. Try late attachment from empty, then explicitly assign.
2. On each pad check all 14 buttons by physical position, D-pad diagonals,
   both stick directions and centres, and full independent and simultaneous
   trigger travel and return. Check fresh input after idle.
3. Change context and unassign/reassign while held. Repeat first and later
   Alt+Tab cycles with a button and stick held. Move the stick after return.
   Release and rearm one control while another stays held. Check desktop
   input during controller activity.
4. Connect all three. Check each in turn with two idle, distinct tokens
   and a fourth unassigned pipe. For overlap, rest two pads on a surface,
   hold one face button and tap another pad's button. Use separate passes
   for disconnect and context isolation. Keep a button down on one pad
   while unplugging another. Check unplug during active input separately.
   Require a fresh token and explicit reassignment after reconnect. Close
   with input outstanding. Leave sustained simultaneous movement and
   multiple held controls during hotplug to the automated cases.

Record witnessed results per model and transport. Leave missing hardware
and unobserved cases open. A clean exit or Windows evidence alone cannot
qualify Linux controls, wireless operation, SteamOS or physical latency.

### Witnessed USB observations

Ritchie operated the pads on 19 December 2026. The initial runs used
`69dfb47`, Linux x86-64 `6.8.0-155-generic`, GCC Debug, ordinary Platform
and an X11 Host window. The runner requested two Host workers and
confirmed two effective workers. Run names below identify directories
under `input-host` in the external build. Each contains `console.log`,
`report.json` and Host logs. Tokens identify connections within one run.

- **Xbox Series S|X, USB `045e:0b12`, xpad** (`lifecycle-2-xdk0gv6l`).
  The first action after about 4.6 seconds of idle was A on pipe 2.
  Ritchie confirmed the first press, directions and displayed positions,
  including A, A, X, Y, Y, B in order. All 14 buttons went down and up,
  all four D-pad diagonals registered, and both sticks reached ±1 on
  each axis. Each trigger reached 1 alone and both reached 1 together.
  All axes returned to neutral. The DualSense stayed idle on pipe 1.
  The run retained 64 button edges and 84 axis transitions, with zero
  losses or omissions. Escape closed the session.
- **DualSense, USB `054c:0ce6`, playstation** (`lifecycle-2-gox8xqor`).
  The first Cross press arrived about 1.77 seconds after focus.
  Cross, Circle, Square and Triangle went down and up in that order on
  pipe 1. Ritchie confirmed the display used directional names for
  these buttons. South, east, west and north are the positions shared
  with the Xbox layouts. The Series stayed idle and Escape closed the
  session cleanly after the eight edges.

#### DualSense interruption

In the first full DualSense run (`lifecycle-2-rjy79t6r`), Ritchie
reported that stick and trigger movement stopped and started. Both
individual triggers reached full travel early in the trace. All 14
buttons registered, but the reader did not establish all directions,
diagonals or simultaneous full triggers. Pipe 1 recorded 89 ingress
losses and no action losses between 52.21 and 82.28 seconds. A retained
stick transition reached the reader about 99 ms after its source time.
The idle Series had no losses.

The window remained focused through the losses. The X11 focus
observation changed to unfocused at 92.30 seconds and stayed there.
Ritchie reported no intentional focus change and did press Escape.
No desktop action reached the reader. Escape uses the focused desktop
pipe, and the trace cannot establish when he pressed it or why focus
changed. The session closed at the 120-second deadline. This run did
not qualify analogue delivery.

#### Continuation after time-sliced mapping

One Platform service call can submit a report and leave its mapper
unfinished. On the next call, discovery refreshes its own work flag.
The controller loop skips a busy mapper. If mapping then finishes in
that call, the Host could park with more reports queued. One report
per 120 Hz opportunity cannot keep up with sustained 250 Hz input.

The [controlled regression](../../tests/test_suites/PlatformInput_test_cases.cpp)
offers one DualSense stick update every 4 ms. It services immediate
requests between 120 Hz ticks. Before correction a forced split delivered
23 of 250 actions, with five history losses at 200 ms intervals. The
same stream without a split delivered all 250. The common interval in
the physical run was about 208 ms.

The [evdev adapter](../../platform/native/evdev/controllers_evdev.cpp)
opts into one more read opportunity after an accepted report. The
[connection](../../platform/runtime/controller_input.cpp) keeps that
request across mapping turns, clears it on the next read attempt and
cancels it on an action boundary. An empty read lets the Host park.
Windows, the controller and mapping budgets, the Host cadence and the
100 ms history limit are unchanged.

GCC Debug passed 112,113 PlatformInput checks. Split and unsplit
mapping delivered all 250 updates with the expected values, order and
source times, draining to idle at each tick. Focus loss and unassignment
cancelled the continuation during suspended mapping.

The loaded Host delivery case now also schedules 250 left-stick changes
on pipe 4 with a DualSense layout and the monotonic clock. This extends
the section 4 result to 522 axis transitions. Each local run received
all 250 changes without loss. Maximum source age at the reader measured
0.891 ms with one effective worker and 0.816 ms with two. The fixture
supplies the reports at read time. These are software measurements.

#### Desktop setup and boundary acknowledgement

The first physical retry (`lifecycle-2-axwosc4q`) found both controllers,
established the X11 window and settled four controller focus boundaries.
It failed during desktop acquisition before the panel appeared. The
fixture released the borrows and the process exited with failure. The
existing log did not retain the acquisition reply. The cause is unknown.

Review found a separate reproducible problem. If a boundary submission
was refused as busy, a second boundary could supersede it before the
fixture retried. The [consumer](../../tests/input_host/execution.cpp)
now drops an obsolete request only while it is still local. Accepted
requests retain their reply obligations. A [controlled overlap](../../tests/test_suites/InputExecution_test_cases.cpp)
checks the newer generation and confirms that an actual desktop
acquisition error still fails. Diagnostics identify the borrow, pending
acknowledgements and any X11 attachment failure step.

In the second retry (`lifecycle-2-cm8i7vm7`) the new diagnostics
identified X11 desktop attachment step 6, native failure without a
protocol error. The Host failed before observation and again quiesced
its borrows. A single authorised check of the master pointer class
headers found two words after the declared classes, which the parser
rejected. The [LP06 record](linux_x11_desktop_input.md#xorg-pointer-query-padding)
distinguishes that length observation from Xorg's zero-padding behaviour.
Neither failed startup supplies physical evidence.

#### DualSense retest

The corrected build at `90be974` started successfully on the same X11
desktop (`lifecycle-2-dlxcprxu`). The remaining runs used this build.
Ritchie confirmed all six steps and reported smooth stick and trigger
response. Pipe 1 delivered 5,242 DualSense actions, with 34 button
edges and 132 logged axis transitions.
Both sticks reached ±1 on both axes. Each trigger reached full travel
alone and the panel showed 1.00 on both together. All six axes returned
to neutral and all four D-pad diagonals registered. The Series stayed
idle. No ingress loss, action loss or evidence omission occurred.

Ritchie used keyboard A during stick movement. The desktop count
advanced to one and then two around controller records 4,077 to 5,242.
The window remained focused and Escape ended observation as the third
desktop action. The runner verified quiescence and both module unloads.

#### Late attachment

In `lifecycle-2-jy3lgnr4` the focused window started with a ready
catalogue, no devices, zero error and four unassigned pipes. Connecting
the Xbox Series raised the count to one while the pipes stayed empty.
Ritchie selected pipe 1 and pressed R. The assignment succeeded with
USB ID `045e:0b12`. This was the Series again. Its 889 action records
covered all 14 buttons, three diagonals, both sticks and both triggers.
The other three pipes stayed empty. No loss occurred and Escape
closed the session.

#### Deferred hardware

Ritchie deferred physical Xbox One `045e:02ea` qualification and
the three-pad sessions. The Xbox One did not appear in the Linux
workstation's USB or input metadata. After trying his main workstation
he suspected the micro-USB cable and had no suitable replacement
available for the Linux box. This provides no result for the Linux
backend on that model. Its controlled layout coverage remains in the
suite. The remaining physical cases use the Series and DualSense.

#### Held controls and focus

With the Series on pipe 1 and DualSense idle on pipe 2,
`lifecycle-2-wa0sjqm8` recorded four focus loss and return cycles.
Ritchie confirmed that stick movement stayed suppressed until he
fully released the stick. The run closed at its time limit without
loss. The combined keyboard and controller sequence was difficult
to perform, so the remaining checks used short separate runs.

In `lifecycle-2-5z7qftva` Ritchie held Series A through startup and
confirmed that it stayed suppressed. Releasing it and pressing again
produced exactly one new south press and release. Escape closed the
session. The controlled `evdev_known_holds` test separately verified
that A could rearm while the stick and trigger remained deflected.
That precise combination was not established physically.

In `lifecycle-2-04g4squ7` Ritchie started with DualSense Cross held.
Pipe 1 delivered one south press and release about 3.30 and 3.37
seconds after focus. No earlier edge appeared. The Series stayed idle
on pipe 2. Escape closed the focused window with no losses or omitted
evidence. The Host log verified quiescence and both module unloads.

In `lifecycle-2-zfsqslms` the first south press preceded Alt+Tab.
Focus loss cancelled it at 4.57 seconds. Focus returned at 9.23 seconds.
Ritchie confirmed suppression until release and a working fresh press.
The next events were the fresh press and release at 12.39 and
13.66 seconds. There was no release pulse or loss. Escape closed
the session.

#### Context and assignment

In `lifecycle-2-iiprfm8v` Ritchie held Series A while changing pipe 1
from context 4 to 5. He confirmed suppression through the change and
the next fresh press. A new press and release were the only actions
after cancellation. The idle DualSense retained token 2, context 4
and generation 3 without another cancellation. Neither pipe lost input.

In `lifecycle-2-w0mq3vyl` Ritchie held DualSense Cross while
unassigning and reassigning the Series. The Series went from token 1
to unassigned at 4.58 seconds and back to token 1 at 8.88 seconds.
The Cross press at 2.34 seconds stayed active on pipe 2 until its
release at 14.67 seconds. The next press and release also stayed on
pipe 2, with the same generation and no loss.

Ritchie then held Series A across U and R in `lifecycle-2-m2wilv8q`.
The Series press in generation 3 was cancelled. Unassignment advanced
the generation to 4. Reassignment restored the still-connected token 1
in generation 5. Ritchie confirmed the held input stayed suppressed
and the fresh tap worked. Only its press and release followed. The
DualSense stayed idle on the same token and generation. Losses were zero.

#### Two-pad overlap and hotplug

In `lifecycle-2-vf0mfudc` the Host observed Series A and DualSense
Cross active together on pipes 1 and 2. There were 234 overlap samples,
one press and one release on each token and no loss. Pipes 3 and 4
stayed unassigned.

In `lifecycle-2-j22bj75m` Series A went down at 2.40 seconds.
The reader saw the DualSense disconnect at 4.59 seconds.
Only pipe 2 was cancelled.
Ritchie confirmed that Series A stayed held. The same token and
generation delivered its release at 9.55 seconds and a fresh tap.
The run ended on Escape with no loss.

#### Held unplug and reconnection

In `lifecycle-2-rqsfh9sh` Ritchie kept Series A held until the USB
cable was completely disconnected. The reader saw a south press
and **a south release** on token 1, generation 3. The release had
source time and sequence 4. About 17 ms later on the reader's awake
clock, pipe 1 reported disconnection, a cancellation and generation 4.
This run does not demonstrate pulse-free physical unplug. The observer
records public actions and state. It cannot identify the native cause
of the release or measure the interval from physical removal.

The catalogue went from one device to zero and back to one. Pipe 1
stayed unassigned until Ritchie pressed R. The new Series connection
received token 2 in generation 5 and a new clock domain. Ritchie
confirmed the unassigned state and the successful fresh A tap.
The trace shows just one press and release on token 2, no losses
on either connection and a focused Escape exit.

#### Release before detected removal

**Accepted limitation.** Ritchie agreed to keep ordered reports until
disconnection becomes observable. A complete earlier release can fire
a release binding, even during a physical unplug. At detection, discard
retained input and cancel without generating an additional release.
Delaying every release would add latency without reliably distinguishing
a physical release from one sent during teardown.

Upstream Linux 6.8 provides a possible explanation. The
[xpad disconnect path](https://github.com/torvalds/linux/blob/v6.8/drivers/input/joystick/xpad.c#L2173-L2182)
[unregisters the input device](https://github.com/torvalds/linux/blob/v6.8/drivers/input/joystick/xpad.c#L1877-L1884).
The [input core](https://github.com/torvalds/linux/blob/v6.8/drivers/input/input.c#L732-L779)
can send key-up events for held buttons and a complete report
[before disconnecting the handlers](https://github.com/torvalds/linux/blob/v6.8/drivers/input/input.c#L2213-L2223).
The [evdev handler](https://github.com/torvalds/linux/blob/v6.8/drivers/input/evdev.c#L1402-L1410)
then [marks the file dead](https://github.com/torvalds/linux/blob/v6.8/drivers/input/evdev.c#L1312-L1325).
A reader can therefore receive a release before
[poll reports a hangup](https://github.com/torvalds/linux/blob/v6.8/drivers/input/evdev.c#L610-L626).
The [event protocol](https://github.com/torvalds/linux/blob/v6.8/Documentation/input/event-codes.rst#L91-L102)
leaves `EV_SYN` values undefined. A `SYN_REPORT` value of 1 cannot
reliably identify removal.

The [controlled removal tests](../../tests/test_suites/PlatformInput_test_cases.cpp)
exercise these distinctions. GCC Debug passed 120,702 PlatformInput
checks. A separate binding fired a pulse on a normal release and
none when hangup cancelled a held button.

| State when removal becomes visible | Observed result |
|---|---|
| Held button, readable file with hangup and queued key-up, or `ENODEV` on read | Cancellation and one boundary. No release action. |
| Release buffered by the adapter or suspended during mapping | The unfinished release was discarded. |
| Release committed but unread | The reader skipped the stale action. |
| Key-up delivered 17 ms before hangup in the controlled clock | The reader saw an ordinary release in the old generation, then cancellation in the next. Both `SYN_REPORT` values 0 and 1 produced this order. |

Each disconnect committed only its boundary, closed the file once
and left the pipe unassigned. A consumer may already have acted on
an earlier release by the time it receives the cancellation.

#### Closing with input active

In `lifecycle-2-8hha4d62` Ritchie held Series A, pressed Escape while
focused and kept A down until the window disappeared. Pipe 1 recorded
one south press, no release and an active mask of `0001` at close.
There was no input loss or evidence omission. The Host log confirmed
borrow quiescence, then retirement and unload of Platform, followed
by retirement and unload of Executive.
