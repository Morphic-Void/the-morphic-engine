Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
License: MIT (see LICENSE file in repository root)

File:   ai_mcp_stage0.md
Author: OpenAI Codex
Date:   31 Dec 26

# Stage 0 — local MCP client trials

**Desktop recovery remains unverified.** The Windows desktop package's
`codex-cli 0.180.0-alpha.5.1` recovered in one isolated App Server thread.
Keep Streamable HTTP as the candidate pending the [milestone](ai_module_first_milestone.md)
desktop check. The running conversation had no registered trial tool or
in-session registration control available to the harness. We left the
user's app, settings, sign-in and sessions alone.

## Setup and observed traffic

Run the bundled `codex app-server --stdio` in a disposable working directory
with a fresh `CODEX_HOME`, file credential stores and isolated logs. App
Server stdio carried test control only. Configure a named MCP server with
`url = "http://127.0.0.1:<port>/mcp"`, `bearer_token_env_var = "TRIAL_MCP_KEY"`,
`startup_timeout_sec = 4` and `tool_timeout_sec = 5`. Use a free port and
retain it across listener replacements. The Node 22 harness kept a random
per-run secret in memory and passed it to the child via its environment.
Only the variable name went in configuration. No account or model was used.

The disposable endpoint checked the exact Host, rejected requests carrying
Origin and required bearer authentication on every request. It exposed only
`morphic_echo` for bounded synthetic labels and added a fresh public marker
per bind. These checks do not authenticate the listener to the client.

- `codex-mcp-client` offered `2025-06-18` in `initialize`. We selected
  `2025-11-25` in the endpoint-first RPC run and `2025-06-18` in the
  client-first and scripted runs. Both worked. These runs do not isolate
  a version effect.
- Observed HTTP/1.1 POST with Host, Authorization, JSON Content-Type and
  Accept listing `text/event-stream` and `application/json`. No Origin,
  session ID header or GET. `MCP-Protocol-Version` appeared after
  initialization and matched the server selection. Single JSON replies
  and empty 202 for `notifications/initialized` sufficed. See the
  [June transport](https://modelcontextprotocol.io/specification/2025-06-18/basic/transports).
- Initialization and that notification preceded `tools/list`. Explicit
  `mcpServerStatus/list` with server name and thread ID also prompted
  `resources/list` and `resources/templates/list`. Method-not-found replies
  left echo usable. Treat call metadata as private. It included thread
  and session identifiers and turn metadata alongside progress information.

## Recovery evidence

Direct `mcpServer/tool/call` probes used the same thread ID within each run.
Resuming these IDs after restarting App Server reported **zero turns**.

| Probe | Result |
| --- | --- |
| Endpoint first | Discovery and echo succeeded. With the listener closed the tool remained listed even after a failed call. After rebind the next call reached the new marker without initialization. |
| Client first | Startup timed out. Five seconds after opening the listener there had been no initialization. Calls and listing still failed to recover the tool. `config/mcpServer/reload` followed by ready status restored it in place. Subsequent loss and return worked as above. |
| Client restart | `thread/resume` with the same ID and secret rediscovered the live endpoint. Omitting the environment variable on a separate restart failed client startup for that server before any HTTP request. This did not test an HTTP 401. |

We also sent `turn/start` to App Server. A separate authenticated loopback
fixture answered its Responses API requests with scripted tool selections.
Codex performed the MCP calls and passed the results back to the fixture.
With `approvalPolicy = "never"` the calls initially failed for lack of
approval. We added this [per-tool setting](https://learn.chatgpt.com/docs/config-file/config-reference)
only in the disposable profile.

```toml
[mcp_servers.morphic_trial.tools.morphic_echo]
approval_mode = "approve"
```

| Turn in one thread | Observed tool inventory or recorded function output |
| --- | --- |
| 1–2, offline then listening | Echo absent both times. Starting a turn did not refresh discovery. |
| 3, after explicit MCP reload | Echo present, `trial-2@27cc9712`. |
| 4, listener stopped | Echo still offered, request failed to send. |
| 5, same address rebound | `trial-4@6cc1be44` via direct `tools/call` without a new handshake. |
| 6, App Server restarted | Same ID, five previous turns recovered, fresh handshake and `trial-5@6cc1be44`. |

The Codex-launched **stdio bridge** listed echo with its target absent and
returned a tool error while offline. It forwarded calls to the protected
test endpoint on both activations without refresh and worked after client
restart. This was an RPC-only comparison. Windows denied sandboxed child
launch, so the isolated bridge trial ran outside that sandbox. It avoids
cold discovery failure at the cost of a persistent process, a resolvable
launch path and separate instance selection, authentication and IPC.

## Cleanup and remaining desktop check

Close App Server input, wait for client and bridge exit, stop the listeners
and discard the temporary environment and profiles. Checks of client output
and temporary run files found no literal trial secret. We removed the
temporary profiles and harness and verified no trial process or listener
remained. Keep the bearer off portable media and rotate it on suspected
misdirection.

The remaining check requires an isolated **desktop** profile and may need
interactive sign-in. Provision the temporary variable before launch and
confirm the intended listener. Test both startup orders, a turn after late
arrival, actual refresh controls and approval prompts, then loss and rebind
in the same chat. Verify fresh markers
and resume after a desktop restart. Record any sign-in, profile residue and
cleanup. App Server reload does not establish a desktop action or prove
login continuity. No engine lifecycle or native integration was exercised.
