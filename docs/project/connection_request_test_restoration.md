Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
License: MIT (see LICENSE file in repository root)

# Connection request identity and negotiation restoration

Implemented 30 Nov 2026 from the accepted
[replacement design](connection_request_test_design.md), following facade commit
`9c21f29`. The [inventory](runtime_test_instrumentation_inventory.md) maps original
families to their replacements; the [current audit](runtime_test_instrumentation_audit.md)
contains remaining work. Historical removal counts and earlier archives are unchanged.

## Fixture and shared-library configuration

[ConnectionRequests_test_cases.cpp](../../tests/test_suites/ConnectionRequests_test_cases.cpp)
adds 15 bounded cases to the existing MorphicTests executable. They use real
pumped preambles, authenticated execution callbacks, actual lifecycle channels
and the public connection coordinator. Three clients are created initially; a
fourth, at the second client's address but with a new identity, is constructed
only for endpoint replacement. The old client record stays alive through every
stale-authority probe, after its runtime has stopped normally.

The existing in-process binding shim is reused unchanged. No production source,
new friend/accessor, conditional layout or library variant is introduced. The
ordinary Core and Basis Universal libraries remain shared by all consumers.
Existing test bodies and harnesses are unchanged.

Each connection has a bounded event journal; each requester has separate
submission, channel-publication and callback records. Request correlations are
explicit, independent of result counts. The driver temporarily takes the sole
channel-reader role to inspect and restore a complete bounded control batch before
processing the preamble, then asserts the restored batch was fully consumed.
There are no concurrent readers. This detects duplicate result publication even
when the preamble would coalesce the duplicates into a single callback.

Participation and consent are controlled through normal callback intents. The
unavailable case delays the actual participation intent rather than overwriting
production state. A missing address is omitted from the driver's lookup table.
Delayed requests are actual emitted controls retained by the driver and routed
once later; no synthetic pending request is inserted into the preamble.

Public Host restrictions suspend establishment deadlines, and the injected
preamble clock advances one tick per read. Bounded turns establish the functional
outcomes, without sleeps or minimum-duration tests. Each case has a 20-second
process watchdog. These tests do not prove native wake delivery or deadlines.

## Restored coverage

| Selectors | Observable coverage |
| --- | --- |
| `pod-reciprocal`, `pod-rejected` | A/B and B/A requests plus an independent requester share one offer/token per participant. A second request by the independent requester, with a different correlation, receives `busy`. One consent cannot activate. Success follows participant availability; rejection creates no transport or availability. Every accepted request receives exactly one publication and callback with its own correlation and ordered endpoint identities. The independent requester receives no offer and cannot close the connection through either its facade or the public coordinator. A later matching active request reports `already_connected`. |
| `bulk-first`, `bulk-second` | A POD connection remains usable while bulk negotiates. Before consent, differing capacity, valid producer direction and version are refused without disturbing the original request. Matching reciprocal requests share one token, preserving each request's identity order. Both producer directions publish/acquire successfully; the POD connection works before and after bulk retirement. A later match reports `already_connected`. One direction negotiates version 1, the other version 2, checking bulk's nonzero negotiated-version contract without changing any production ABI marker. |
| `invalid` | Zero capacity with a producer, overflowing/ceiling capacities, producer outside the pair, zero bulk version, zero/POD-mismatched version, self-pair and missing endpoint produce the precise failure result. No offer, transport allocation or retained connection remains. A valid request reusing the correlation then exchanges POD data successfully. |
| `unavailable` | An endpoint that has not submitted participation receives no offer. The original request gets `unavailable`; genuine later participation permits a successful request using the same correlation. |
| `correlations` | Complete 48 rejected self-pair requests with correlation 7. Reuse it for a valid pending request; a second use while live returns synchronous `invalid` and emits no control or extra result. After completion, reuse it for an `already_connected` request. Publication, callback and submission counts balance. |
| `pod-` / `bulk-` + `delayed-closing`, `delayed-closed`, `delayed-successor` | Hold a real reciprocal connect control while the original request activates. Delivery during closure returns `closing`; delivery after retirement with admission closed also returns `closing`. With admission open, it establishes a different token and working data path. All delayed controls and result obligations settle exactly once. |
| `pod-replacement`, `bulk-replacement` | Retire and stop the original endpoint normally, then register a new identity at the same address. Old-client close and old-token close cannot affect the successor. Old-token peer routing and bulk facade operations cannot acquire replacement authority. Current-token exchange works, including POD source identity from the replacement endpoint. During closure, hold the replacement's actual acknowledgement: old-client quiescence cannot release successor backing/pins. Genuine quiescence permits release. The bulk case also verifies the replacement's coexisting POD path remains usable. |

