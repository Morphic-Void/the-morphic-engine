Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
License: MIT (see LICENSE file in repository root)

# Runtime instrumentation: historical cases and current disposition

Audit date: 29 Nov 2026. Source revision: `845af6b824f01d28737a59bcd3877e358ce3b959`.

Case identities and dependency classifications are historical; the current-disposition column records subsequent replacements. The [current audit](runtime_test_instrumentation_audit.md) tracks remaining coverage; the [removal ledger](runtime_test_instrumentation_removal.md) records the removal implementation.

This inventory names every case function in the eight directly affected test translation units,
including independent neighbours that must not disappear accidentally. Function names, parameters
and line numbers refer to the recorded revision; the original assertions and internal loops are
preserved by that revision. Rows are case families, not individual assertions or runtime counts.
Runner wrappers and shared assertion helpers are not counted as separate tests.
Completed batches are checked in the [audit](runtime_test_instrumentation_audit.md);
[current coverage](runtime_test_coverage.md) replaces superseded restoration notes.
Original local reference bodies for the 52 preserved independent families and ten
fully replaced families were retired on 30 Nov 2026. The 74 families retained then
and their shared fixtures remain in the curated archive, including the worker
queue-growth cases subsequently marked obsolete; see the
[retention record](runtime_test_coverage.md#original-reference-retirement). Historical
line numbers are retained, including blanked retired spans in mixed files.
Partial replacements remain partial; the historical 84 dependent/52 independent
family counts are not a current coverage score.

- **Injection**: uses macro-controlled storage/calls, directly or through a fixture.
- **Access**: uses a macro-controlled friend, directly or through a fixture, without the added fault fields.
- **Independent**: no identified dependency on this macro in the case body or its fixture path.
  These cases have been preserved while the dependent definitions were removed.

An Access classification does not endorse exposing all private state. Independent does not mean
free of other test friends, module DLLs, platform conditions, or test environment requirements.
Mixed functions retain independent subcases: in particular startup_rollback, installed_subscription,
setup_allocation_rollback contain separable checks. Installed-subscription and provider setup themselves
depend on Host private access, so those complete families were removed in this task.

## HostWait

Baseline source: `tests/test_suites/HostWait_test_cases.cpp` (historical line numbers below; local retention as described above).

| Case (baseline line) | Dependency | Parameters / execution notes | Current disposition |
| --- | --- | --- | --- |
| `publication_boundaries` (95) | Injection | See source assertions and runner. | Public checks retained and expanded; native wake/release and repeated-publication replacements added. Exact reset/ack/park interleavings remain outstanding; see [restoration](runtime_test_coverage.md#owner-wait). |
| `delayed_signal` (136) | Injection | See source assertions and runner. | Original removed and archived. Public native-wakeup regressions added; deterministic delayed native signal and stored native-failure checks remain outstanding; see [restoration](runtime_test_coverage.md#owner-wait). |
| `adapters` (166) | Independent | See source assertions and runner. | Retained |
| `cadence` (244) | Independent | See source assertions and runner. | Retained |
| `native_queue` (273) | Independent | See source assertions and runner. | Retained |

## HostRuntime

Baseline source: `tests/test_suites/HostRuntime_test_cases.cpp` (historical line numbers below; local retention as described above).

| Case (baseline line) | Dependency | Parameters / execution notes | Current disposition |
| --- | --- | --- | --- |
| `fatal_probe` (48) | Injection | Modes 3/4/0; separate fatal subprocess harness. | Removed; archived |
| `rejected_scan` (155) | Injection | See source assertions and runner. | Removed; archived |
| `final_worker_publication` (167) | Injection | See source assertions and runner. | Removed; archived |
| `clock_failures` (205) | Injection | Failure modes 1 and 2. | Removed; archived |
| `notification_shutdown_retention` (243) | Access | See source assertions and runner. | Removed; archived |
| `context_installation_failure` (373) | Independent | See source assertions and runner. | Retained |

## HostMaintenance

Baseline source: `tests/test_suites/HostMaintenance_test_cases.cpp` (historical line numbers below; local retention as described above).

| Case (baseline line) | Dependency | Parameters / execution notes | Current disposition |
| --- | --- | --- | --- |
| `startup_module_requests` (118) | Access | See source assertions and runner. | Removed; archived |
| `early_self_change` (178) | Access | See source assertions and runner. | Removed; archived |
| `thread_outcomes` (417) | Access | Parameters: `const bool requester_stops`. Both values in the runner. | Removed; archived |
| `direct_pump_pressure` (659) | Access | Parameters: `const bool close_under_pressure`. Both values in the runner. | Removed; archived |
| `readiness` (752) | Access | Scenarios 0..9; scenario 7 writes preparation state. | Removed; archived |
| `terminal_batch` (821) | Access | Parameters: `const bool completed`. Both values in the runner. | Removed; archived |
| `child_host_stop` (867) | Access | See source assertions and runner. | Removed; archived |
| `ordered_shutdown` (1059) | Access | See source assertions and runner. | Replaced by public real-module ordered unload/Host-shutdown cases; see [coverage record](runtime_test_coverage.md#ordered-shutdown). Private Host-state assertions retired.  Original reference body retired 30 Nov 2026. |
| `ready_fifo_request` (1106) | Access | Parameters: `const bool preparation_first`. Both values in the runner. | Removed; archived |
| `stop_identity` (1175) | Access | See source assertions and runner. | Removed; archived |
| `rejected_creation` (1232) | Access | See source assertions and runner. | Removed; archived |
| `seal_lanes` (1262) | Access | Parameters: `const bool owner_first`. Both values in the runner. | Removed; archived |
| `startup_rollback` (1310) | Injection | Already installed notification; refused native creation. | Partial: public checks retained |
| `failed_preparation_join` (1338) | Injection | See source assertions and runner. | Original removed/archived; [partial package replacement](runtime_test_coverage.md#package-and-subscription). Provisioning rejection and injected join refusal remain gaps. |
| `bounds` (1378) | Access | See source assertions and runner. | Removed; archived |
| `deferred_retirement` (1403) | Access | See source assertions and runner. | Removed; archived |
| `retained_capture_pressure` (1462) | Access | See source assertions and runner. | Removed; archived |
| `installed_subscription` (1644) | Injection | See source assertions and runner. | Original removed/archived; [normal component subscription restored](runtime_test_coverage.md#package-and-subscription). Host fan-out, quiet-window and injected join refusal remain gaps. |

## ModulePreamble

Baseline source: `tests/test_suites/ModulePreamble_test_cases.cpp` (historical line numbers below; local retention as described above).

| Case (baseline line) | Dependency | Parameters / execution notes | Current disposition |
| --- | --- | --- | --- |
| `provider_facade_requests` (82) | Independent | See source assertions and runner. | Retained |
| `provider_pending_lifetimes` (120) | Independent | See source assertions and runner. | Retained |
| `pressure_diagnostics` (157) | Independent | See source assertions and runner. | Retained |
| `executive_timing_policy` (199) | Independent | See source assertions and runner. | Retained |
| `pressure_and_fairness` (262) | Independent | See source assertions and runner. | Retained |
| `bounded_storage` (336) | Independent | See source assertions and runner. | Retained |
| `finite_output_turns` (405) | Independent | See source assertions and runner. | Retained |
| `retained_reply_storage` (444) | Independent | See source assertions and runner. | Retained |
| `execution_boundary` (537) | Independent | See source assertions and runner. | Retained |
| `common_dispatch_and_frontiers` (681) | Independent | See source assertions and runner. | Retained |
| `host_retained_ingress` (779) | Access | See source assertions and runner. | Removed; archived |
| `fallback_continuation_and_terminal` (828) | Access | See source assertions and runner. | Removed; archived |
| `host_private_frontiers` (872) | Access | See source assertions and runner. | Removed; archived |
| `private_connection_activation` (912) | Access | See source assertions and runner. | Removed; archived |
| `preamble_connection_cancellation` (1205) | Access | See source assertions and runner. | Removed; archived |
| `common_bulk_buffers` (1542) | Access | All four consumer_first/reciprocal combinations. | Original removed/archived; [pumped facade roles, capacity, latest/held views and POD coexistence](runtime_test_coverage.md#communication-facade), plus [reciprocal requests in both producer directions](runtime_test_coverage.md#connection-requests), restored. Facade alignment metadata remains separate. |
| `common_bulk_configuration` (1623) | Access | Parameters: `const bool wrong_producer`. Both values in the runner. | Original reference retired; [capacity/producer conflicts, accepted bulk/POD coexistence and continued exchange restored](runtime_test_coverage.md#connection-requests).  Original reference body retired 30 Nov 2026. |
| `common_bulk_validation` (1653) | Access | See source assertions and runner. | Original reference retired; [zero/overflowing capacity, invalid producer and zero-version rejection with cleanup/recovery restored](runtime_test_coverage.md#connection-requests).  Original reference body retired 30 Nov 2026. |
| `common_bulk_allocation` (1671) | Access | See source assertions and runner. | Original removed/archived; [record and transport allocation-failure sweeps restored for POD/bulk](runtime_test_coverage.md#connection-establishment). Partial notification-pin acquisition failure remains separate. |
| `common_bulk_retained_closure` (1692) | Access | Parameters: `const bool wake_failed`. Both values in the runner. | Original removed/archived; [component retention](runtime_test_coverage.md#connection-retention) and [pumped held-view facade closure in both producer roles](runtime_test_coverage.md#communication-facade) restored. Wake-failure branch remains a gap. |
| `common_partial_installation` (1759) | Access | Parameters: `const bool bulk`. Both values in the runner. | Original removed/archived; [queued-after-stop and blocked-installation cleanup restored for POD/bulk in both endpoint orders](runtime_test_coverage.md#connection-establishment). Native execution pairings remain separate. |
| `common_activation_and_timeout` (1783) | Access | All four expire/bulk combinations. | Removed; archived |
| `common_request_conflicts` (1866) | Access | See source assertions and runner. | Original reference retired; [bulk/POD version checks, actual delayed participation and duplicate-request outcomes restored](runtime_test_coverage.md#connection-requests).  Original reference body retired 30 Nov 2026. |
| `common_delayed_request` (1914) | Access | (after_retirement, successor): (false,false), (true,false), (true,true). | Original reference retired; [closing rejection, closed-admission rejection and fresh successors restored for POD/bulk](runtime_test_coverage.md#connection-requests).  Original reference body retired 30 Nov 2026. |
| `common_activation_pressure` (1958) | Access | See source assertions and runner. | Removed; archived |
| `common_pod_exchange` (2000) | Access | See source assertions and runner. | Original removed/archived; [bidirectional pumped facade FIFO, payload/correlation and source identity restored](runtime_test_coverage.md#communication-facade). Native execution pairings remain separate. |
| `common_pod_pressure` (2045) | Access | Parameters: `const bool cancel`. Both values in the runner. | Original removed/archived; [real lane saturation, no-spin capacity readiness and lossless retry restored](runtime_test_coverage.md#communication-facade). Cancellation while output is full and native capacity wakeups remain gaps. |
| `common_pod_wake_failure` (2101) | Access | Parameters: `const bool after_read`. Both values in the runner. | Removed; archived |
| `common_retirement_admission` (2125) | Access | See source assertions and runner. | Removed; archived |
| `common_native_join_retention` (2197) | Injection | Parameters: `const bool bulk`. Both values in the runner. | Original removed/archived; [POD/bulk native lifetime replacement](runtime_test_coverage.md#connection-retention). Injected join refusal and failed module-create semantics remain gaps. |
| `common_endpoint_pairings` (2416) | Access | See source assertions and runner. | Removed; archived |
| `common_explicit_consent` (2476) | Access | Parameters: `const bool reject`. Both values in the runner. | Original removed/archived; [consent barriers/refusal](runtime_test_coverage.md#connection-establishment) and [reciprocal POD plus independent-requester success/rejection fan-out](runtime_test_coverage.md#connection-requests) restored. Requester limits/departure remain separate. |
| `common_requester_limit` (2507) | Access | Parameters: `const bool departing`. Both values in the runner. | Removed; archived |
| `common_connection_limits` (2581) | Access | Parameters: `const bool overall`. Both values in the runner. | Removed; archived |
| `common_result_after_retirement` (2620) | Access | See source assertions and runner. | Original removed/archived; [independent-requester POD result retention restored](runtime_test_coverage.md#connection-establishment), including success/cancellation status, exact publication and recovery. Bulk result pressure and requester departure remain separate. |
| `common_reused_correlation` (2657) | Access | See source assertions and runner. | Original reference retired; [48 completed rejections, live-correlation exclusion, successful reuse and already-connected result restored](runtime_test_coverage.md#connection-requests).  Original reference body retired 30 Nov 2026. |
| `common_authenticated_selection` (2672) | Access | Parameters: `const bool pump`. Both values in the runner. | Original removed/archived; [two direct sources plus Host, source authority, direct-input pause/resume and close isolation restored for pumped preambles](runtime_test_coverage.md#communication-facade). Native pairings and scheduler fairness remain separate. |
| `common_close_during_signal` (2770) | Access | Parameters: `const bool pump`. Both values in the runner. | Original removed/archived; [admitted-operation retention restored for POD/bulk](runtime_test_coverage.md#connection-retention). Original module-preamble pairing matrix remains deferred. |
| `common_deferred_quiescence` (2813) | Access | Original used POD despite its bulk fixture name. | Original removed/archived; [real-preamble pressure, stale-control and successor-token coverage restored for POD/bulk](runtime_test_coverage.md#preamble-lifecycle). Native wake delivery and the execution pairing matrix remain separate. |
| `common_address_replacement` (2856) | Access | See source assertions and runner. | Original removed/archived; [POD/bulk replacement identity, stale routing/close/quiescence rejection and current exchange restored at the coordinator/preamble boundary](runtime_test_coverage.md#connection-requests). Full Host registry detachment and real DLL replacement remain separate. |
| `provider_borrow_destruction_gate` (2894) | Access | See source assertions and runner. | Removed; archived |
| `standard_coordinator_controls` (2972) | Independent | See source assertions and runner. | Retained |
| `standard_coordinator_child` (3116) | Access | See source assertions and runner. | Removed; archived |
| `module_dll_execution` (3171) | Access | Ordinary: Audio, Rendering, Platform. Focused: LifecycleService also. | Removed; archived |
| `executive_dll_retries` (3437) | Independent | See source assertions and runner. | Retained |
| `pumped_destroy_refusal` (3663) | Access | See source assertions and runner. | Removed; archived |
| `global_failure_shutdown` (3750) | Access | See source assertions and runner. | Removed; archived |
| `replacement_result_retention` (3874) | Access | See source assertions and runner. | Removed; archived |
| `platform_fixture_report_stop` (3998) | Independent | See source assertions and runner. | Retained |
| `rejected_execution_roles` (4116) | Independent | See source assertions and runner. | Retained |
| `setup_allocation_rollback` (4138) | Injection | Two allocation sweeps; second ends at injected native-create refusal. | Partial: public checks retained |
| `host_output_admission_turn` (4220) | Access | See source assertions and runner. | Removed; archived |
| `operation_owned_outputs` (4304) | Access | See source assertions and runner. | Removed; archived |
| `report_owned_outputs` (4361) | Access | See source assertions and runner. | Removed; archived |
| `serviced_driver` (4416) | Independent | See source assertions and runner. | Retained |
| `run_audio_preamble_service` (4776) | Access | Parameters: `const modules::SExecutionV1& execution, void* const context, std::atomic<unsigned>& opens, std::atomic<unsigned>& starts, std::atomic<unsigned>& closes, std::atomic<std::uint32_t>& complete, std::atomic<bool>& output_wait`. | Removed; archived |
| `run_rendering_preamble_protocol` (4915) | Access | See source assertions and runner. | Removed; archived |
| `run_executive_submission_failure` (5090) | Independent | Parameters: `modules::CBoundModule& binding`. | Retained |
| `run_executive_preamble_protocol` (5268) | Access | 15 ECase scenarios, from loaded through audio_load_failure. | Removed; archived |

## PlatformReport

Baseline source: `tests/test_suites/PlatformReport_test_cases.cpp` (historical line numbers below; local retention as described above).

| Case (baseline line) | Dependency | Parameters / execution notes | Current disposition |
| --- | --- | --- | --- |
| `transfer` (150) | Independent | See source assertions and runner. | Retained |
| `receipt_then_request` (176) | Independent | See source assertions and runner. | Retained |
| `failures` (195) | Independent | See source assertions and runner. | Retained |
| `restricted_deadline` (243) | Independent | See source assertions and runner. | Retained |
| `malformed` (274) | Independent | See source assertions and runner. | Retained |
| `fact_provenance` (355) | Independent | See source assertions and runner. | Retained |
| `capture_boundaries` (521) | Access | Scenarios 0..2. | Removed; archived |
| `handoff` (595) | Access | Phases 0..2. | Removed; archived |

## PlatformWindow

Baseline source: `tests/test_suites/PlatformWindow_test_cases.cpp` (historical line numbers below; local retention as described above).

| Case (baseline line) | Dependency | Parameters / execution notes | Current disposition |
| --- | --- | --- | --- |
| `coherent_state_and_close` (437) | Independent | See source assertions and runner. | Retained |
| `facade_output_pressure` (483) | Independent | See source assertions and runner. | Retained |
| `fifo_capacity_and_late_ready` (499) | Independent | See source assertions and runner. | Retained |
| `deadlines_and_partial_failure` (532) | Independent | See source assertions and runner. | Retained |
| `controller_departure_and_cancel` (576) | Independent | See source assertions and runner. | Retained |
| `shared_slice_and_loss` (606) | Independent | See source assertions and runner. | Retained |
| `command_slice_and_failure_retention` (636) | Independent | See source assertions and runner. | Retained |
| `native_progress` (690) | Independent | See source assertions and runner. | Retained |
| `notification_pressure` (719) | Independent | See source assertions and runner. | Retained |
| `unsupported_completions_under_pressure` (757) | Independent | See source assertions and runner. | Retained |
| `actual_native_window` (845) | Independent | Separate --platform-native runner; see source for scenarios. | Retained |
| `shutdown_scope` (998) | Access | See source assertions and runner. | Removed; archived |

## PumpExecution

Baseline source: `tests/test_suites/PumpExecution_test_cases.cpp` (historical line numbers below; local retention as described above).

| Case (baseline line) | Dependency | Parameters / execution notes | Current disposition |
| --- | --- | --- | --- |
| `run_provider_execution_focused` (138) | Injection | 16 named scenarios, selected by four provider CLI groups; mixed-refused injects creation refusal. | Removed; archived |
| `pump_credit_custody` (651) | Independent | See source assertions and runner. | Retained |
| `pump_borrow_custody` (822) | Independent | See source assertions and runner. | Retained |
| `pump_shutdown_close` (961) | Independent | See source assertions and runner. | Retained |
| `pump_close_retry` (1027) | Independent | See source assertions and runner. | Retained |
| `pump_notification_custody` (1173) | Independent | See source assertions and runner. | Retained |
| `pump_modal_custody` (1342) | Independent | See source assertions and runner. | Retained |
| `pump_schema_custody` (1526) | Independent | See source assertions and runner. | Retained |
| `pump_platform_shell` (1739) | Independent | See source assertions and runner. | Retained |
| `pump_report_snapshots` (1855) | Independent | See source assertions and runner. | Retained |
| `pump_report_custody` (1972) | Independent | See source assertions and runner. | Retained |
| `pump_report_injected` (2127) | Independent | See source assertions and runner. | Retained |
| `pump_native_custody` (2365) | Independent | See source assertions and runner. | Retained |
| `pump_operation_timing` (2510) | Independent | See source assertions and runner. | Retained |
| `run_pump_executive_focused` (2578) | Independent | Separate --pump-executive; public execution descriptor fixture. | Retained |

## SchemaService

Baseline source: `tests/test_suites/SchemaService_test_cases.cpp` (historical line numbers below; local retention as described above).

| Case (baseline line) | Dependency | Parameters / execution notes | Current disposition |
| --- | --- | --- | --- |
| `process_operations` (314) | Access | See source assertions and runner. | Partial replacement: [SchemaCompletion](runtime_test_coverage.md#schema-service) covers owned and retained single-source outputs, three distinct retained sources composed by role, multiple acquisitions in both release orders/output kinds, closed-source acquisition rejection, release/disposal and reclamation. Full assembly/output matrix, duplicate-source aliasing, alignment and invalid retained runtime/closing-source process admission remain. |
| `process_rejection` (374) | Access | See source assertions and runner. | Partial replacement: [SchemaCompletion](runtime_test_coverage.md#schema-service) checks an admitted malformed section and exhausted work credits. Original admission, role/conflict, other limit and runtime semantic-rejection matrices remain. |
| `process_transport_and_pins` (664) | Access | See source assertions and runner. | Partial replacement: [SchemaCompletion retained cases](runtime_test_coverage.md#schema-service) release all source acquisitions, require disposal to remain unpublishable during outstanding work, and verify reclamation plus independent derived output. Cancellation, pressure, partial rejection and joined missing-completion cleanup extend this coverage. Lifetime cases restore public wrong-client acquisition release checks. Owning-ingress full/retry and internal submission remain; original reference retained. |
| `process_drain` (725) | Access | See source assertions and runner. | Replaced by [SchemaCompletion](runtime_test_coverage.md#schema-service) `lost-before`/`lost-after`: real native return/join/drain, delivery failure and readable historical acquired output through release/disposal. Full CHost final-publication race remains separate.  Original reference body retired 30 Nov 2026. |
| `process_worker_failure` (746) | Access | See source assertions and runner. | Conditioning-allocation subcase replaced by [SchemaCompletion](runtime_test_coverage.md#schema-service) `allocation` with synchronized scoped injection. Queue-growth uncertain publication/poisoning subcase obsolete after the fixed-ring worker conversion (`d5b3bcca`); original source remains archived as historical reference. |
| `process_departure` (789) | Access | See source assertions and runner. | Replaced by [SchemaCompletion departure cases](runtime_test_coverage.md#schema-service) before/after execution: retained original endpoint, separate successor identity, no late/misdirected reply and explicit private reclamation. Real Host registry/DLL replacement remains separate.  Original reference body retired 30 Nov 2026. |
| `process_shared_budget` (806) | Independent | See source assertions and runner. | Retained |
| `process_pressure` (846) | Access | See source assertions and runner. | Removed; archived |
| `process_deadlines` (898) | Access | See source assertions and runner. | Removed; archived |
| `process_full_output` (938) | Access | at_acceptance true/false. | Replaced: [terminal](runtime_test_coverage.md#schema-service) `full-output` and [acceptance](runtime_test_coverage.md#schema-service) `acceptance-full` check credit retention and allocation-free retry. Lifetime cases restore preservation of a live client's published acquisition, and extend it to stopped/nonquiescent retention, quiescent abandonment cleanup and client isolation. The old body checked live cleanup followed by explicit release, not actual abandonment; retained locally as historical reference. |
| `schema_full_output` (987) | Access | See source assertions and runner. | Replaced by [SchemaPrepare](runtime_test_coverage.md#prepared-schema-service) `full-success`/`full-failure` and `abandonment`: allocation-free retry, exact result/credit settlement, live acquisition preservation and stopped-client worker retirement.  Original reference body retired 30 Nov 2026. |
| `worker_poison` (1027) | Access | retiring false/true. | Both queue-growth uncertain-publication variants obsolete after the fixed-ring worker conversion (`d5b3bcca`). Separate current contracts are covered by [SchemaPrepare](runtime_test_coverage.md#prepared-schema-service) `input-rejection`/`input-retirement` and the four `lost-*`/`retire-lost-*` joined settlement cases; these do not restore poisoned-post scenarios or establish full Host join/drain ordering. Original source remains archived as historical reference. |
| `vanished_recipient` (1074) | Access | See source assertions and runner. | Replaced by [SchemaPrepare](runtime_test_coverage.md#prepared-schema-service) `departure-before`/`departure-after`: retained original obligation, no late result, separate successor isolation and worker retirement before teardown. Real Host registry/DLL replacement remains separate.  Original reference body retired 30 Nov 2026. |

## Baseline runner and helper dependencies

This section describes the archived baseline. See the removal ledger for current registrations.

- `HostWait`: `run_host_wait_tests` -> TimedWait. `limit`, `SPublication` and `await` support the first two cases.
- `HostRuntime`: `run_host_runtime_tests` -> HostPump and `--host-services`; `run_host_fatal_probe` is separate.
- `HostMaintenance`: `run_host_maintenance_tests` -> HostPump. Focused selectors are `--host-maintenance`,
  `--maintenance-pressure`, and `--ordered-execution`. `submit_child` and `expect_child_destroyed` are shared
  assertion helpers. `SThreadPackageTestAccess` supplies private resource/creation/preparation observations.
- `ModulePreamble`: `run_module_preamble_tests` -> HostPump. CommonBulk, CommonEstablishment, CommonPod,
  CommonNativeJoin and CommonMulti runners -> DirectConnections -> HostPump; focused counterparts exist.
  Provider facade and standard coordinator runners also feed `--host-services`.
  `run_audio_preamble_service` is called from Audio; `run_rendering_preamble_protocol` from TextureBatch;
  `run_executive_preamble_protocol` and the independent submission-failure case from ErasedOwner.
  Preserve these cross-file calls when changing registrations.
- `SCommonBulkFixture`, `SCommonMultiFixture` and `SExecutiveStartupHarness` in ModulePreamble transitively
  depend on the conditional accessors. `tests/support/module_preamble_fixture.hpp` includes
  `tests/support/direct_connection_fixture.hpp`; both helper definitions must be dealt with before removing the macro.
- `PlatformReport`: six independent cases plus the two Host access case families; Windows report
  enumeration tests in PlatformReportWindows are independent of this macro.
- `PlatformWindow`: only `shutdown_scope` needs this Host friend. The separate platform access friend is not
  controlled by this macro. `prepare_platform_test_binding` is defined in HostMaintenance; moving/deleting
  that file must preserve the helper needed here.
- `PumpExecution`: the provider runner depends on Host access. Its four selectors are provider-execution,
  provider-refusals, provider-retirement and provider-notification. Other pump cases use different
  fixtures/friends and should survive this removal; the shared header include still needs separating.
- `SchemaService`: `SFixture`/`SProcessFixture` use controlled CThreadPackage resources without starting a native
  worker; all listed cases except process_shared_budget depend on that setup. Runner -> BundleRequests;
  focused selector `--schema-process`.

DirectConnectionsâ€™ own bulk backing/concurrent exchange cases, LifecycleExecution and InputExecution
fixtures have no direct macro dependency. Their delegation through affected runners is not a reason
to remove those independent tests. Audio, TextureBatch, ErasedOwner and BundleRequests also retain
their other tests; only the delegation identified above is affected.

The recorded revision remains the authority for every assertion, helper, platform guard and loop.
Current disposition is recorded per row above. Baseline line numbers remain historical.
