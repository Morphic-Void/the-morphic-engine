# Stage 1A.2 Vulkan bootstrap and instance access

## Post-installation native qualification, 6 December 2026

Ritchie installed Vulkan SDK 1.4.363.1 and explicitly authorised layer discovery
and the three previously outstanding Windows x64 Debug native runs. **All three
executions succeeded with complete, clean validation diagnostics and checked
cleanup. Independent evidence review and overarching reconciliation remain pending;
the qualification gates and overall 1A.2 acceptance are not closed by this record.**
The earlier missing-layer attempts remain historical failures, with their original
identities and logs preserved. No production/test source, header/build pin, binary,
coordinator document or stage plan was changed for these runs; no rebuild or
unrelated qualification matrix was performed. No commit or push is authorised.

B1 has since received both focused and overarching scoped implementation clearance,
as recorded in the coordinator-owned stage plan. This section is a qualification-
only addition to that reviewed package. The exact pre-addition record is retained
as `build/vulkan-stage1a2/post-sdk/pre-installation-record.md`, SHA-256
`a42a31be9761ccede50c291fa78afe8cee01bea2e91f6027a87affd7df6b7a73`. All 38 reviewed inputs, 36 binary entries and
770 B1 evidence entries matched before and after the new runs. The eleven coordinator
documents match this task's starting snapshot; the stage plan had legitimately
changed since B1 to record review clearance and this dispatch, so the old verifier's
coordinator-snapshot assertion no longer described the current document baseline.

### Installed x64 discovery and effective configuration

A separate 64-bit pre-instance probe used the explicit System32 loader and queried
only the loader version, instance layers and global/layer instance extensions.
It created no instance or device. Both that probe and the actual engine logs find
`VK_LAYER_KHRONOS_validation`, API 1.4.363, implementation 1. The layer advertises
`VK_EXT_debug_utils` revision 1 and `VK_EXT_layer_settings` revision 2, as well as
debug-report revision 9 and validation-features revision 2 (the latter two are not
enabled). Installed SDK metadata and `vulkaninfoSDK.exe` report 1.4.363.1; no full
vulkaninfo device inventory was run. The validation DLL has no PE version resource,
so the observed API/implementation values and its exact hash identify it.

| Installed input | Identity |
| --- | --- |
| Loader | `C:/Windows/System32/vulkan-1.dll`, x64 0x8664, file version 1.4.363.1, API 1.4.363 |
| Loader SHA-256 | `f4740173f8706ee968cbf5611246877b55ce9ec1027bccd6aa3a632154378a5b` |
| Validation manifest | `C:/VulkanSDK/1.4.363.1/Bin/VkLayer_khronos_validation.json`; enabled DWORD 0 registration under HKLM's 64-bit `SOFTWARE/Khronos/Vulkan/ExplicitLayers` |
| Manifest SHA-256 | `672a281330703083230ff02cabdd1afd524b600e0a11ae8610119e06e4183b02` |
| Resolved validation DLL | `C:/VulkanSDK/1.4.363.1/Bin/VkLayer_khronos_validation.dll`, x64 0x8664 |
| Validation DLL SHA-256 | `451ed11cbc799f858cbc0e843766d2990527c03f93f7a85f03bc1e67b605a435` |

Each engine console trace confirms the resolved DLL was loaded, inserted into the
instance chain and unloaded. The app explicitly requested exactly one layer,
`VK_LAYER_KHRONOS_validation`; the installed implicit OBS_HOOK, NV_present and
NV_optimus layers also appear in the loader's actual chain. There was no forced
validation/layer-path override. Inherited Vulkan variables were only `VULKAN_SDK`
and `VK_SDK_PATH`; the evidence harness added process-local `VK_LOADER_DEBUG=all`
for loader tracing, and the unchanged native runner selected its ordinary
`MORPHIC_VULKAN_BOOTSTRAP_TEST` case. The loader reports no active
`vk_loader_settings.json`. The per-run environments and isolated configs are saved.

All instances used API 1.3.0, the existing application ceiling, despite loader/layer
API 1.4.363. The repository-owned Vulkan-Headers remain pinned to
`vulkan-sdk-1.4.321.0`, commit `2cd90f9d20df57eac214c148f3aed885372ddcfe`;
the existing cache verification succeeded without acquisition. SDK installation
did not replace the engine's includes or alter its build dependencies.

The production callback is configured for warning/error severity and general,
validation and performance types, supplied in the instance creation pNext chain
and then through the successfully created debug-utils messenger. Its backing
survives instance destruction and the post-destruction drain. These native runs
returned zero retained diagnostics after destruction, with no dropped, truncated
or invalid text. This establishes a clean captured run, not a claim that a native
warning/error callback was deliberately induced. Synchronisation qualification
covers instance/layer setup and the count-only query, not GPU hazard detection.

### Core / required validation / W1

Successful native execution: engine exit 0 in 6.853 seconds,
no 120-second watchdog timeout. The existing runner also passed its exact-grant,
owner-thread, profile/settings, preparation-order and join checks.
Enabled instance extensions: `VK_EXT_debug_utils`.
Application `validate_sync` setting: no explicit synchronisation setting; ordinary required validation.

Ordered events: instance created 169, grant published
176, protected count query returned 181,
same grant consumed 184, instance destroyed
188, diagnostics drained 189,
loader unloaded 190. Creation/destruction/unload owner:
17136. Exact token/generation/grant: 1/1/1. All diagnostic
counts were zero (messages, errors, dropped, truncated, invalid text); no warnings
required disposition. The eleven unrelated Host negative diagnostics matched
their expected scenarios and following successful results.

Evidence directory: `post-sdk/x64-Debug-core-required-w1/`.
Ordered-log SHA-256: `5214f04d2a758e14d59d571b46aa56e43fed1f5545785b7196ea93bc8953540c`.

### Presentation / required validation / W2