Every accepted request has one channel publication and callback at teardown.
Every offered token closes and retires once; every started runtime is destroyed
once. Notification pins and transport backing are released, allocations balance
and memory attribution is empty after fixture destruction.

The stale-quiescence check observes the closing successor, not merely its active
phase. Backing and pin checks run immediately after coordinator progression,
before a later turn can dereference prematurely reclaimed storage. The old record
remains valid as a probe identity; it never receives a new runtime invocation.

Bulk version 2 is an intentional negotiated test value. POD still requires version
1, zero remains invalid, and the private installation ABI stays version 1. No
production contract, compatibility handling or stored artifact format changes.

## Validation and sensitivity

[The harness](../../tests/connection_requests/run_tests.py) runs separately in the
existing Windows CI and Linux CTest matrices (`MorphicConnectionRequests`). It
requires successful exit and the expected suite report; timeout, crash, ignored
selector and unknown case are failures. CTest allows 330 seconds for the harness.

Validation on 30 Nov 2026:

- All 15 cases passed on Windows Debug/Release x64/Win32 and Linux GCC/Clang
  Debug/Release.
- Windows x64 Debug and Linux GCC Debug isolated probes each confirmed 15 passing
  baselines and 30 intended assertion failures across 16 faulty Host-object variants.
- The Windows x64 Debug ordinary suite and preceding establishment, connection
  retention, lifecycle retention and communication facade harnesses passed.
- Policy validation, Visual Studio filters, UTF-8/line endings, unknown-selector
  rejection, documentation links and diff whitespace checks passed.

Faults remove reversed-pair matching, allow a duplicate requester or live
correlation, retain a completed correlation slot, bypass configuration/version or
capacity checks, drop a requester's result, duplicate publications, corrupt result
identity order, ignore a supplied routing token, accept stale close/quiescence
authority, or admit delayed requests despite closing/closed admission. Every
negative run must fail its intended assertion with exit 1. Arbitrary crashes or
timeouts do not count as successful fault detection.

Probes compile one changed Host object into isolated executables linked with the
normal test object and ordinary libraries. They never overwrite production source
or libraries. Existing Windows Release Basis Universal LNK4020 symbol warnings and
probe LNK4075 warnings are retained in the evidence; builds are not warning-free.

## Limits and archive

This is coordinator/preamble coverage. The test driver resolves addresses and
retains client records; it is not CHost's endpoint registry, maintenance driver or
DLL loader. Full registry detachment/replacement, real DLL replacement, native
execution pairings and notification failures remain integration work.

The fan-out case covers two POD participants plus one independent requester;
bulk covers its two reciprocal participants. Requester/global/per-client limits,
terminal requester departure, bulk result pressure across retirement, activation
pressure/deadlines, full-lane POD cancellation, allocation-free POD publication
and facade alignment metadata remain separate. Existing component/native tests
retain their previously documented scope.

The local archive is
`not_for_redistribution/runtime-test-archive/2026-11-30-connection-requests-restoration/`.
It records the approved design, changed source/documents, all matrix results,
regression and mutation logs, commands and SHA-256 manifests. The design was the
only pre-existing uncommitted file. Original and preceding archives are unchanged.
