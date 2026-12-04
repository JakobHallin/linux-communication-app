# Architecture refactoring

## Authorization and baseline

The user authorized the full architecture plan and incremental commits on
2026-12-04, superseding the plan's per-part approval pauses. Preserve runtime
behavior, public executable targets, wire formats, build options and root CMake
ownership throughout.

A0.1: inspected server/client/common, root CMake and test support. The baseline
matches the plan: 667-line server, 361-line client main; RoomManager is already
the single membership authority. The media worker polls audio then video under
one mutex and rechecks authorization when forwarding. Client registration owns
the receive stream before the single receiver thread starts.

A0.2 verification attempted: CMake Tools build returned -1 with undefined output;
target/test inventories were empty, diagnostics were empty, CTest reported
failure without executing tests, and task fallback reported "No invocation
context". These are tooling failures; no baseline build/test pass is claimed.
Existing build directories and historical logs are not baseline verification.
Hardware/desktop/container checks have not run.

A0.3 boundaries: transport buffers and pending operations stay with TCP; logical
sessions and RoomManager move to application; registration flags and UDP worker
move to media; client lifecycle moves to application; CLI parsing/rendering stays
in terminal UI. Use synchronous typed effects to preserve acknowledgement and
recursive disconnect ordering. Keep all project targets in root CMake.

## Audit risks

- Descriptor reuse can collide with closing connections indexed by descriptor.
- Pending SQEs must not reference freed operation metadata on submit failure.
- Enqueueing can synchronously disconnect recipients and recursively notify peers.
- Keep receive/send buffers alive through terminal completion or ring teardown.
- Revocation precedes room acknowledgements; same-room/invalid joins retain media.
- Do not hold registry locks across application callbacks. Media callbacks must
  not run under its mutex. Stop workers before freeing sockets/devices.

## Verification policy

A6 lifecycle review: shutdown now drains terminal CQEs after explicit socket
shutdown, closes any accepted descriptor racing with shutdown, then exits the
ring before releasing unsubmitted SQEs/metadata. Submission failures stop further
submissions; no live operation metadata is freed on that path. The drain uses
the non-timeout wait helper to avoid an internal timeout SQE publishing a failed
entry on older kernels. New injected accept/receive/send submission-failure and
idle-shutdown scenarios are registered. These lifetime corrections address the
A0 audit risks; they do not change the transport backend or worker model.
Media source matching and recipient selection are now socket-free functions
over the existing endpoint maps. Borrowed C++20 views preserve map iteration
order and forwarding lock scope without copying or adding a routing index.
New policy tests cover source address/port, missing endpoints, room isolation
and sender exclusion. Packet formats/reassembly/forwarding mechanics are intact.
The media startup lock now covers initialization as well as getters/workers.
These tests, including their sanitizer use, remain unexecuted.

A5: source/header paths now group protocol, network, audio, video, screen,
application and room responsibilities. Shared framing/validation moved to
common/protocol with the protocol namespace; client reply parsing keeps its
distinct accepted-frame semantics. The root CMake adds domain-only
server_application/control_protocol targets, a composed server runtime and TCP
target, and a client application target owning optional media dependencies.
Existing executable/test target names and feature options are retained. The
ALSA loopback and manual capture/receive/portal executables remain. Directory
relocations and include updates preserve the existing media implementations.

A4: main constructs configuration, UI and ClientApplication and controls their
lifetime. Typed CLI actions and output sinks separate terminal input from client
operations. Application owns TextClient/media components and the single receiver;
confirmed room changes only on acknowledgement, pending transitions serialize
commands using the original mutex/CV and deadlines. Startup registration and
TextClient deferred-frame behavior remain unchanged. Output callbacks run after
releasing the lifecycle mutex; receiver output is collected locally during the
transition and then delivered in its original order, without an async queue.
Media identity stays in existing media components rather than a second mutable
copy. Focused CLI tests exercise defaults, flags, validation and command parsing;
existing startup/stream/registration/media-switch integrations remain registered.
Compilation and test execution are still unverified.

A2/A3: application owns sessions and RoomManager; transport retains only peer,
framing, queue and pending-I/O state. Typed synchronous actions connect domain
decisions to delivery and media registration/revocation in ServerRuntime. The
composition is owned by the existing TcpServer facade so in-process tests and
the executable keep the same construction contract. MediaService owns the
original polling worker, transports and the sole coordination registration map.
No registration flags remain in transport or application sessions. Packet
validation/authorization/forwarding remains in the existing UDP implementations;
no alternate routing index or event queue was added. Register/revoke returns
before application acknowledgement delivery. Focused socket-free tests cover
routing, same-room/invalid joins, registration, revocation ordering, re-entrant
disconnect and reconnect identity. They have not yet executed.

A1.1 committed naming-only cleanup (e25c536). A1.2–A1.4 introduce explicit
descriptor/ring owners, shared retention of connections by pending operations,
generation-independent logical connection keys and an internal connection module.
Session fields remain temporarily in that module until A2. A published SQE's
metadata is retained on submission failure rather than freed while referenced;
the loop stops and explicitly tears down the ring before freeing buffers.
Editor diagnostics reported no errors; compilation/runtime remain unexecuted
because of the baseline tooling failure. Whitespace checks passed.

Fresh compilation, automated regression and optional feature builds are required
for acceptance. Record unavailable checks as unexecuted. Source review alone is
not proof that behavior is preserved. No performance claim is made.
