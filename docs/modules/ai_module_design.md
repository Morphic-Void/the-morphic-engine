Copyright (c) 2026 Ritchie Brannan / Morphic Void Limited
License: MIT (see LICENSE file in repository root)

File:    ai_module_design.md
Authors: Ritchie Brannan / OpenAI Codex
Date:    30 Dec 26

# AI module design

**Current scope.** The optional AI module is a development facility.
Which components to publish in the public Morphic repository and whether
to offer AI capabilities in the released game are separate, open decisions.
This document does not define a current interface or authorise implementation.

## Development, publication and distribution

Consider each capability in three settings.

- **Our own development.** Build the inspection, profiling, authoring and
  automation facilities we need. We can give an authorised AI collaborator
  broad access to our development tools and data. Restrictions on player
  content need not constrain the underlying data model or tooling.
- **Public Morphic repository.** Decide which engine facilities, tools,
  plug-ins and examples to publish for other developers. We could publish
  reusable AI interfaces and authoring tools while keeping particular
  integrations or configurations private. Assess each component on its
  suitability for public use, independently of the game's feature set.
- **Distributed game.** Select the modules, plug-ins and operations players
  can use. Publication of a tool's source does not imply that the game
  should include it or expose its capabilities through an AI assistant.
  Consider user-generated content (UGC) risks when making this selection.

For example, we can develop a texture importer for our own content pipeline
and separately consider publishing it for other Morphic developers. The
game can omit the importer in either case.

## AI access and cost

Users supply their own AI access and pay any associated costs. If player
assistance is offered, the same principle applies to players.
Players should be able to build by hand without an AI account.

The number of players and the amount of AI work each might request make
the cost of developer-funded access open-ended. The current plan excludes
both subsidising usage and running a subscription or billing service for
players. Keep the engine operations independent of the provider. Support
for particular external services, local models and offline assistance
remains open.

## Uses in development and play

These are potential uses of the same engine facilities. The operations
and information available to each participant depend on their role.

### Development collaborator

While a designer reproduces a slowdown in the editor, Codex could monitor
frame times. The designer could then ask what changed during that interval.
With access to the running engine and the development
workspace, Codex could relate profiling results to the selected content
and the code that processes it. Other uses include checking references,
validating design constraints and creating or revising content. Experience
with these workflows can inform which facilities to offer players.

### Possible player assistance

Players should be able to choose how much help they want at each step.
One player might ask how to build an arch and do all the work by hand.
Another might build the first arch, ask the AI to repeat it along a curved
wall and then adjust individual arches. Assistance could range from advice
and diagnosis through proposing alternatives to carrying out a delegated
design.

The ordinary editing tools should let players inspect, change or dismantle
AI-created work. Equally, the AI should be able to continue work the player
started by hand. The player can move between the two approaches throughout
a project.

### Possible in-game participant

An AI might also participate as a contractor taking commissions or pursue
its own objectives under the rules of the game. An independent participant
would act under its own authority. Paying for its AI access would not by
itself make it the player's proxy.

## Distributed editor

The following UGC restrictions are working assumptions for the editor
supplied with the game. They apply whether or not the AI module ships.

- Players can use textures shipped with the game or generate textures
  using only the configurations the game exposes. They cannot import
  their own textures.
- Omit text editing and the glyph editor from the distributed tools.
- Players cannot add their own audio samples.

These limits reduce opportunities to introduce inappropriate content.
Apply them to the operations available in the released game, including
any command-line, plug-in or AI access. A player cannot delegate a
development capability they do not have. For example, an AI could apply
a permitted texture on the player's behalf but could not import a new one.

Players can still arrange ordinary objects into images or messages.
Decide separately what they may create privately, export, show to other
players in a shared world or publish through game services. Consider how
automation could affect the volume and speed of creation and distribution.

## Game distribution review

Before deciding whether to offer AI assistance, compare omitting the module
from the game, shipping a restricted version and offering a separate
optional integration. Assess what each arrangement lets players do and what
Morphic Void Limited would have to operate, support and pay for.

