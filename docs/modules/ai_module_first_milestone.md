Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
License: MIT (see LICENSE file in repository root)

File:    ai_module_first_milestone.md
Authors: Ritchie Brannan / OpenAI Codex
Date:    31 Dec 26

# AI module first milestone — design and staged implementation plan

**Status.** Ritchie approved the design on 31 Dec 26. The coordinator endorsed
the architecture and stages 0–7. The implementation baseline is `5df1463a`.
Implementation and live trials require separate authorisation.

Read alongside the [wider AI design](ai_module_design.md) and the
[local MCP investigation](ai_mcp_investigation.md). This plan settles the
first milestone's execution model and responsibilities. Client behaviour and
the choice of transport still require experiments.

## What the demonstration must prove

Start Morphic with AI installed but unloaded. Have the Executive load it on
demand. From an existing Codex conversation, send a synthetic value through
a real MCP tool and receive the AI module's reply. Have the Executive unload
that activation, demonstrate continued engine use, reload AI and repeat the
exchange in the same conversation. Prove unload independently of what the
client reports.

Build for our own development needs first. A portable private demonstration
does not decide which components we publish in Morphic or distribute with
the game. Assess each separately for utility, marginal delivery cost,
maintenance and the distribution considerations in the wider design.

## Agreed architecture

| Owner | First-milestone responsibility |
| --- | --- |
| Host | Bind and retire modules, run the standard coordinator, manage the service thread and establish direct connections. |
| Framework | Define AI identities and a small cross-module status contract. |
| Executive | Decide when to activate or retire AI and how to respond to its status. |
| Executive support library | Share asynchronous module management and AI status handling across Executives. |
| AI service thread | Own AI state, execute operations, answer status queries and control communication lifetime. |
| Communication plug-in | Handle external authentication, HTTP and MCP, translating requests and replies at the AI boundary. |

### Host and Framework

**No Host source changes are anticipated.** The [Host registry](../../host/system/system_id_definitions.cpp)
uses the Framework catalogue. [Inventory resolution](../../host/module/module_inventory.cpp),
[module transitions](../../host/module/module_service.cpp), the
[standard coordinator](../../host/runtime/execution/module_preamble_lifecycle.cpp),
[serviced execution](../../host/runtime/execution/module_preamble.cpp),
[direct connections](../../host/runtime/execution/direct_connections.cpp) and
[worker-side unbinding](../../host/runtime/workers/host_worker_thread.cpp)
already cover the required mechanisms. Revisit this conclusion only if an
experiment exposes a specific gap.

Add the AI module and mount point to [runtime_ids.def](../../framework/system/runtime_ids.def)
and an AI service thread to [thread_ids.def](../../framework/system/thread_ids.def)
outside the contiguous batch-runner range. Register the status request and
reply in [system_type_ids.def](../../framework/system/system_type_ids.def).
Use the existing [execution contract](../../framework/module/module_execution.hpp).
The catalogue change requires rebuilding the Host and consumers together.

### Executive and reusable support

Extend the existing Executive to support a persistent development session
while preserving automated acceptance. Its [current execution](../../executive/runtime/executive_execution.cpp)
expects particular messages during each acceptance phase and eventually
stops. Route optional AI replies separately so an unavailable AI module or
a status reply cannot inadvertently fail acceptance or request shutdown.

Start a static Executive support library, provisionally `MorphicExecutiveSupport`.
Reuse [request preparation](../../executive/runtime/request_preparation.cpp)
where appropriate. Share transition handling, correlated acknowledgements
and terminal results, current activation identities, direct connection setup
and status queries. The library runs in the calling Executive's execution
context. The Executive retains policy. Different Executives can link the
library without sharing a base class.

Let the library grow with internal requirements. Much of the forthcoming
command-line processor may belong here. Use it for operator control when
available. Otherwise use a small development control for load, status and
unload. Avoid building a second command processor for the proof.

### Initial activation and Executive replacement

