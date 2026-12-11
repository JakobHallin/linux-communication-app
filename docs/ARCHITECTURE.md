# Current architecture

Use this document as the architecture reference for ongoing development alongside the
[project roadmap](PLAN.md) and [test suite guide](../tests/README.md).

The application uses C++20, Linux io_uring for server TCP control traffic, UDP
for media, and a terminal client. Rooms are in memory. Voice and Wayland screen
capture are optional build features; webcam sending uses the default build.

## Components and dependencies

```mermaid
flowchart TD
  CLI[Client main and terminal UI] --> CA[ClientApplication]
  CA --> TC[TextClient]
  CA --> MC[Existing voice / camera / screen components]
  SM[Server main] --> TCP[TcpServer composition and TCP transport]
  TCP --> IO[IoContext / Connection / pending operations]
  TCP --> RT[ServerRuntime composition]
  RT --> APP[ServerApplication / sessions / chat / room handlers]
  APP --> RM[RoomManager]
  RT --> MEDIA[MediaService]
  MEDIA --> UDP[Existing UDP transports and routing functions]
  CA --> COMMON[Shared protocols / media primitives]
  APP --> COMMON
  UDP --> COMMON
```

Compile-time server direction is `server_transport -> server_runtime ->
server_application -> room_registry / control_protocol`. Runtime also links UDP
transports. Delivery callbacks supplied by transport connect effects back to
outgoing queues without a reverse application include. Domain-only tests link
`server_application`, which has no socket or io_uring dependency.

Client terminal sources link `client_application`; its public interface exposes
configuration, actions and output events, with implementation hidden behind an
owned implementation object. Optional media dependencies attach to this target,
not to UI headers. Common has no includes from either executable.

Client presentation separation is partial. TerminalUi owns argument/input parsing,
instruction banners and stream output, but ClientApplication still creates
human-readable status/error strings and emits raw server lines through string
callbacks. Its public interface has no structured session-state view. Another
presentation layer can supply sinks without owning sockets or devices, but a
richer UI would need structured events/state or would have to interpret these
strings. Moving that formatting into UI code is remaining architectural work,
not a completed part of the original terminal-output goal.

All target definitions, options and test registration remain in the root
[CMakeLists.txt](../CMakeLists.txt). Existing executable names and defaults are
retained, including the live audio loopback and manual capture/viewer tools.

## Source map

```text
server/src/
  main.cpp
  network/       tcp_server, connection, unique_fd, io_context
  application/   server_application, server_runtime
  rooms/         room_manager (Room remains a struct)
  media/         media_service
client/
  src/main.cpp
  src/application/       client_application
  src/ui/cli/            arguments, commands, terminal_ui
  src/network/           text_client
  src/audio/             existing voice/playback/session components
  src/video/             existing camera components
  src/screen/            existing portal/screen components
  include/               matching module paths
common/
  include/protocol/      room and chat framing/control syntax
  include/network/       UDP transport interfaces and media routing functions
  include/audio/, video/
  src/protocol/, network/, audio/, video/
tests/                   existing layout and names retained
```

## Ownership

| State/resource | Owner and lifetime |
| --- | --- |
| Listener and accepted descriptors | TCP transport, through UniqueFd; shutdown is explicit |
| Ring | IoContext, explicitly reset after submitted operations are drained |
| Pending operations | TCP map of unique owners; each operation retains its connection |
| Receive buffer, parser, send queue and offsets | Connection; stays alive through completion even after socket close |
| Logical connection identity | Monotonic 64-bit transport ID, independent of descriptor and participant ID |
| Participant identity, name, identification/watch state | Application session registry; handlers temporarily retain sessions across recursive disconnect |
| Rooms and membership | RoomManager, owned by application; no per-room member collections or second membership index |
| Media registration coordination | MediaService; transports keep their original authorization and endpoint structures under its mutex |
| UDP sockets and worker | MediaService; worker joins before transport closure |
| Client control socket and media components | ClientApplication; receiver joins before media stop and control closure |
| Confirmed room / pending transition | Client application session under its lifecycle mutex |
| Media identity | Existing media clients, set from acknowledged registration; no parallel mutable copy in UI |
| Terminal input/output | TerminalUi; no socket or device ownership |

Session is a small internal struct. Chat and room handlers are application
functions, not forwarding classes. ServerRuntime is composition, not a generic
event framework. Media source and recipient policy uses functions over existing
endpoint maps; borrowed recipient views add no index or forwarding allocation.

## Threads, locks and lifetime rules

Server application/session/room changes stay on the original control thread.
The media worker keeps the original audio-then-video polls, forwarding calls and
one-millisecond sleep. Its mutex covers receive, forward, registration and
revocation with the original split between receiving and forwarding; forwarding
still checks authorization after reacquiring the lock.
Room changes revoke both planes under one lock; disconnect retains the original
separate audio/video revocation scopes before exposing TCP close/count changes.