- Review the legal responsibilities in each intended market, including
  child safety, privacy, data sent to external providers and intellectual
  property. For the UK, consult [Ofcom's gaming guidance](https://www.ofcom.org.uk/online-safety/illegal-and-harmful-content/the-online-safety-act-and-gaming-know-the-risks-know-the-rules-know-how-to-comply)
  when assessing which creations other users could encounter.
- Review AI provider terms and each distribution platform's rules. For
  Steam, check the [Steamworks content survey](https://partner.steamgames.com/doc/gettingstarted/contentsurvey)
  and clarify with Valve how disclosure, safeguards and payment rules
  would apply to a player connecting an independently supplied AI client.
  The compatibility of that arrangement with player-funded access is open.
- Assess multiplayer fairness and the cost of moderation, reporting and
  enforcement for any sharing or publication features. Include these
  questions in the editor review even if all creation is manual.

## Communication with Codex

The initial aim is to extend what Codex can do in an existing conversation.
Use the Model Context Protocol (MCP) to make engine operations available as
tools. The user and Codex retain the initiative. There is no current need
for engine events to wake an idle conversation.

Codex calls a tool. A local MCP server translates the call into an engine
request and returns the module's reply to the same conversation. Keep
engine operations independent of the external protocol. The first
integration needs neither direct calls to the OpenAI API nor a Codex App
Server integration.

Our first choice to investigate is a communication plug-in in the AI
module serving MCP over local Streamable HTTP. A loopback address can
stay the same when the engine moves to another drive. Server placement
remains open. None of these options requires Morphic Void Limited to
host a remote MCP service.

- A separate executable launched by Codex over standard input and output
  provides process isolation. It needs packaging, client configuration
  and a way to find and communicate with the running engine.
- A local HTTP endpoint in the AI module could follow the module's lifetime.
  Evaluate port selection, authentication, isolation between instances,
  reconnection and orderly shutdown of outstanding calls.
- A communication plug-in could provide that endpoint and allow the
  protocol implementation to be replaced independently. An in-process
  plug-in shares the engine's exposure to faults in protocol handling.

Codex handles the user's OpenAI sign-in. Keep account details and credentials
out of engine configuration, messages, logs and diagnostics. Distinguish the
user's account, the AI to which the user may delegate authority and the
current connection to an engine instance. Establishing an MCP connection
neither identifies the delegated AI by itself nor grants proxy authority.

## Portable private demonstrations

We want to demonstrate substantial private development facilities under
our direct control on a new machine, typically from a removable drive.
This is a deployment of our own tools and leaves both public repository
publication and game distribution open.

Aim to launch from any directory or drive letter. Resolve the supplied
modules, plug-ins, assets and configuration relative to the deployment.
Avoid requiring an installer, registry changes, a permanent service,
additional language runtimes or a separately registered server executable.
Identify platform prerequisites and any writable locations the demo needs.
The Executive should be able to bring communication up and take it down
with the module, leaving no listener behind.

Treat the AI client separately. A new machine may still need a compatible
client, sign-in, permission to connect and endpoint configuration. Keep
credentials off the demonstration drive. Test what setup is needed on
first use and what survives relocation, module reload and client restart.
The [local MCP investigation](ai_mcp_investigation.md) records initial
findings and the proposed checks for this deployment.

## First milestone

The AI module is the AI's point of interaction inside the engine. The first
version should establish that connection while the wider data access
infrastructure develops. It should be possible to demonstrate the following
sequence using the [module lifecycle](asynchronous_module_lifecycle.md).

1. Start the engine with the AI module absent from the running configuration.
2. Have the Executive request that the Host load the module on demand.
3. From an existing Codex conversation, send a test value through an MCP
   tool and verify that the AI module returns it through the server.
4. Have the Executive request unload. Verify that the Host unloads the
   module, the engine continues running and Codex can detect that the
   tool is unavailable. A connection failure alone cannot confirm unload.

This round trip can be demonstrated before in-editor conversation, general
data queries, editing, event monitoring, plug-in exchange or human delegation
are available.

## Conversation inside the editor

The development editor could let the user start a conversation with Codex or
resume an existing one, read replies and ask follow-up questions without
leaving full-screen editing. The anticipated command-line processor is one
possible interface. For example, the user could start a profiling discussion
in the desktop app, continue it in the editor while exercising the scene
and review the findings there.

MCP gives Codex a way to call engine tools. Starting or resuming a chat
at the user's request requires a way to pass messages in the other
direction and display the replies. The [Codex App Server](https://learn.chatgpt.com/docs/app-server)
is a candidate to investigate. We still need to establish how the editor
and desktop app could share a conversation, coordinate simultaneous use
and handle approvals while keeping account credentials outside the engine.

For a conversation already under way, Codex could also wait for editor
messages through an MCP tool and send replies back through another tool.
This would only cover the period during which Codex is actively listening.

## Longer operations and events

For longer work, the module could return an operation identifier so Codex
can do other work before checking progress or retrieving the result.

During an active task, the user might ask Codex to watch for errors while
they exercise Rendering. Codex could issue a bounded wait for a matching
event. The engine determines when an error occurs and the server returns
the event through the outstanding call. If the wait expires, Codex can
renew it while monitoring continues. This lets the engine report an event
without needing to initiate a new conversation turn.

If the engine retains events, Codex could also retrieve missed events on
reconnection. Subscriptions, retention and acknowledgement remain open
design choices. See the [MCP message patterns](https://modelcontextprotocol.io/specification/2026-07-28/basic)
and [Codex MCP configuration](https://learn.chatgpt.com/docs/extend/mcp)
for protocol and client context.

## Participation and shared operations

The engine should remain usable without the AI module. When present, the
module lets an AI participate alongside the Executive and human users.
Each can initiate work. What the AI may do depends on whose authority it
is exercising and the scope of that authority.

Human users and AI should share the underlying operations for inspecting
engine state, querying data, creating content and applying changes. Much of
the human interaction is expected to go through a future command-line
processor. The AI should be able to use those operations without having to
conduct a command-line session or parse a human-readable display.

For example, a person investigating references to an asset might want a
short list grouped by document, then ask for detail on one document. An AI
preparing an edit might request batches of typed references with stable
identifiers. Either participant may benefit from either representation.
The choice of interaction pattern or result format grants no extra access.

## Autonomy and plug-ins

The AI should be able to initiate a query, decide what to do with the
result and carry out a sequence of permitted changes without waiting for a
human instruction at each step. Authority to inspect may be sufficient to
prepare a proposed change even when applying it requires a further grant.

The AI module should both receive and supply plug-ins. It may request a
plug-in from another module or ask another module to install one it supplies.
The intended relationship follows the proposed use of Executive-supplied
plug-ins in Rendering and Audio. See the [Rendering design](rendering_design.md)
for an example of how a receiving module controls invocation.

Permission to request installation, permission to install and authority to
act through an installed plug-in are separate decisions. Moving execution
into another module must preserve the source and limits of the authority
being exercised.

## Who controls a delegation?

The Executive can constrain ordinary AI activity and can modify or withdraw
authority it delegates at any time as part of its lifecycle responsibilities.
This applies equally to work performed by plug-ins the AI has had installed
in other modules.

For example, if the Executive narrows its grant from editing to inspection,
an installed plug-in can no longer use that grant to apply edits. Its continued
installation gives it no claim to the former permissions. How to handle an
edit already in progress remains open.

A human user can explicitly authorise a particular AI to act as their proxy.
**Within the delegated scope, the proxy should be able to perform any
supported task the user could perform directly.** That authority takes
precedence over Executive restrictions. The Executive cannot revoke the
user's grant or narrow it by changing its own delegation.

The engine's architectural limits and supported flows still apply. Practical
and AI-specific constraints remain to be agreed. Outside the proxy grant,
the AI needs independent authority for any further action.

## Identity and continuity

The user delegates to a particular AI operating through the module. Another
AI using the same module does not inherit that delegation. The engine needs
a way to recognise the authorised AI, possibly through a key it presents.
Possession of a module connection alone is insufficient.

The user's authorisation should persist until the user revokes it, including
across reconnections, engine restarts and Executive changes. The AI may need
to authenticate again without the user having to renew consent.

The user should be able to revoke the grant through the running Framework
or by interacting with the delegated AI through another channel. In either
case the withdrawal must also reach work relying on that grant through
installed plug-ins.

## Executive replacement

The AI may be asked to arrange a change of Executive. Under Executive
authority, this would normally involve the incumbent's cooperation or
explicit request. The Executive may also delegate the ability to initiate
the change and may withdraw that delegation.

If the user can replace the Executive directly and explicitly delegates
that task, the proxy should have the same route available. Any cooperation
required by the engine's replacement flow still applies. The incumbent
should have no additional veto solely because the user acts through a proxy.
The [current module lifecycle](asynchronous_module_lifecycle.md) describes
existing replacement behaviour.

## Open design questions

- How should progression, multiplayer fairness and the value players place
  on manual construction influence where AI participation is allowed?
- How does the local server locate and connect to the intended engine
  instance? Which transport should it use and how should outstanding
  requests end when the module unloads or the connection closes?
- What identifies a particular AI across model upgrades, replacement
  instances or concurrent sessions? How does it establish that identity?
- How does the user specify the grant and its scope? Does initial approval
  require interaction with the running Framework?
- Where does the engine recognise human delegation independently of the
  incumbent Executive? How does it establish which grant covers an action
  when several could apply?
- How does external revocation reach a disconnected engine? When must
  queued work, active operations and plug-in calls stop or recheck authority?
- What happens to grants made by the outgoing Executive during handover?
  Which practical or AI-specific limits, if any, should apply to proxy work?