Successful native execution: engine exit 0 in 6.849 seconds,
no 120-second watchdog timeout. The existing runner also passed its exact-grant,
owner-thread, profile/settings, preparation-order and join checks.
Enabled instance extensions: `VK_EXT_debug_utils`, `VK_EXT_surface_maintenance1`, `VK_KHR_get_surface_capabilities2`, `VK_KHR_surface`, `VK_KHR_surface_maintenance1`, `VK_KHR_win32_surface`.
Application `validate_sync` setting: no explicit synchronisation setting; ordinary required validation.

Ordered events: instance created 178, grant published
184, protected count query returned 190,
same grant consumed 193, instance destroyed
197, diagnostics drained 198,
loader unloaded 199. Creation/destruction/unload owner:
11220. Exact token/generation/grant: 1/1/1. All diagnostic
counts were zero (messages, errors, dropped, truncated, invalid text); no warnings
required disposition. The eleven unrelated Host negative diagnostics matched
their expected scenarios and following successful results.

Evidence directory: `post-sdk/x64-Debug-presentation-required-w2/`.
Ordered-log SHA-256: `068874455a722f6f6ecef4e74cea4c66e3d8bf8cba722d844f9604b18de2e29c`.

### Core / synchronisation-required / W1

Successful native execution: engine exit 0 in 6.830 seconds,
no 120-second watchdog timeout. The existing runner also passed its exact-grant,
owner-thread, profile/settings, preparation-order and join checks.
Enabled instance extensions: `VK_EXT_debug_utils`, `VK_EXT_layer_settings`.
Application `validate_sync` setting: true, supplied through `VkLayerSettingsCreateInfoEXT` as one `VK_LAYER_SETTING_TYPE_BOOL32_EXT` value; core validation remains enabled.

Ordered events: instance created 170, grant published
177, protected count query returned 182,
same grant consumed 185, instance destroyed
189, diagnostics drained 190,
loader unloaded 191. Creation/destruction/unload owner:
30732. Exact token/generation/grant: 1/1/1. All diagnostic
counts were zero (messages, errors, dropped, truncated, invalid text); no warnings
required disposition. The eleven unrelated Host negative diagnostics matched
their expected scenarios and following successful results.

Evidence directory: `post-sdk/x64-Debug-core-synchronisation-w1/`.
Ordered-log SHA-256: `1b6174a050ad1bef08f3c02c356d0c46001abfc990da75af23b35aad846c0b27`.

### Diagnostic and lifetime inspection

All three runner processes and engine processes exited 0, with no timeout.
Additional inspection of saved logs matched grant publication/return/consumption
identities and required native-call/retirement ordering. The same Rendering owner
created, destroyed and unloaded each instance context. Both worker preparation
results succeeded before either stop; each direction published and consumed its
single RequestsClosed marker, each worker destroyed with zero outstanding work,
and both real service-thread joins followed worker destruction. Exact event rows
and IDs are retained in `post-sdk/case-review.json`.

No loader or validation warning/error lines were found. Each engine log's eleven
error-level Host messages are expected negative acceptance cases (missing files,
failed saves, malformed documents and rejected policies). They were matched to
`tests/support/host_expected_diagnostics.json`, including the following correlated
passed scenario, rather than ignored based on exit status. There were no remaining
unexpected diagnostics. Initial sandbox discovery attempts failed on read-only
registry access; those logs are retained separately. Native discovery and all three
qualification runs used the normal installed registry environment outside that
restriction. This task performed no installation, validation disabling or
qualification waiver.

### Additional frozen inputs and evidence

The existing runner command for each case is preserved verbatim in the corresponding
`post-sdk/x64-Debug-*.json`: `python tests/vulkan_audit/run_tests.py --host
build/bin/x64/Debug/MorphicEngine.exe --suite bootstrap-native`, with the requested
profile/validation/workers and unique output directory above. Each wrapper has a
150-second outer watchdog and the existing engine watchdog is 120 seconds.
Pre/post snapshots surround each run and confirm stable engine/module/loader/layer
identities; the native runner's own hashes agree. Only those three native cases ran.
The principal unchanged hashes are engine
`9145747859e49d8fed4f11765010e432017edd161b52d6d536063305a4fe3bed` and Rendering DLL
`ef25964815c8c8178df64ab45ad11b610716d33c483777b5242f80393717c238`.

| Manifest under `build/vulkan-stage1a2/` | Entries | SHA-256 |
| --- | ---: | --- |
| `post-sdk/source-inputs.sha256` | 38 | `46ebb027e13eab75b9aa0762f90b3d492c64c14f08040f8dcc79d5b1f78a64e3` |
| `post-sdk/qualification-binaries.sha256` | 36 | `e868c6f96ca33c0ff5a47da11fdefa1b6083af4398eee333cb7cf2ea181f59fd` |
| `post-sdk/runtime-inputs.sha256` | 8 | `1b501704baf77509a20ef68d90e06266961df124e16f7269c8aa02b4b4395763` |
| `post-sdk/qualification-evidence.sha256` | 176 | `5ead92cac0cce98eb0cc160704799ef3c3cbe0b12f84fa70c25e4362f04ea906` |

The first two preserve the B1 identities and use repository-relative paths. Runtime
inputs use absolute paths for the engine/four modules and installed loader/layer
DLL/manifest. Evidence paths are relative to `build/vulkan-stage1a2/` and cover only
this additional package, including the pre-addition record, installed metadata,
commands/configs, all output/ordered logs, input snapshots and inspection scripts.
The evidence manifest excludes itself, `post-sdk/package.json` and the current
implementation record to avoid self-reference. The package descriptor supplies
their final identities and links the unchanged B1 package. No historical manifest
or evidence file was overwritten. The eventual source boundary remains the same
38 inputs plus this record; all review and commit gates remain explicit. The tracked
line-ending guard passed, and the current record's LF/final-newline checks passed.

## Historical B1 correction and recovery freeze, 6 December 2026