Keep [Host bootstrap](../project/bootstrap_configuration.md) unchanged.
Add the AI implementation and role default to a private inventory following
the [development inventory](../../development/bootstrap/modules.json).
Installation makes AI selectable. The Executive decides whether to use it.

Read Executive configuration once per Executive start using the existing
[configuration root](../../development/root-manifest.json) and asset loading
facilities. Validate that path during implementation. The filename
`config:/executive.json` and property name below are illustrative.

```json
{
    "loadAIOnStartup": true
}
```

- True requests `ensure` and accepts a matching existing activation.
- False, a missing setting or a missing file makes no automatic request.
  Diagnose invalid configuration and omit automatic AI activation.
- Keep explicit activation available. Retain the exact instance from
  successful completion for a later unload. An acknowledgement alone
  does not establish readiness.

An incoming Executive leaves an existing AI activation running even when
automatic activation is off. Discover it when needed and establish a fresh
direct connection. Preserve the external conversation across handover.
Future authority and delegation policy remains open.

### AI module and communication

Follow [Audio binding](../../audio/module/binding/audio_binding.cpp). Use the
standard Host coordinator with one dedicated AI service child from the outset.
The child owns both AI state and the communication plug-in. An echo needs no
additional execution context, worker queue or calls to other modules.

Organise the plug-in separately and link it statically into the AI module.
Keep this arrangement indefinitely unless our own needs justify changing it.
Keep protocol details out of AI operations and the Executive library.
No independent plug-in loader, binary plug-in contract or hot exchange is
required.

Prefer a native wait if the selected library exposes network readiness
cleanly. Combine it with the borrowed engine wake and supplied deadline.
The wait callback only waits and returns to normal dispatch. Never drain or
close the engine wake. See [WASAPI](../../audio/runtime/wasapi_output.cpp)
and [PulseAudio](../../audio/runtime/pulse_output.cpp). Distinguish recoverable
communication errors from failures of the engine wait mechanism.

Otherwise use timed nonblocking polling on the same child. About 10 ms is
an initial experiment. The [serviced preamble](../../host/runtime/execution/module_preamble.cpp)
resets the worker's wake deadline after each callback. Keep the next network
poll deadline in the AI service and report the remaining delay on unrelated
callbacks. Advance that deadline only after servicing the network. Request
no periodic polls when communication is down and no work needs them.
Implement one waiting arrangement initially.

Respect invocation budgets. Bound connections, outstanding requests, input,
parsing, work per turn, reply storage and incomplete-request lifetimes.
Signal pending work only when immediate progress is possible. Keep facade
use within authorised invocations and retain only owned data across calls.
Reject dependencies whose workers or callbacks cannot be retired safely.

## Status, failure and retirement

Use a [direct POD connection](direct_pod_connections.md) between the Executive
and the AI service's explicit module and thread address. Follow the existing
[Audio participation pattern](../../audio/runtime/audio_execution.cpp).
Both parties participate and consent. Use registered system payloads and
associate a reply with the current token, correlation and expected module
instance. Handle capacity pressure and connection closure through the
existing protocol. No service advertisement is needed.

Start with one outstanding query per conversation. Return a fixed snapshot
containing the activation identity, communication availability and failure
reason, active external communication, outstanding obligations and the
module's assessment of quiescence. An indication of outstanding work suffices.
Exclude the status query itself from domain activity.

| Communication | Active exchange | Obligations | Quiescent |
| --- | --- | --- | --- |
| Listening | No | No | Yes |
| Listening | Yes | Yes | No |
| Unavailable | No | Yes | No |
| Unavailable | No | No | Yes |

An idle listener does not imply active work. A disconnection alone cannot
establish quiescence. A snapshot never authorises unload. New work can arrive
after a quiescent result and must be accounted for through Host admission
closure and retirement. If the route closes, cancel the query and acknowledge
connection quiescence. Never wait for a final status reply to permit retirement.

