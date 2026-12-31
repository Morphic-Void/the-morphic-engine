Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
License: MIT (see LICENSE file in repository root)

File:    ai_mcp_investigation.md
Authors: Ritchie Brannan / OpenAI Codex
Date:    31 Dec 26

# Local MCP for portable development

**Initial investigation.** The [AI module design](ai_module_design.md)
favours investigating an in-process communication plug-in. No listener
or client connection has been tested. This investigation leaves the
implementation, public source release and game distribution open.

## What portability buys us

Codex can address a loopback URL without knowing the location of the
engine executable. Moving a deployment from one drive to another could
leave that URL unchanged. A separate standard I/O server would instead
need a launch command that still resolves after the move. It remains a
useful alternative if isolation or reliable client startup outweighs
the extra executable and local communication between processes.

The installed Windows CLI reported `codex-cli 0.180.0-alpha.5.1`.
`codex mcp add --help` lists both `--url` and `--bearer-token-env-var`.
The [Codex MCP guide](https://learn.chatgpt.com/docs/extend/mcp) also
describes desktop configuration. This establishes a configuration route.
It leaves three practical questions for a demonstration on a new machine.

1. Can the operator configure the client for one demonstration without
   leaving an active connection profile on the machine?
2. If Codex starts while the AI module is absent, what action makes the
   tool appear in an existing conversation after the Executive loads it?
3. Can the same conversation use a fresh activation after unload and
   reload? Record any required refresh, sign-in or restart separately.

## Existing engine constraints

- The [development image](../../development/README.md#build-output-redirect)
  already discovers native modules beside the running executable. The
  current [inventory](../../development/bootstrap/modules.json) has no AI
  entry. Discovery alone does not provide a loadable AI module or a
  communication plug-in contract.
- The [bootstrap](../project/bootstrap_configuration.md) resolves the
  inventory relative to its configuration file, but relative log paths
  depend on the working directory. The development manifest also uses
  relative paths. First try a launcher that sets the deployment root as
  its working directory and prepares writable logs. Check the executable
  path length limits and Windows bootstrap filename encoding. A changed
  drive letter alone is too narrow a relocation test.
- The [Host execution contract](host_pump_foundation.md) confines facade
  calls to the active invocation. An HTTP library's worker callback cannot
  call the Host or retain invocation views. Compare a nonblocking server
  serviced by the module with bounded queues carrying owned requests and
  replies between HTTP workers and the module. Measure idle cost and reply
  latency. Check how servicing resumes when a request arrives.
- During [retirement](asynchronous_module_lifecycle.md), stop admission,
  close the listener, finish or cancel outstanding work and ensure all
  callbacks and workers have exited before releasing their code. A slow
  client must not hold up the Host. Check Host completion independently
  of any error seen by Codex.

## Smallest useful communication test

Use a single tool that echoes a caller-supplied value through the active
module. Include a fresh activation identifier in the reply to distinguish
instances and stale results. Keep protocol handling inside the plug-in.
First establish which protocol revision the target client actually uses.

Both the [November 2025 transport](https://modelcontextprotocol.io/specification/2025-11-25/basic/transports)
and the [July 2026 transport](https://modelcontextprotocol.io/specification/2026-07-28/basic/transports/streamable-http)
allow a single JSON reply to a request. Start there. Streaming progress
and event subscriptions add nothing to the echo test. The revisions
differ on request metadata, sessions and standalone event streams.
Record the client's discovery or initialisation sequence and required
headers before selecting a library or committing to protocol support.

For a controlled trial, bind only to IPv4 loopback and use a configurable
port with a single MCP path. Validate Origin and reject invalid origins.
Require authentication even locally. Investigate a short-lived secret
supplied separately to the intended client and engine, independent of
OpenAI credentials and proxy delegation. Do not log secrets or persist
them on the drive. Confirm the intended instance before sending private
data. A fixed port alone cannot identify it. Fail visibly on a port
collision and test a second instance on a separately selected port.

## Evidence needed before choosing the plug-in

| Trial | Evidence to collect |
| --- | --- |
| Clean machine and relocated drive | Required client and native dependencies, configuration steps, writable paths and files left behind. Repeat from an unrelated working directory. |
| Both startup orders | Tool discovery, echo value, activation identity and any manual recovery needed in the desktop conversation. |
| Unload while idle and during a slow request | Host completes retirement, port is released, callbacks cease and a new activation receives no old replies. |
| Rejected connections | Invalid origin, absent or incorrect secret and wrong instance cannot invoke the tool. Check diagnostics for private data. |
| Packaging | Compare native HTTP and JSON dependencies for Windows and Linux, licensing, binary size, worker ownership, bounded input and cancellation. |

The first decision is whether the desktop client can recover when the
endpoint comes and goes. If that requires abandoning the conversation,
compare a separate server that stays available while the module is absent
before committing to an in-process implementation.