B1 is corrected and this updated package is frozen for independent re-review.
The prior focused and Host-interface clearances apply to their original reviewed
boundary; they are not acceptance of this correction. Overarching review and
stage-plan reconciliation remain pending. No commit or push is authorised or made.
The replacement chat recovered the existing seven-file correction without further
production or test-source edits. The eleven coordinator documents are unchanged.

**Three required native qualifications remain UNMET:** Windows x64 Debug
Core/required validation/W1, Presentation/required validation/W2, and
Core/synchronisation-required/W1. Their historical processes exited 1 without
timeout at missing `VK_LAYER_KHRONOS_validation` preflight. They were not rerun.
The installed environment is unchanged. Native validation-layer version/settings
and validation-enabled instance/callback operation remain unqualified. Controlled,
validation-off and ASan success do not waive these gates or establish overall 1A.2
checkpoint acceptance.

### Narrow correction and contracts

`vulkan_instance.cpp` now locates the NUL inside each fixed native array and
validates its preceding bytes as strict UTF-8 before logging, comparing or
publishing the rows. Layer/extension names must be nonempty; layer descriptions
may be empty. The Rendering-local validator explicitly rejects byte C0, so it
cannot inherit Foundation's modified UTF-8 C0 80 allowance. No Foundation policy
was changed. A complete fill is held separately until all rows pass. Incomplete
or malformed fills cannot escape through observations, including cancellation.
Failure returns `query_failed` with a field-specific `invalid native text` reason,
preserves the native query result, and never repairs an unterminated array.

The related bootstrap text inspection also covered loader identity/error arrays
and retained callback ID/message text. Loader arrays are checked before logging
or copying into observations; unload logs use the validated observation.
Windows conversion uses explicit lengths, strict UTF-16 conversion and a checked
output terminator, with a numeric conversion-failure diagnostic. Callback text
retains bounded valid UTF-8; invalid text is visibly marked and increments the new
`SObservations::invalid_text` counter, making diagnostic completeness fail.
Pointer-based callback strings still rely on Vulkan's readable, NUL-terminated
string contract; the fixed-array checks do not validate arbitrary native pointers.

The seven changed original inputs are `vulkan_instance.cpp/.hpp`,
`vulkan_loader.cpp`, and `tests/vulkan_audit/bootstrap_cases.cpp`, `controlled.hpp`,
`lifetime.cpp`, `run_tests.py`. The new count/invalid-text state changes private
in-memory class/observation layouts only. Rendering and MorphicTests, including
their owner/consumer translation units, were rebuilt on all five configurations.
The standalone worker fixture does not include `vulkan_instance.hpp` or these
layouts; its accepted binary/evidence is reused. The module-local message remains
version 1 with its size/version rejection guards unchanged. No Host ABI, persisted
schema, compatibility path, stored artifact conversion or new contract marker was
introduced. Ownership, grant settlement and retirement code is unchanged by B1.

### B1-specific validation

The `native-text` case rejects eleven malformed candidates: unterminated/empty/
modified-UTF-8 layer names; unterminated/surrogate descriptions; unterminated/empty/
out-of-range global extension names; unterminated/truncated layer extension names;
and an unterminated loader path. Every rejection checks candidate unload, no active
instance destruction, unchanged generation/configuration and successful native
query through the same held grant. It then accepts final-byte terminators and
multibyte UTF-8, ignores unspecified bytes after the first terminator, and settles
the grant through normal owner-marker/output-pressure cleanup: one instance
destroyed, thirteen loader references unloaded, no live instance left.
The bootstrap regression additionally checks malformed callback text and explicit
incomplete-diagnostics outcome alongside the earlier configuration/lifecycle cases.

| Final build | Native-text assertions | Bootstrap assertions | MorphicTests SHA-256 |
| --- | ---: | --- | --- |
| x64-Debug | 192 | 327 | `722f868412ff6b59c49453f081d573172860838d4589a1426a5f068369b2169a` |
| x64-Release | 192 | Reused prior evidence | `7033b2e5b8791b7f0d4e7580fb95e10d82186d86f6f6852369668be68009dc86` |
| Win32-Debug | 192 | Reused prior evidence | `9f8ac385fccaff2b12a1ddf06fbad7c93869203532cf03edf0e530cf48a2297f` |
| gcc | 192 | Reused prior evidence | `47431bb521b03b1217eca4c63c81c48e2db157ed059443c071558589ab933230` |
| clang | 192 | 327 | `1c3eaa544da99ffda322192c7b70ad7d7943f1ac08d4102f169e7435f00411c4` |

All listed controlled runs exited 0 with zero failed assertions and no 30-second
watchdog timeout. The Windows results are the recovered successful B1 runs.
Their executable hashes/timestamps were captured at recovery and rechecked at
freeze; their direct controlled command records did not hash the executable at
launch. Native wrappers do record run-time binary hashes, independently matched.
The two Linux builds were refreshed because the original B1 builds preceded the
final Windows-only compiler correction in `vulkan_loader.cpp`; only the affected
Rendering/Tests targets and focused checks were repeated, under `b1/recovery/`.
Both final Linux builds and all six recovered Windows target builds exited 0.
No full historical matrix was repeated. Current `dumpbin`/`readelf` checks found
no Vulkan link dependency in the five Rendering binaries.

| B1 native validation-off case | Engine exit | Ordered log SHA-256 |
| --- | ---: | --- |
| x64-Debug-presentation-off | 0 | `043cd7969e4dae9c2e4ae08f09f14599f19dded404feac7c5b351fd6aa362aaa` |
| gcc-core-off | 0 | `d086a9eafb4ba13a9318d1af61ece9d215bf7d722aa47d8af458e13f72012d82` |

These two runs made the protected count-only call and completed pair preparation,
instance/library retirement and both joins; neither is validation-enabled evidence.
The prior GCC B1 run is retained with its original binary under
`b1/recovery/before-refresh/`. Historical accepted lifecycle, owner/grant/loss/join,
worker regression, acquisition and source-extraction evidence remains scoped to
its recorded binaries and is reused where the correction does not affect it.

