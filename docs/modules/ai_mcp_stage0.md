Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
License: MIT (see LICENSE file in repository root)

File:   ai_mcp_stage0.md
Author: OpenAI Codex
Date:   31 Dec 26

# Stage 0 — local MCP client trials

**A desktop chat that had used echo recovered on the next call after
rebind.** In the chat started offline, the first successful echo came
after a full desktop restart with the endpoint up. The tested refresh
actions failed to make echo available in that chat. Other recovery routes
may exist. Keep Streamable HTTP
as a [milestone](ai_module_first_milestone.md) candidate if this cold-start
recovery is acceptable. No engine lifecycle or native integration was tested.

## Shared endpoint

Both trials configured `morphic_trial` at `http://127.0.0.1:<port>/mcp`
with `startup_timeout_sec = 4` and `tool_timeout_sec = 5`. The Node 22
controller retained the port and a random in-memory bearer across listener
replacements and client restarts within each run. It supplied the bearer
through the client environment. Only the variable name went in configuration.

The disposable endpoint checked the exact Host, rejected requests carrying
Origin and required bearer authentication on every request. It exposed only
`morphic_echo` for bounded synthetic labels and added a fresh public marker
per bind. These checks do not authenticate the listener to the client.

## Signed-in Windows desktop

The user operated `ChatGPT.exe` from OpenAI.Codex 26.1218.14179.0. The
controller set `--user-data-dir` and `CODEX_ELECTRON_USER_DATA_PATH` to
the same new directory, with a fresh `CODEX_HOME`, file credential store
and `bearer_token_env_var = "MORPHIC_STAGE0_BEARER"`. Separate processes,
desktop data and a Codex database were verified while the normal desktop
stayed open. There was no tool approval override. All observed desktop
negotiations used `2025-06-18`.

| Trial | Desktop observation and endpoint evidence |
| --- | --- |
| 1–2, original chat | Echo unavailable with the listener down and again after bind. No traffic reached the endpoint. |
| 3, original chat | Toggling the server off and on in Settings → Plugins → MCPs produced authenticated `initialize`, `notifications/initialized` and `tools/list`. The UI showed a four-second startup failure and one tool. The chat still lacked echo. |
| 4–5, original chat | `@morphic` had no match. `/mcp` showed “Configured” and “Authenticated (API key)” around the time of fresh discovery, `resources/list` and `resources/templates/list`. Echo remained unavailable, including by explicit tool search. |
| 6–7, endpoint already up | A new local chat in the same app returned `trial-6@07399d65ff4e`. Reselecting the original chat and searching again found no match. Trial 6 was the only tool call through trial 7. |
| 8–9, second chat | After confirmed listener closure the chat found echo but reported a transport error. On rebind at the same address the first request was authenticated `tools/call`, returning `trial-9@82244193836b` without refresh or handshake. |
| 10, original chat | Closing the window left the app running. Ctrl+Q gave verified full exit. Relaunching with the same profile and bearer while listening produced authenticated discovery before the prompt. The original history survived and `trial-10@82244193836b` succeeded without another sign-in. |

No approval prompt was reported for trials 1–4 or 6–10. Trial 5 is unknown.

## Isolated App Server comparison

The bundled `codex-cli 0.180.0-alpha.5.1` ran `codex app-server --stdio`
in disposable working directories with fresh Codex homes, file credential
stores and isolated logs. Stdio carried App Server control. HTTP used
`bearer_token_env_var = "TRIAL_MCP_KEY"`. No account or model was used.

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

### App Server recovery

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
only in the scripted trial profile.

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

## Cleanup

For the App Server comparison we closed client input, waited for client
and bridge exit and stopped the listeners. Checks of client output and
temporary run files found no literal trial secret. We removed those
profiles and harness and verified no comparison process or listener remained.

We verified that the isolated desktop app and controller exited and no
trial listeners remained. We removed the disposable desktop profiles and
tooling. The original desktop app was still running.

Keep the bearer off portable media and discard it on suspected misdirection.