| Condition | Response |
| --- | --- |
| Optional implementation unavailable | Report the failed request and continue ordinary development. |
| Genuine internal execution failure | Preserve existing Host failure semantics. |
| Busy port, invalid communication configuration or unusable transport | Release affected resources, report the reason and keep the AI service operational and queryable. |
| No client or normal disconnect | Keep a healthy listener available. Discard an abandoned echo. |
| Invalid origin, authentication, malformed or excessive input | Reject the request within the work limits. |
| Recovery requested | Initially allow explicit Executive unload and reload. Add independent restart only when preserving the activation matters. |

Keep module readiness distinct from listening. A failed execution callback
can [trigger emergency shutdown](../../host/runtime/host_endpoints.cpp).
Report ordinary communication failures through module status. Do not
automatically retry, change ports or switch transports.

On `admission_closed`, stop accepting work, close the listener and cancel
partial exchanges without waiting for slow clients. Settle obligations and
direct conversations, release resources on their owner and report completion
during stopping. Handle closure before startup, direct stop and whole-engine
shutdown. No callbacks or access to module storage may survive retirement.
The [Host lifecycle](asynchronous_module_lifecycle.md) must establish actual
thread retirement, join and native unload before success is claimed.

## Client, security and deployment

Investigate local Streamable HTTP first. Determine the target client's
protocol revision, discovery sequence and required headers before choosing
a library. Start with single JSON replies. Expose one tool, provisionally
`morphic_echo`, taking a bounded synthetic string. The AI module returns
the value and a fresh public activation marker distinguishing reloads and
separate runs. Use the Host instance for lifecycle correlation.

Retain the existing conversation. Prefer automatic discovery, then a
Codex-initiated reconnect, then manual refresh. Record any required restart
or renewed sign-in separately. If recovery is unsatisfactory, compare a
persistent Codex-launched standard I/O bridge before committing to HTTP.
Weigh isolation and discovery against packaging, engine selection, local
IPC and the bridge outliving the module.

- Bind only to IPv4 loopback on a configurable port and single MCP path.
  Check the intended Host and reject invalid Origins. Fail visibly on
  collision. Test deliberate selection of another instance on another port.
- Require a temporary bearer secret supplied separately to client and engine,
  distinct per concurrent engine run. It may survive module reload in that run.
  Keep secrets off the demonstration drive, command line, logs and diagnostics.
  Codex retains account sign-in. No engine-side OpenAI credentials or API calls.
- These safeguards cover only the controlled synthetic echo. A process
  impersonating the server at the configured URL could receive the bearer
  secret. Check local binding and the activation marker for misdirection
  and discard the secret if misdirection is suspected. Neither check authenticates the
  server. Resolve server impersonation before exposing private data.
  A connection grants no delegated authority.

Package the private demonstration using the [development filesystem](../../development/README.md).
First try a launcher setting the deployment working directory and preparing
writable logs. Resolve modules, assets and configuration relative to the
deployment. Check [bootstrap filename handling](../../host/entry/bootstrap_config.cpp),
path limits and writable locations. Aim to avoid installation, registry changes,
permanent services and additional language runtimes. Treat client installation,
sign-in, connection approval and temporary endpoint setup separately.

## Staged implementation and acceptance evidence