The existing focused Clang AddressSanitizer run passed all 192 native-text
assertions. Recovery verified actual ASan symbols in `vulkan_instance.cpp`,
`vulkan_loader.cpp`, `bootstrap_cases.cpp`, `lifetime.cpp` and Foundation's
`utf8_string.cpp` objects, their substitution in the recorded link, and the single
linked Foundation validator definition. The same executable also passed all 327
bootstrap assertions during recovery. No ASan error was reported in either
successful run. This is five instrumented translation units linked with otherwise
ordinary objects/libraries, not whole-engine sanitizer coverage; leak detection
was disabled (`halt_on_error=1:detect_leaks=0`). ASan alone does not establish
subobject bounds: the explicit per-array checks and rejection assertions provide
that part of the evidence. Full commands, object/executable identities and scope
are in `b1/asan/commands.json` and `b1/recovery/asan-coverage.json`.

The first extra ASan bootstrap attempt exited 1 with two shader setup failures
because its standalone directory lacked the already-pinned DXC library. Its
325-pass/2-fail log is preserved. Copying the same executable and existing DXC
library into an isolated evidence runtime produced the 327-pass result; no
environment installation or source change was involved. The earlier Windows
compile failure is also retained as `b1/initial-windows-compile.log`. Recovery
found 17 top-level B1 execution JSON records, all exit 0/non-timeout, rather than
the 19 described in the recovery handoff. The shell-policy refusal of the first
line-ending invocation and sandbox refusal of Git submodule traversal are also
preserved; the guard passed in the task's existing PowerShell runtime and the
parent-checkout whitespace check passed without submodule traversal. Failed
attempts are never counted as passes or omitted from the package.

### Frozen package and provenance

The boundary remains the same 38 source inputs plus this implementation record.
Current manifests are under `build/vulkan-stage1a2/b1/`; the original root
manifests and historical logs were not overwritten. The old source manifest,
record and 33 binary identities were reverified against the saved original files
and unchanged binaries. All 475 original evidence entries still match. Archived
source/binaries under `b1/previous/` are historical review evidence, not maintained
runtime/data compatibility artifacts or current build outputs.

| Current manifest | Entries | SHA-256 |
| --- | ---: | --- |
| `b1/source-inputs.sha256` | 38 | `46ebb027e13eab75b9aa0762f90b3d492c64c14f08040f8dcc79d5b1f78a64e3` |
| `b1/qualification-binaries.sha256` | 36 | `e868c6f96ca33c0ff5a47da11fdefa1b6083af4398eee333cb7cf2ea181f59fd` |
| `b1/qualification-evidence.sha256` | 770 | `266091a1c3224b48a55c4800ea1c24a088103d9c9cef93d776dc48b487b832ef` |

Source and binary manifest paths are relative to the repository; evidence paths
are relative to `build/vulkan-stage1a2/`. The binary manifest contains the original
33 current build outputs, the focused ASan executable, its exact copy and the
existing DXC dependency used for the additional run. The evidence manifest covers
the preserved original evidence and all B1 logs/command records/scripts, archived
inputs/binaries, sanitizer objects and recovery checks. It excludes itself, this
current record and `b1/package.json` to avoid self-reference. The latter records
the final record digest and all three manifest identities for independent review.
`b1/qualification-results.json` collects the final cases and exact native hashes;
`b1/recovery/inspection.json` preserves the recovery-time source/binary timestamps
and original-command audit. The line-ending guard and exact-input newline/header
checks passed. No new implementation acceptance is claimed by this freeze.

## Original qualification results (pre-B1)

The original package below was frozen before B1; its binaries and full matrices
are historical evidence. The B1 section above defines the current package. Three
native validation qualifications remain unmet on this machine.
Ritchie authorised returning this package to the Rendering/Vulkan design chat.
No implementation acceptance, commit or push has taken place.

| Build | Build exit | Controlled processes passed | Assertions passed | MorphicTests SHA-256 |
| --- | ---: | ---: | ---: | --- |
| x64-Debug | 0 | 13 | 1069 | 0a6c73941efbff7adf84833f227db599171357485451345cf39f39e61153ac1f |
| x64-Release | 0 | 13 | 1069 | f6592adb66d37dfdab2c4e8caa124d8040b861dd4beeebdf98bef4bd8e28aeb7 |
| Win32-Debug | 0 | 13 | 1069 | 04662215360d7b3a27f60d4e1d0882d5bc7f07714342f51f1348f4a46c77bff4 |
| gcc | 0 | 13 | 1069 | 7d293ced7916a43463a465271f1e09ad859857079c41d19fa79b24ea62359fbf |
| clang | 0 | 13 | 1069 | 9c94ee26c9e02b4ae38fecf209f7f0ffae4ddd4470529358f415fa1a1b1101fe |

All controlled children exited 0 inside their 30-second watchdog. The case
counts for the x64 Debug executable were bootstrap 308, grant-lost 44, held-cancel 85, held-loss 50, held-prepare 59, held-transition 85, late-grant 57, owner-marker-first 59, prep-marker-first 58, retry 73, return-busy 58, return-lost 47, terminal-peer 86.
The separate worker regression passed 1,305 assertions in its 20-second
watchdog. Its executable identity is in `final-worker-regression-identity.json`.
The three standalone Rendering worker fixture rebuilds exited 0. Windows
`dumpbin /dependents` and Linux `readelf -d` found no Vulkan dependency in
any of the five builds of MorphicRendering. Eleven CMake source-extraction tests
passed. The repository line-ending guard passed.

