# Linux X11 display reporting and Vulkan device correlation

**LP05 · Design agreed 17 December 2026 · Implementation authorised 18 December 2026**

[LP05](../backlog/linux_parity.md#lp05) covers the desktop session, the hardware
we can reliably associate with it and the corresponding Vulkan Core audit.
The baseline is `03cbbbe`. Ritchie accepted decisions A–J, the portable
contract, all six [recommendations](#recommendations-after-review) and
the [seven review sections](#review-and-validation-sections). Each section
has independent coordinator review, documentation, delivery to main and
Linux and Windows CI verification. See the
[integrated qualification](platform_report_validation.md#lp05-integrated-qualification--18-december-2026)
and [Vulkan evidence](rendering_vulkan.md#lp05-core-audit--18-december-2026).

## Decision register

| Decision | Agreed behaviour |
|---|---|
| A. Discovery | Use XCB and RandR 1.3 or later on the X screen selected by `DISPLAY`. Include all its outputs in discovery. |
| B. Hardware | Use optional DRI3 provider evidence and Linux sysfs to identify associated devices. Leave unrelated hardware outside the Platform inventory. |
| C. Monitors | Keep logical monitor groups and their membership separate from outputs and active paths. |
| D. Scaling | Report dimensions, estimated density and transformations. Preserve Linux window placement, 96 DPI with `default_scale` and 1:1 input coordinates. |
| E. Recapture | Capture on activation and explicit refresh. Use a private reporting connection per attempt, at most three attempts and no idle monitoring. |
| F. Vulkan | Include capability-driven audit queries, association, independent validation, persisted comparison and replay. |
| G. Failure | Publish coherent limited results with precise coverage. Failed captures preserve the current publication and update provider status. |
| H. Mode evidence | Prefer 52-byte modes. Allow a modest increase for clarity. Preserve absent versus unusable supplied timings independently of known bits through sorting, deduplication and sharing. Remap preferred and active references and test mixed catalogues. |
| I. Baseline policy | Preserve Windows adoption outcomes, including limitations and replay. Separate Framework validity, Platform applicability, expectation and knowledge, comparison of individual facts and Rendering adoption. Rendering must neither infer discovery rules from the OS nor rely solely on global completeness. |
| J. Pending replies | Keep an absolute private deadline across serviced worker callbacks. Expose the remaining delay in `next_wake_ns`, clear `work_pending` while waiting solely for replies and check buffered work before parking. Verify prompt cancellation and shutdown and progress under unrelated traffic. Reuse the worker without a new Host source or thread. |

[LP03 waiting and LP04 window lifetime](linux_host_wait_and_x11_window.md#x11-connection-ownership)
and [LP06 ordered input](linux_x11_desktop_input.md#ownership-and-readiness)
remain unchanged. Leave automatic hotplug monitoring, monitor placement, window
scale policy, Wayland and SteamOS for separate decisions. LP08–09 retain surface
creation, presentation support, device selection and visible rendering.

## Responsibilities and existing code

- **Platform** owns native calls, interpretation of native results and the
  capture workflow. The [Linux](../../platform/native/x11/report_randr.cpp)
  and [Windows](../../platform/native/windows/report_windows.cpp) adapters
  and injected fixtures select their own profiles. Other builds retain the
  [unsupported adapter](../../platform/native/unsupported/report_unsupported.cpp).
- **Framework** owns the [portable declarations](../../framework/platform/report_types.inl),
  typed access and [independent validation](../../framework/platform/report_validation.cpp).
  Validate the recorded profile, relationships, coverage, provenance and
  identity permissions from the acquired bytes on any supported reader.
- **Rendering** prefers shared representations. It can understand a specialised
  datum where explicit report evidence or Vulkan capabilities establish its
  applicability. The reader's operating system cannot establish this, including
  during replay. [Coverage](../../rendering/runtime/vulkan/baseline/vulkan_baseline_report.cpp)
  and [historical identity](../../rendering/runtime/vulkan/baseline/vulkan_baseline_compare.cpp)
  use the portable contract. Rendering retains Vulkan queries, comparison,
  baseline adoption and decisions about the impact of a difference.
- **Host** retains generic routing, schema processing and [immutable publication](../../host/runtime/services/service_facilities.cpp#L192).
  Reuse the [report facility](platform_report.md#reading-the-registered-report-facility),
  exact refresh grant and independent readers across replacement and unload.

## Portable contract

### Coverage and provenance

Keep whole-report discovery (`captured`, `unsupported`, `unavailable`) and
coverage (`complete`, `limited`). Distinguish collection coverage for adapters,
topology, logical monitors and individual mode catalogues. A collection can be
complete, partial, unsupported, unavailable, failed or inapplicable. A successful
empty enumeration is evidence of absence. A failed enumeration leaves absence
unproved. Losing one output's mode list cannot prove those modes were removed.

| Mask | Meaning |
|---|---|
| `applicable_fields` | Fields meaningful for this observation |
| `expected_fields` | Applicable fields required for completeness under the declared discovery profile |
| `known_fields` | Applicable fields established by the supporting evidence |

Both expected and known must be subsets of applicable. Missing required fields
are `expected_fields & ~known_fields`. Unknown optional fields do not by
themselves imply incomplete discovery. Validate expectations independently
of success. A producer cannot hide a failed observation by dropping its
expected bit. Preserve known false, valid zero and explicitly unspecified
values separately from unknowns.

For example, Platform determines when a Windows path requires virtual refresh.
Rendering sees the expected bit and whether it is known. On a RandR path
without that concept, the applicable bit is clear. The same comparison works
on either reader without decoding a CCD flag.

Rename `gdi_current` to `current_settings`. Preserve Windows' distinct desktop
and current settings observations. Mark an independent observation inapplicable
where the profile has none. Keep query kind, API, subject, result, dependencies,
native error, counts and timing. Distinguish reported, derived, estimated and
defaulted values where the distinction affects interpretation. Retain the
[20-byte status](../../framework/platform/report_messages.hpp) and support
the relevant XCB, X11 and Linux errors in live and historical readers.

### Identity and audit

Keep capture-local IDs for links within a report. Extend native evidence with
a typed payload, supporting query, scope and permitted uses. Scope is capture,
session, system or persistent. Inspection, correlation and historical comparison
are independent uses. Require compatible contexts and the same identity kind.
An adapter-relative connector ID also requires the owning device.

| Evidence | Use and limits |
|---|---|
| Provider, CRTC or output XID | Current X server context. A later server can reuse the number. |
| Output or GPU label | Inspection. Equal names cannot establish correspondence. |
| Windows LUID, DRM primary or render node, full PCI address | Correlation within the relevant system configuration. None alone establishes hardware continuity across stored baselines. |
| Qualified Windows device paths or a uniquely associated Vulkan device UUID | Historical comparison when permitted, unique and consistent. Unidentified displays remain unresolved. |

Use the [Vulkan properties query](../../rendering/runtime/vulkan/audit/vulkan_audit_query.cpp#L512)
to collect the available evidence. Respect [LUID validity](https://docs.vulkan.org/refpages/latest/refpages/source/VkPhysicalDeviceIDProperties.html),
the separate [DRM node presence flags and major/minor pairs](https://docs.vulkan.org/refpages/latest/refpages/source/VkPhysicalDeviceDrmPropertiesEXT.html)
and [PCI domain, bus, device and function](https://docs.vulkan.org/refpages/latest/refpages/source/VkPhysicalDevicePCIBusInfoPropertiesEXT.html).
Query optional structures only when supported. Record applicability and values
in the audit so [admission](../../rendering/runtime/vulkan/audit/vulkan_audit_report.cpp)
can recompute the association from both sections without native access.

- `matched` requires a unique, consistent correspondence.
- `ambiguous` covers conflicting evidence or multiple plausible candidates.
- `absent` requires sufficient comparable inventory to establish no match.
- `unavailable` covers missing comparable evidence or inadequate coverage.

A software or offload device can be usable without a display association.
An association alone cannot establish surface presentation support. Preserve
known differences alongside uncertainty. Rendering decides whether observations
are sufficient to adopt a baseline separately from accepting a valid report.
The [implemented correlation rules](rendering_vulkan.md#device-correlation)
also apply to off-line admission of a combined audit.

## Native capture

### Session and topology

The [report worker](platform_report.md#agreed-request-routing-and-ownership)
owns its XCB connection, replies and temporary descriptors. Retain the display name for the
capture, including retries. Leave the window connection, event queue and
Host wait descriptor exclusively with the window adapter. Use the worker's
[serviced wait](../../host/runtime/execution/module_preamble.cpp#L127)
while waiting for replies. Yield between native operations or bounded batches.
Check cancellation on return. [XCB setup and flush](linux_host_wait_and_x11_window.md#unresponsive-x-server)
can still delay worker retirement. Preserve actual quiescence and the existing
optional deadline policy.

The [private adapter](../../platform/native/x11/report_x11.cpp) copies
`DISPLAY` once across attempts. A core reply after both extension lookups
allows XCB to resolve the prefetched entries before the first version
query. The worker checks a pending reply twice before parking. If neither
poll completes, the next check is due one millisecond later on the awake
clock. Each callback recomputes the remaining wait from the same absolute
deadline. A due poll precedes queued overlap completions. Shutdown releases
the attempt on the worker without waiting for the next poll.

Use [RandR](https://raw.githubusercontent.com/NetBSD/xsrc/trunk/external/mit/xorgproto/dist/randrproto.txt)
through [XCB](https://xcb.freedesktop.org/manual/group__XCB__RandR__API.html).
Read `GetScreenResourcesCurrent` without a server grab or forced hardware
reprobe. Use its configuration timestamp on dependent requests.

| Native observation | Portable interpretation |
|---|---|
| RandR 1.4 provider and resource membership | Adapter and supported ownership links. Leave ownership unknown when unproved. |
| Active CRTC | Source with signed desktop rectangle, current rotation, reflection and transform. |
| Connected or active output | Display. Retain connected inactive displays. Distinguish unknown connection, disconnected connector and non-desktop device where observable. |
| Actual CRTC attachment | One path per active output. Clones share a source. Equal rectangles and lists of possible clones cannot establish cloning. |
| Output mode IDs resolved against screen resources | Per-display catalogue and independent active signal extent. Preserve preferred membership through compaction. |
| RandR 1.5 logical monitors | Geometry and output membership, including grouped and split arrangements. Keep primary monitor and primary output observations distinct. |

Record primary output only from the server's selection. Use a recognised
connector property or verified DRM connector for the connection type.
Otherwise retain the output label and leave the type unknown.

Preserve rational refresh using checked arithmetic on the native dot clock
in Hz divided by the product of the horizontal and vertical totals. Double
the numerator for interlaced field rate and the denominator for doublescan,
following [X.Org's convention](https://github.com/NetBSD/xsrc/blob/trunk/external/mit/xrandr/dist/xrandr.c#L526-L548).
Reduce before storing. Missing or unrepresentable timing leaves the rate
unknown with a reason. Keep the desktop rectangle separate from signal pixels.
An absent clock with no sync information and totals that are zero or repeat
the pixel extents denotes absent timing, as observed under Xephyr. Partial
timing information or an unrepresentable result leaves an unmet expectation.
Preserve reported millimetres. Estimate density per physical axis only when
the corresponding pixel extent and dimensions are meaningful.

For eligible providers, [DRI3 Open](https://raw.githubusercontent.com/NetBSD/xsrc/trunk/external/mit/xorgproto/dist/dri3proto.txt#L91-L107)
can supply a device descriptor. Resolve the character device through
[sysfs](https://docs.kernel.org/filesystems/sysfs.html) and its verified
[PCI parent](https://docs.kernel.org/PCI/sysfs-pci.html) where present.
Close received descriptors on every exit. Match a reported connector ID
within that device only. Keep unproved associations unknown on remote,
nested and multi-provider servers.

The [XCB adapter](../../platform/native/x11/report_x11.cpp) requests a
descriptor only on a local Unix socket with an explicit RandR provider.
The [device lookup](../../platform/native/x11/report_drm.cpp) closes every
received descriptor after inspection. It follows the returned device number
to the DRM subsystem, checks sibling node numbers and directory identities,
and verifies PCI bus membership separately. A connector match requires a
unique ID under that primary node and consistent reported types. Ambiguous
provider ownership suppresses the link. The [hardware evidence](platform_report_validation.md#lp05-hardware-identity--18-december-2026)
records the independent checks and limits.

The read-only workstation observations on 17 December illustrate two pitfalls.
RandR named the primary output `HDMI-A-0` and sysfs named the connector
`card1-HDMI-A-1`. Both reported ID 106. For 3840 × 2160 the output reported
1600 × 900 mm (about 61 pixels per inch), while the X screen reported
1016 × 571 mm and 96 DPI. These are useful cases for independent inspection.
They provide no engine capture or Vulkan match qualification.

### Consistency and outcomes

Compare the initial and final resource timestamps and the relevant resolved
relationships independently of enumeration order. A stale configuration,
disappearing core resource or changed topology discards the attempt.
Keep the original observation interval and cumulative [native limits](../../framework/platform/report.hpp)
across retries. The result describes a checked interval.

| Condition | Outcome |
|---|---|
| Missing or invalid `DISPLAY`, refused or lost reporting connection | Fail this capture. Platform stays available for headless work and a later refresh. |
| No RandR or version below 1.3 on a reachable server | Publish limited, unsupported discovery with absent topology and the reason. |
| Stable desktop with no active outputs | Publish the observed inventory with present-empty active topology. |
| Missing ancillary capability, denied device access or failed optional query | Retain coherent facts and explain the affected coverage. |
| Incoherent core data, exhausted retries, allocation, schema or validation failure | Fail the capture. Preserve old bytes and revision. Without a publication a current read returns `not_ready`. |

Keep one admitted refresh. Decline overlap. Cancellation before admission
can prevent work. Afterwards requester departure or cancellation abandons
delivery while the master capture continues. Provider stop cancels further
work and settles outstanding operations before retirement.

## Recommendations after review

The checks for excessive defensiveness and complexity identified the following
changes to the implementation approach. They preserve decisions A–G.

1. **Keep one source of coverage evidence.** Derive collection coverage from
   the existing scoped query results and spans where sufficient. Store extra
   information only where partial enumeration would otherwise be ambiguous.
   A single output reply can support several facts and counts as one native
   call. Avoid a second status tree and per-scalar provenance records.
2. **Keep compact modes.** Share applicable and expected masks at catalogue
   level where uniform. Under decision H the [implemented layout](platform_report.md#implemented-compaction-and-deferred-optimisations)
   retains the per-mode known bits and adds a four-byte qualifier to the
   original 52 bytes. It distinguishes a mode supplied without timings
   from a failed calculation.
   Never infer expectations from the known mask. Resolve active and preferred
   membership through [compaction](../../platform/runtime/report_candidate.cpp#L113).
   Share lists only when their interpretation also agrees.
3. **Limit failure to the affected observation.** Retry the whole attempt for
   a changed core topology. Compare timestamps and resolved links, without
   repeating every label, property and device query. A missing provider link
   leaves a usable source or display with unknown ownership. A failed optional
   lookup leaves its dependent facts unknown. Keep strict rejection of broken
   active links, invalid ranges, unjustified facts and unsupported layouts.
4. **Reuse the existing worker.** The [capture loop](../../platform/runtime/report_capture.cpp#L311)
   already carries attempts and counts. While only a reply is pending, use
   `next_wake_ns` for a delayed reply check and clear `work_pending` while
   waiting. Continue servicing control and completion messages. Avoid a busy
   loop, extra thread, Host wait source, new mandatory
   timeout or parallel cancellation protocol. Disconnect on the worker.
5. **Bound hardware discovery by evidence.** Follow verified provider links.
   Skip speculative name matching, a machine-wide device scan, direct KMS
   enumeration and raw EDID storage. Start with the two private XCB libraries
   and sysfs. Add a device library only for a demonstrated gap. Treat stale
   session or system evidence as unavailable for a new match unless its
   context is established. Replay the original recorded evidence offline.
6. **Use one path from observation to report.** Substitute captured replies at
   the adapter boundary, as in [Windows replay](../../tests/test_suites/PlatformReportWindows_test_cases.cpp).
   Keep replay data in test fixtures. Avoid a second translator, production
   recording service or private Host hooks. Introduce the native reader in
   section 4 so section 7 can concentrate on integration and regressions.

Review the catalogue representation against a mixed-timing fixture and the
coverage rules against Windows' existing [baseline cases](../../tests/vulkan_audit/baseline.cpp).
These are the two places where simplifying storage could silently lose meaning.

## Review and validation sections

Each section should leave a buildable checkout. Present focused evidence,
remaining limits and findings for coordinator review and discussion with
Ritchie before progressing. These are review boundaries within LP05.

1. **Portable report contract.** Update declarations, generated layout, Windows
   authoring, injected profiles, Framework validation and affected consumers.
   Include the Rendering rename and [field classifications](../../rendering/runtime/vulkan/baseline/vulkan_baseline_fields.def)
   needed to keep consumers building.
   Verify both profiles with synthetic reports, invalid masks, evidence,
   layouts, spans and shared mode lists. Preserve [Windows SDK replay](../../tests/test_suites/PlatformReportWindows_test_cases.cpp).
2. **Rendering abstraction.** Remove assumptions about native flags, errors,
   expected fields and persistent identity selection. Verify that a known
   Windows limitation still yields the same adoption decision.
   Exercise Windows baseline regressions, equivalent portable facts, coverage
   loss, reordering, conflicts and historical loading. Review the contract and
   its first consumer together before introducing native Linux facts.
3. **Linux capture infrastructure.** Introduce the private XCB session, capability
   queries, reply handling, diagnostics, cleanup and replay boundary. Check
   headless operation, delayed replies, cancellation, disconnect and resource
   retirement through the adapter. Keep production Linux on its existing
   unsupported path until section 4 can publish a coherent report. Verify
   guarded Visual Studio sources and filters, [CMake](../../CMakeLists.txt#L134),
   fixture manifests, header policy and Linux CI dependencies.
4. **Topology and modes.** Map RandR resources into the portable report and
   implement the final consistency check. Exercise multiple outputs, clones, rotation,
   transforms, logical monitors, fractional and unknown timing, empty and failed
   lists, reordered replies and mid-capture changes. Switch production Linux
   to the adapter and replace the fixture's unconditional unsupported expectation
   with explicit headless and native cases. Independently inspect a published
   report and compare native observations with replay.
5. **Hardware identity.** Add DRI3 and sysfs evidence to the provider inventory
   and qualify node, PCI and connector associations.
   Exercise missing DRI3, inaccessible sysfs, duplicate connector numbers,
   conflicting providers and nested servers. Compare the workstation inventory
   independently with the captured evidence.
6. **Vulkan audit.** Extend query, schema, generation, authoring and admission.
   Verify LUID, DRM-only, PCI-only, corroborated, conflicting, duplicate and
   missing evidence. Extend the [audit runner](../../tests/vulkan_audit/run_tests.py)
   to check the requested Platform coverage on Linux as well as Windows.
   Replay the combined audit across platforms. Exercise
   [RADV Core](rendering_vulkan.md#audit-and-baseline) with and without Platform data.
7. **Integrated qualification.** Exercise cold capture, refresh, failure,
   recovery, held readers, unload and reload through the real Host. Record
   evidence and limitations in the parity log and module validation records.

### Completion evidence

Morphic Linux Administration owns workstation setup. Ubuntu development
packages `libxcb-randr0-dev` and `libxcb-dri3-dev` provide `xcb-randr` and
`xcb-dri3`. Link privately in MorphicPlatform, MorphicInputPlatform and
MorphicTests. Direct linking requires the runtime libraries headlessly.
The X server and its DRI3 support remain optional for engine startup.

Use the [Host consumer](../../tests/host_pump/report_execution.hpp) and
[runner](../../tests/host_pump/run_tests.py) to save acquired cold, refresh,
reload and historical bytes. Verify immutable historical copies. Inspect with
[`MorphicSchemaFixture inspect-platform`](../../tools/schema_reference_fixture.cpp#L250).
Compare exported facts with a separate RandR and device observation on a stable
desktop. Compare exact rates from integer timings, allowing for rounding in
command-line displays. Feed captured replies through production translation
and compare facts after resolving local links, excluding run-specific timings
and capture IDs. JSON export alone cannot establish semantic validity.

Run focused checks first. Use headless Linux, authenticated Xephyr locally and
Xvfb in CI. Include live window and ordered input traffic during refresh and
an isolated reporting failure. Record effective worker counts for one and two
requested workers. Separate real RX 7600 observations and physical multi-monitor
or hotplug checks from simulated changes. Repeat the affected [Windows desktop
and historical reader checks](platform_report_validation.md#scope-b-implementation-evidence-2-december-2026)
with the final contract.
Keep [general runtime audit gaps](../project/runtime_test_instrumentation_audit.md#platform-boundaries-still-open)
separate.

Apply the [pre-release contract rules](../../AGENTS.md#versioning-and-compatibility)
to affected Platform and audit formats. Before completion validation, remove
transitional handling, finalise version 1, rebuild the engine and consumers,
regenerate maintained layouts and data, and reject incompatible historical
layouts even with the same version marker. Qualify GCC and Clang x86-64 and
Windows x64 and Win32 in Debug and Release. Repeat passing configurations only
for a relevant change or unresolved concern.