Transport registry changes and count queries use the connection mutex. The
transport releases that mutex before invoking application events. MediaService
does not call application/transport callbacks under its mutex. Thus there is no
remaining nested connection/media lock order. Effects execute synchronously on
the control thread. Queue overflow can re-enter disconnect, so recipient IDs are
snapshotted/relooked up and current handlers retain their session/connection.

The client has one receiver after startup. Registration consumes the receive
stream during startup; interleaved frames remain deferred in TextClient. The
existing mutex/CV prevents commands overtaking room/media transitions. Output
from a transition is collected locally and delivered in order after unlocking;
this is not an asynchronous application queue. Output sinks must be non-reentrant,
outlive the application and tolerate the command and receiver threads.

Normal TCP close shuts down both socket directions, revokes application/media
state once and retains buffers until outstanding requests complete. Whole-server
cleanup joins media, clears application sessions without notifications, shuts
down connections/listener, drains submitted terminal CQEs, closes raced accept
results, resets the ring and releases retained metadata/buffers. No SQPOLL,
batching or linked requests were introduced. A failed submission prevents later
submission on that ring; its unsubmitted metadata is retained through teardown.
The destructor requires callers to stop/join an externally running start loop,
as the existing test fixtures already do.

The explicit completion accounting follows liburing's distinction between
[submission results](https://kernel.googlesource.com/pub/scm/linux/kernel/git/axboe/liburing/+/refs/heads/master/man/io_uring_submit.3)
and [shutdown/cancellation completion](https://kernel.googlesource.com/pub/scm/linux/kernel/git/axboe/liburing/+/refs/heads/master/man/io_uring_cancelation.7).
Runtime verification of the new error/shutdown cases is still required.

## Representative flows

1. **Chat:** TCP frames bytes; application validates identity/message, selects
   same-room recipients excluding the sender and emits typed delivery effects.
   Runtime delivers synchronously to TCP queues. Queue limits and partial-send
   handling remain transport concerns.
2. **Room switch:** application validates destination, synchronously requests
   media revocation, changes authoritative membership, queues acknowledgement,
   then emits old/new room watcher events. Invalid and same-room joins preserve
   registrations. On acknowledgement the client pauses media, updates confirmed
   room and registers fresh endpoints before subsequent commands proceed.
3. **Media registration:** application derives room from RoomManager and emits
   participant/room/port intent. Runtime resolves the TCP peer address; media
   registers that endpoint and returns its UDP port before the ready reply.
   Source checks precede video reassembly, and forwarding rechecks authorization.
4. **Disconnect:** transport marks the connection closing once and invokes the
   application without registry locks. Application removes membership, revokes
   both media planes and emits a transport-close effect. TCP closes the socket
   and removes an idle connection before application erases the session and
   notifies remaining room watchers. EOF/count changes remain revocation barriers.
   Pending I/O retains the closed connection until terminal completion.

## Development boundaries

Maintain these boundaries when adding or changing behavior:

- Keep TCP framing, queues, backpressure and pending I/O in transport; put
  session, chat and room policy in the server application.
- Keep RoomManager as the authoritative membership owner and Room a simple
  struct. Do not add a second independently mutable membership index.
- Keep media registration coordination and worker ownership in MediaService;
  preserve revocation-before-acknowledgement ordering across room changes.
- Keep client network/media lifecycle in ClientApplication and input handling
  in the CLI. Respect the current string-event presentation limitation above.
- Keep common independent of client/server implementation. Keep project target
  definitions, options and test registration in the root CMake file.
- Preserve documented protocols, defaults and lifecycle rules unless a behavior
  change is intentional and covered by appropriate tests.

## Deliberate choices and remaining work

The existing TcpServer interface is retained as a composed facade for both main
and embedded-server tests. Its startup/cleanup connects transport, application
and media lifetimes; application policy itself is outside transport. Sessions
stay inside ServerApplication, and chat/room functions stay together while small
and cohesive. Shared protocol parsing does not force client/server receive
semantics into one parser. Diagnostic source remains outside the application.

Seven architecture test cases cover application routing/lifecycle, CLI parsing, media
policy, and idle/accept/receive/send I/O teardown. The existing suite retains
partial frames/sends, slow peers, churn, rooms, registration, media isolation,
reconnect and optional media scenarios. The local default-suite record reports
all 78 tests passed in the recorded suite; a fresh verification run has not been
executed. Fresh clean builds,
optional audio/screen builds, sanitizers and separate hardware checks remain
unverified.

The recorded suite used the default configuration with optional feature flags
disabled. Earlier build/test integration attempts produced no compiler output,
so they do not establish a project failure. See the test suite guide for the
supported editor-independent workflow.

Known error-path limitations remain:

- On accepted-socket `getpeername()` failure, TCP closes the socket and returns
  before rearming acceptance, which can stop new client acceptance.
- The client receive API does not distinguish EOF from a timeout for its
  receiver loop; terminal input must still exit to finish client shutdown.
- Server sends retain the existing signal flags; signal behavior on peer
  disconnect remains a separate review item.

Further client presentation separation, event-driven UDP, fragment relay
optimization, sustained-load tuning, new features and optional CMake
modularization remain future work.