| Native case | Engine exit | Qualification | Ordered log SHA-256 |
| --- | ---: | --- | --- |
| x64-Debug-core-off | 0 | Pass | 297f3cc00a9be4ae29e00aa51708edf60215627835850e2dfafe57bbc976ea26 |
| x64-Debug-presentation-off | 0 | Pass | 5dd31846ae14df13c50793127adb0bc8df89c1f4eaff775f698497bd2d199021 |
| x64-Debug-core-required | 1 | Unmet, validation layer missing | 0431a48f8c03bc659787142040df3e7709801a38a790c2045147c26283a1d5f2 |
| x64-Debug-presentation-required | 1 | Unmet, validation layer missing | 603f44963c38f215e1e72c094c7ab2625a178fb064323a0323beade02a8f7507 |
| x64-Debug-core-synchronisation | 1 | Unmet, validation layer missing | ef3acea737c92719a97175c230987036407ceb1359413bbc06a1dbdd8a709864 |
| x64-Release-core-off | 0 | Pass | a42048e830875a636e7757f56785967e0159243e4228cb1b0a843798b918c5e8 |
| Win32-Debug-core-off | 0 | Pass | 320daf2ee2936e07509012433415ef6d758f78533def0ab7d76bb541e4f66cf5 |
| gcc-core-off | 0 | Pass | 28f9ad931f7c095a028be53bff029614f58a39a7c6081b02fe32f7fd4f7530d4 |

The Win32 Debug process resolved `C:\WINDOWS\SYSTEM32\vulkan-1.dll`. The installed
32-bit loader has PE machine 0x014c and SHA-256
`262a48cc6b2474b9630c4b41535af6f57c57e3ebd6a91273f645b939b5c786d3`.
The Win32 executable and Rendering DLL are also 0x014c. The x64 binaries
and system loader are 0x8664. The Win32 run observed loader API 1.4.341 and
created the requested 1.3.0 instance. A separate 32-bit process hashed the
reported System32 path and reproduced the SysWOW64 file digest. The supplemental x64 Debug ordinary
Host run exited 0, with zero Rendering loader attempts and both worker joins.
The controlled shader case compiled a real DXC pixel shader with zero fake
loader opens and checked OS loader residency before and after.

`qualification-binaries.sha256` records the 33 engine, module, test and
fixture binary identities across the five builds. Its SHA-256 is
`4e8639e8f6fb4b21187fe1dc7bd3cbbe6eded580e58a3063603e51cfe60d16ab`.
`qualification-evidence.sha256` lists all final command records,
console/ordered logs, configuration inputs, suite results, driver identities
and qualification scripts. It contains 475 entries and its SHA-256 is
`8022cf35afbbd35407c20ff9594db2cf671c250a86ba69f8f24c67f90be959e3`. Paths in these two files
are relative to the repository and evidence root respectively. The evidence
root is ignored local build output. Source inputs and the aggregate native
log fingerprints are retained here for verification.

The initial multi-process Windows build stalled starting sandbox worker
nodes. The recorded single-node solution rebuilds completed. An intermediate
GCC development run overlapped a changed test layout and yielded inconsistent
results. Only the subsequently rebuilt and fingerprinted binaries count above.
The final controlled binaries include explicit native load-error text and
missing loader destroy-trampoline cases and use the repository's expanded
guards in the test callbacks. Targeted MorphicTests rebuilds on Windows x64,
GCC and Clang picked up the final test sources. The native host and module
hashes still matched their run records after those rebuilds.

## Checkout and review boundary

Implementation started on shared main at `3233363e0457653ce0645dcc1955d6e8687b53af`.
The adopted handoff and focused design had raw SHA-256 values
`54fa47316a6cc8141251a1481be34cdb4982abc111cfe7ad30c27d7574bd9403` and
`39a08d46e41526ad35e92e8b0014408355aa4e9bc71f4deebf425ed957cd14a7`.
The initial full Git status contained these unrelated coordinator-owned documents.

```text
 M docs/README.md
 M docs/backlog/current_scope_backlog.md
 M docs/backlog/engine_backlog.md
 M docs/backlog/shader_system_stages.md
 M docs/modules/pso_creation_stage1.md
 M docs/modules/shader_compilation_design.md
 M docs/modules/shader_reflection_design.md
?? docs/modules/rendering_host_stage1a1_handoff.md
?? docs/modules/rendering_vulkan_audit_handoff.md
?? docs/modules/rendering_vulkan_stage1.md
?? docs/modules/rendering_workers_stage1a1_handoff.md
```

## Acquisition

The official tag lookup returned commit `2cd90f9d20df57eac214c148f3aed885372ddcfe`.
The archive downloaded from the official codeload endpoint was 2,760,645 bytes.
Its SHA-256 was `e3865307e665f6a4ac4f7bbca7b3ba95e4191c7f8adf9f04b084ef514a2454e9`.
The 52 installed headers and licence files have tree digest
`47ed6461f9e5053df6ff72a2c4a3990576fbb7144e0fad93f553a746ac48909e`.
The digest covers sorted UTF-8 lines of lowercase file SHA-256, two spaces,
relative path and LF. The installed pin manifest is checked separately.

```powershell
git ls-remote https://github.com/KhronosGroup/Vulkan-Headers.git refs/tags/vulkan-sdk-1.4.321.0 'refs/tags/vulkan-sdk-1.4.321.0^{}'
curl.exe -fL --output build/dependencies/Vulkan-Headers-2cd90f9d20df57eac214c148f3aed885372ddcfe.tar.gz https://codeload.github.com/KhronosGroup/Vulkan-Headers/tar.gz/2cd90f9d20df57eac214c148f3aed885372ddcfe
Get-FileHash build/dependencies/Vulkan-Headers-*.gz
python tools/acquire_vulkan_headers.py --offline
python -B tests/vulkan_audit/test_acquisition.py
```

All five commands succeeded. The Python tests cover missing installation,
missing offline archive, corrupt archive, hostile members, offline extraction,
offline verification with the archive removed, and tampered manifests and headers.
Linux also rejected a real filesystem FIFO in an installed tree before opening it.
Four tests passed on Windows and the POSIX-only case was skipped. All five passed on Linux.
The Windows Python executable used was
`C:\Users\ritch\AppData\Local\Python\pythoncore-3.14-64\python.exe`.

## Implementation