| Stage | Work | Evidence needed to proceed |
| --- | --- | --- |
| 0. Client feasibility | Use a disposable stoppable endpoint with the intended authentication. Try client first and endpoint first, removal, return and client restart. | Record protocol, setup, discovery, refresh and cleanup steps. Proceed with in-module HTTP only if the same conversation can recover. Otherwise evaluate the bridge first. |
| 1. Native lifecycle | Add identities, private inventory, module binding and dedicated service child. Use a lifecycle fixture before Executive integration. | Repeated activation, readiness, idle sleep, thread join, worker unload and normal engine shutdown with AI active. |
| 2. Executive control | Add reusable library, persistent mode, configuration and operator control. Preserve acceptance flows. | Exercise true, false, missing and invalid settings, unavailable implementation, on-demand use and replacement with AI already running and automatic activation off. |
| 3. Status | Add registered messages and direct query handling. | Verify offline status, quiescence, cancellation during retirement, fresh connections after replacement and exclusion of stale replies. |
| 4. Communication | Compare native HTTP and JSON dependencies for Windows and Linux, licensing, size, wait support, bounded work, cancellation and thread ownership. Implement one transport and wait strategy. | A lightweight authenticated client receives an echo produced by the AI module. |
| 5. Real Codex exchange | Run the demonstration below. | Retain sanitised client and engine evidence for both activations and the intervening unload. |
| 6. Resilience and performance | Exercise collision, explicit recovery, incorrect or absent secret, invalid Origin, wrong instance, malformed, oversized, slow and abandoned calls. Unload idle and mid-request, shut down under activity and repeat. | Failures remain contained, offline status works, retirement completes without stale activity and measured costs are understood. |
| 7. Portable demonstration | Run on a clean machine and relocate the image. Vary drive, working directory, spaces, non-ASCII names and path length. | Record prerequisites, writable locations, client setup, repeatability and remaining files or profiles. Verify no listener remains. |

### Real Codex demonstration record

1. Show the initial absent AI role and unused endpoint. Have the Executive
   request activation and record the successful terminal result and instance.
2. In an existing conversation, invoke the tool with a fresh test value.
   Compare the returned value and activation marker with module evidence.
   Query status independently through the Executive.
3. Replace the Executive while Codex is connected. Query status through the
   incoming Executive's fresh direct connection and record the changed token
   and unchanged AI instance. Echo a new value in the same conversation
   without reconnecting and verify the original activation marker.
4. Request unload of that exact instance. Correlate successful completion,
   worker unbind, absent role and port release. Record what Codex observes
   when the tool becomes unavailable, including any cached listing.
5. Perform an independent engine operation in the same process. Reload AI,
   reconnect in the same conversation and echo a different value. Verify a
   fresh activation and no replies from the old one.

### Performance and completion checks

Compare AI unloaded, loaded offline, listening idle, repeated echoes and
slow exchanges. Measure idle CPU and wakes, servicing time, echo latency
and throughput, interference with ordinary engine work and retirement time.
Use a lightweight client to separate engine costs from Codex processing.
If polling, verify that sustained status and lifecycle traffic cannot
starve network servicing while admission is open. Start an exchange after
a quiescent snapshot and verify that retirement still settles or cancels it.
Record typical and worst results and useful percentiles. Low idle cost and
local echoes within a few tens of milliseconds are initial expectations.
Set numerical thresholds from measurements. Prioritise engine responsiveness,
then idle overhead, interactive response and finally throughput.

Follow [repository instructions](../../AGENTS.md). Keep explicit contract
checks, finalise affected engine-owned versions at 1 and remove transitional
handling before completion validation. Clean-build the Host, consumers and
affected fixtures together. Regenerate affected maintained data and artifacts
with the rebuilt code. Validate identity, lifecycle, direct communication,
acceptance and integration behaviour on applicable platforms. Repeat passing
matrices only after relevant changes or to resolve a concern.

## Review outcome and remaining scope

Independent design reviews challenged unnecessary infrastructure and checked
retirement safeguards. The dedicated child reuses an established execution
model and avoids migrating endpoint ownership later. Keep one communication
owner, one wait strategy, one bounded status conversation and explicit
recovery. No extra coordinator, status service, retry machinery, configuration
watcher or parallel command processor is planned.

Remaining choices are client recovery and transport placement (stage 0),
library and configuration naming and operator input (stage 2), exact status
layout (stage 3), HTTP dependencies and waiting (stage 4), performance targets
(stage 6) and portable authentication provisioning (stages 0 and 7).

Leave profiling, general queries and editing, Rendering and Audio interaction,
long operations, event retention, independent plug-in exchange, multiple
participants, persistent identity, delegation and revocation, editor chat
and App Server integration to later requirements. Publication and game
distribution remain separate decisions.