Rendering opens the operating-system loader during the first explicit context
operation. The Windows adapter restricts lookup to System32. The Linux adapter
opens the versioned ELF soname with local visibility. The C headers have
`VK_NO_PROTOTYPES`. Global functions are resolved against a null instance and
instance functions against the created instance. A separately obtained core
destroy trampoline permits cleanup if a defective instance dispatch omits
`vkDestroyInstance`. That case returns an entry-point failure. A failed load
or preflight leaves ordinary shader processing available for a later explicit retry.
The loader's direct core exports and the instance lookup rules are documented
by Khronos. [Loader application interface](https://github.com/KhronosGroup/Vulkan-Loader/blob/main/docs/LoaderApplicationInterface.md#vulkan-direct-exports)
and [vkGetInstanceProcAddr](https://docs.vulkan.org/refpages/latest/refpages/source/vkGetInstanceProcAddr.html).

The active context and its immutable configuration, instance access descriptor,
function bindings and extension observations belong to the Rendering worker.
Preflight holds only candidate state and a loader reference. Transition commits
after profile and tooling checks succeed. It bars new grants, waits for the
existing grant, retires the old instance and installs the new generation after
creation succeeds. Cancellation between creation and installation destroys the
unused instance. Each control result carries previous and active generation,
actual configuration, outcome and whether the previous context retired.
A competing peer control can receive a correlated busy result while a local
caller still owns its terminal result.

Validation records use an atomic index into 256 preallocated records. Each
retains severity, type, numeric and named ID and up to 2,048 UTF-8 text bytes.
Destruction-time callbacks still have live backing. After destruction the owner
retains the records and total, error, truncation and drop counts. Controlled
concurrent callbacks delivered 260 overlong error messages, retained 256, and
reported four drops, 260 truncations and an incomplete qualification.

The RenderPrep conversation retains an exact slot, context generation and grant.
The worker checks both endpoints, peer identity and connection token before
dispatch. Normal closing and return remain valid after either RequestsClosed
marker. Loss permanently closes local access. RenderPrep drops its borrowed
view after the last synchronous native call and before acknowledging quiescence.
Rendering can acknowledge local quiescence while still retaining its own exposed
backing. Both workers continue servicing local cleanup during stop. Rendering
settles lost delivery when the matching retired connection reaches the domain
with its identity still intact. Native instances and loader references retire
on the owner thread.

The native selector uses the existing Executive module-test request. On the
protected RenderPrep call it asks only for the physical-device count and discards
it. It obtains no physical-device handles. Host connection, execution and
preparation interfaces keep their committed layouts. The new private POD has
size and version-1 guards and uses the existing structural connection and local
type catalogue. Its new entry is appended to the three affected catalogues.
The only current-layout consumers are the Rendering module, MorphicTests and the
Rendering worker fixture. The module-local messages are transient. There are no
stored data files to convert.

## Evidence conventions

The local evidence root is `build/vulkan-stage1a2/`. Each final build and suite invocation has a
`final-*.json` execution record with argv, working directory, watchdog, elapsed
time and exit, plus a matching console log. The suite's nested `results.json`
records every child invocation and executable identity. Each native run has an
isolated bootstrap config, module inventory, per-thread logs and an `ordered.log`
merged on the engine's event ordinal. Native runs use a 120-second watchdog.
Controlled processes have 30 seconds each. A watchdog expiry is a failed case.

The controlled adapter tests use the production owner, consumer and worker
handlers with a scope-checking Vulkan dispatch table and controllable output
admission. They cover busy output and acknowledgements, held calls, late grants,
unconsumed publication in either direction, both marker orders, stale
identities, failure/retry, and cancellation on either side of transition
commitment. The terminal-peer case additionally uses the real Host direct FIFO,
admission, endpoint retirement, thread package and native join. Its native thread
borrows a controlled instance and exits without publishing a return. A gated
thread-local destructor establishes that joining completed before backing
retired. The installed-loader runs exercise both actual engine workers.

## Reproduction

Run in the repository root. Windows used MSBuild 18.11.1 from Visual Studio
18 Community, native-x64-hosted MSVC v143 14.44.35207, Windows SDK
10.0.26100.0 and the installed 64-bit Python listed above at the start of PATH.
The three Windows configuration/platform/output triples are Debug/x64/x64,
Release/x64/x64 and Debug/x86/Win32. `$configuration`, `$platform` and
`$architecture` below select those three values. The fixture project uses the
output architecture name as its project platform.

```powershell
$msbuild = 'C:\Program Files\Microsoft Visual Studio\18\Community\MSBuild\Current\Bin\MSBuild.exe'
$out = "build/bin/$architecture/$configuration"
$prefix = "build/vulkan-stage1a2/final-$architecture-$configuration"
& $msbuild MorphicEngine.sln /t:Rebuild "/p:Platform=$platform" /m:1 "/p:Configuration=$configuration" /p:PreferredToolArchitecture=x64 /v:minimal
& $msbuild visual_studio/MorphicRenderingWorkersFixture.vcxproj /t:Rebuild "/p:Platform=$architecture" '/p:SolutionDir=D:\TheMorphicEngine\' /p:BuildProjectReferences=false /m:1 "/p:Configuration=$configuration" /p:PreferredToolArchitecture=x64 /v:minimal
dumpbin /dependents "$out/MorphicRendering.dll"
python tests/vulkan_audit/run_tests.py --binary "$out/MorphicTests.exe" --suite bootstrap-controlled --output-directory "$prefix-controlled"
python tests/vulkan_audit/run_tests.py --host "$out/MorphicEngine.exe" --suite bootstrap-native --profile core --validation off --workers 1 --output-directory "$prefix-core-off"
```

The Windows x64 Debug native cases also select Presentation/off/W2,
Core/required/W1, Presentation/required/W2 and Core/synchronisation/W1 using
the same command and distinct output directories. The affected prior worker
regression uses `python tests/rendering_workers/run_tests.py --binary
build/bin/x64/Debug/MorphicTests.exe --output-directory
build/vulkan-stage1a2/final-x64-Debug-workers`.

Linux used Ubuntu on WSL2, CMake 3.28.3 and Ninja. The existing Debug build
trees select GCC 13.3.0 (`build/linux-identity`) and Clang 18.1.3
(`build/linux-bundle-clang-debug`). Both configurations re-extracted the
Visual Studio source lists, verified the shared header tree and rebuilt affected
code. For `b` equal to the selected build directory and `cc` equal to
`gcc` or `clang`, the qualification commands were

```sh
cmake -S . -B "$b"
cmake --build "$b" --target MorphicTests MorphicHost --parallel 6
readelf -d "$b/bin/MorphicRendering.so"
python3 tests/vulkan_audit/run_tests.py --suite bootstrap-controlled --binary "$b/bin/MorphicTests" --output-directory "build/vulkan-stage1a2/final-$cc-controlled"
python3 tests/audio/run_headless.py python3 tests/vulkan_audit/run_tests.py --suite bootstrap-native --host build/linux-identity/bin/MorphicEngine --profile core --validation off --workers 1 --output-directory build/vulkan-stage1a2/final-gcc-core-off
```

The Linux native run used the repository's private no-device PulseAudio fixture
for unrelated Audio startup. All three Windows build configurations use the same
header tree as Linux. The acquisition tests use separate temporary directories.

## Installed-loader observations

Windows 11 Pro for Workstations build 26300 reported an NVIDIA GeForce RTX
4080 SUPER with driver 32.0.16.1088 and a Meta Virtual Monitor with driver
11.1.45.729. These identifiers came from Windows display administration.
The native test acquired an instance and called the count-only function through
the grant without selecting a device. The observed x64 system loader was
`C:\WINDOWS\SYSTEM32\vulkan-1.dll`, file version 1.4.341.0, SHA-256
`236ba2bb71d0254a669ec85e67ae7814dc074fc04c90300b035617e7aa17d0e9`.
It advertised API 1.4.341. The application ceiling, requested API and API on
the successfully created instances were 1.3.0. Core enabled zero instance
extensions. Windows Presentation enabled the following five

```text
VK_KHR_surface
VK_KHR_win32_surface
VK_KHR_get_surface_capabilities2
VK_KHR_surface_maintenance1
VK_EXT_surface_maintenance1
```

The x64 loader advertised 20 global instance extensions. The native logs
record each extension and revision and each layer's spec and implementation
version. The advertised layers were NV_optimus, NV_present, RENDERDOC_Capture,
EOS_Overlay, OBS_HOOK, VALVE_steam_overlay and VALVE_steam_fossilize (all
`VK_LAYER_` names). The installed environment supplied no
`VK_LAYER_KHRONOS_validation`. Core/W1 and Presentation/W2 required-validation
attempts, and Core/W1 synchronisation-required, exited 1 after preflight reported
the missing layer. The host joined its workers. These are **unmet native
qualifications**. Ritchie requested using the installed environment. Native
validation-layer version and enabled settings are unavailable. Validation-off
runs explicitly selected no layer, debug extension or synchronisation setting.
Controlled tests independently exercised required validation, layer-provided
debug utils and layer settings, and the exact boolean `validate_sync=true`.

Linux Core used `/lib/x86_64-linux-gnu/libvulkan.so.1`, resolving to
`/usr/lib/x86_64-linux-gnu/libvulkan.so.1.3.275`, SHA-256
`e833b010f814b72c6aca0300c8b5f19b6106ffa06c24ddc95a293970c7d6058e`.
It advertised API 1.3.275 and created the requested 1.3.0 instance. Its
24 global extensions and three layers (MESA_device_select, INTEL_nullhw,
MESA_overlay) are recorded with revisions in the ordered log. Core/off enabled
zero extensions and zero explicit layers. The installed Mesa Vulkan driver
package was 25.2.8-0ubuntu0.24.04.2. Linux Presentation returned
`unsupported_backend` in the controlled suite.

## Ordered lifetime evidence

On Linux GCC Core/off the native log recorded owner thread 1389 and RenderPrep
thread 1388. Events 151 and 157 created the instance and published generation
1/grant 1 on token 1. Events 163, 164 and 167 completed the protected call,
published its return and consumed it. The owner unloaded the library at 174.
Both preparation results arrived at 911ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã¢â‚¬Å“912, before either stop at 915 and
917. Both worker instances reported zero outstanding obligations and Host
joined endpoints 5 and 4 at 928 and 930. Windows x64 Debug Core/off recorded
the protected call return at 163, owner consumption at 166, instance destruction
on owner 17304 at 170, both preparation outcomes at 918ÃƒÆ’Ã†â€™Ãƒâ€šÃ‚Â¢ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â€šÂ¬Ã…Â¡Ãƒâ€šÃ‚Â¬ÃƒÆ’Ã‚Â¢ÃƒÂ¢Ã¢â‚¬Å¡Ã‚Â¬Ãƒâ€¦Ã¢â‚¬Å“919 and joins at 935
and 937. The wrapper checks both markers per endpoint, grant identity and
owner-thread equality against each process's own event stream.

In the controlled held-loss case token 71 remained backed while the owner's
first acknowledgement was busy and after its retry succeeded. The held call
then returned with one live instance. RenderPrep barred reuse, dropped the view
and retried its own busy acknowledgement. A stale retirement failed. The exact
retirement produced one owner destruction and one unload. The real Host
terminal-peer case recorded endpoint 901 borrowing generation 1/grant 1 on
token 1, owner 902 closing with the grant live, and the native join completing
before the owner consumed retirement and performed its sole destroy and unload.

## Exact implementation inputs

The following 38 files, plus this implementation record, are the review and
eventual commit boundary. Resolve all other tracked build inputs from the base
commit above and its pinned submodules. Hash each listed file as raw bytes.
The SHA-256 of the manifest below, including the final LF, is
`46ebb027e13eab75b9aa0762f90b3d492c64c14f08040f8dcc79d5b1f78a64e3`.
The local copy is `build/vulkan-stage1a2/b1/source-inputs.sha256`. This record is
outside its own digest.

```text
3a91a3d1e46cd41bddeb965cdc392a776657ac5cead3cb8356602618422cb60c  .github/workflows/linux-ci.yml
a84a9dd953a304e91a7b9d62d3909fc872cfd6b841c943f856bfa1714770831e  .github/workflows/windows-ci.yml
12bace1be51c6f4e1f1d670290b1e5a269288e8bfca775de9a0ff3700dd17a90  CMakeLists.txt
e9842d5343b9a2396eaf38c81f9755f211b1905b14dbf0e3ae5b9d9fc09a9aa2  THIRD_PARTY_LICENSES.md
41970cbccc13c96f049d0333ebae07b58424f1ffe19122ce2c4e27ad17863422  docs/project/building_and_testing.md
2a287fd0d790b57e67dfcb5ccf819e0ff7a745f50e600ef415de3db45cd908ce  external/vulkan-sdk.lock.json
9d9ee9aa35fad2a49c0c429575997a6923b04d970021a215957f4c0fb2e5a885  policy/morphic_policy.cfg
0d4523c78bf2ba395bfe6c83c141ed2c31292d5966a8e5028d17311fe2540b95  rendering/module/types/local_type_ids.def
885f57715d879938a89a90ea229640904d1c5d539ed0a27401826bd895638ac2  rendering/module/types/local_types.hpp
da5899027ef9f89406eb52654a84d28fa8bd502fab322a5bea634c8f885f34c0  rendering/runtime/render_worker.hpp
4121185da9cb530510803d3b89b012b8e10b3d213456d6c0280cb3b97815e0c3  rendering/runtime/rendering_execution.cpp
93814039a4f08f125d36742b6a9a49a71318523df9a1fa6fc1abf22c225e9163  rendering/runtime/vulkan_instance.cpp
4bfc419974f977801424764ae45d3ec70af2fcfdecdd4a82f635ccbe73473279  rendering/runtime/vulkan_instance.hpp
8910915e0dbc6fbda3837ba62b3849d9094535f79ad6ef02bc427371491e0cb2  rendering/runtime/vulkan_loader.cpp
03aee7cd39f204342e974c3330d9c7054a95fede33189a4be61e6fa8dccf09b3  rendering/runtime/vulkan_messages.hpp
b9599505e2ff36d914b69375e378e101a30ae683ab0f5a3115e44262885f0a8b  rendering/runtime/vulkan_owner.cpp
7b09f59f7c75d7028f77ef94d87c287ce49ea5c5e0ac2738cf1333be0e831f4e  rendering/runtime/vulkan_peer.hpp
5365e740e4bd1a74bc6b722f03c9174e27137f35f7b266d7236c944c2d615848  rendering/runtime/vulkan_prep.cpp
68d6036c8caab6cd1e694dc3be88a8f4f30b45fd8815f9bc9cc86a26a03aba61  rendering/runtime/worker_link.hpp
799a56be77540cbbdb45db84e3be5aedb61e7ac4ed6d97d9836aafcb1e9231a6  tests/environment/local_type_ids.def
8dde73b093b1afe9e0248961d82774eca63fbafc0fd74ca748cfffd949d844e0  tests/main/MorphicTests.cpp
8e242b936e76a00d0fd06f571b721ffc648c5d4ac62e5fb08a3f2c75454066c6  tests/main/run_tests.cpp
245ef4855c8821622a26760e33939620e9e37643b6470fb58c9394a4ba897216  tests/rendering_workers/local_type_ids.def
4164a5cf5babc9f632ddf9cc8c8abd046a12b5cf7576be2cf564e0b1fc85e968  tests/rendering_workers/peer_operations.hpp
0572ad876650d12b2db72b37461859b485153011fce6324bcb9020b47ab6194f  tests/test_suites/ConnectionRetention_test_cases.cpp
3240086751457fc571197ddf82a40d0bbaeb5db5d8339e5e818d79cb335a8512  tests/vulkan_audit/bootstrap_cases.cpp
f94355d21cdee4a74b9fcdc36f830d09a42159d3d0ca69d48db9e2991677040e  tests/vulkan_audit/controlled.hpp
29c11469dfd49b8a86854a695b401b9ec7908c666ab2ea07b8f9190d5687466d  tests/vulkan_audit/lifetime.cpp
efb7e968c658cb81512e9a5e6918a87d8de017b699c9e7832079c688a3aed685  tests/vulkan_audit/run_tests.py
5b3e973310fe5c3485a2a4b87ebe47e92eaf5a0e00463d22b1136e51f22d54ca  tests/vulkan_audit/terminal_grant.hpp
e152e9209b9c0ea46b1813a277b3776bb583c7fd89297effd9ac28ef57028595  tests/vulkan_audit/test_acquisition.py
0174fd2bec03f59d329dfdb6068ebcaf355692bdfa4c50f5681d7b4680c8bf78  tools/acquire_vulkan_headers.py
6e829d02c98ed6cc91b0b68ec801492162eaa0d67a35361009ca34639f0d6f28  tools/cmake_sources.py
578c7964f27c9bd5c0ecc339481e81ee09ef8b7481bee82133801871c0c0e788  visual_studio/MorphicRendering.vcxproj
44b6043f303d5715397dba7c8429acd97b6243df1dc70dd638f67d3d317205a4  visual_studio/MorphicRendering.vcxproj.filters
cb94792923cb88a944cdad426b06e46091992ecd049ade9533d93ce48d2d8437  visual_studio/MorphicTests.vcxproj
da242420221828ad90018b318c492deac2d69d113c9d4a4f23e6039df24cf0fb  visual_studio/MorphicTests.vcxproj.filters
61ecf5eeb1fd24436f7b0aef0ef7bf05e12c26be446db3000e2ddc59eac51d25  visual_studio/MorphicVulkanHeaders.targets
```
