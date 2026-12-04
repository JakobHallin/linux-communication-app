# Architecture refactoring

## Current status

**Accepted for the user's current setup on 2026-12-04.** The user confirmed that
tests work and instructed us to accept that result and move on. A6.3 handover is
finalized in [ARCHITECTURE.md](./ARCHITECTURE.md). The architecture refactoring is
closed with the verification exceptions below; no additional features are part
of this plan.

The initializer warning is fixed in commit `6407787`. Inspection of the local
`build/Testing/Temporary/LastTest.log` from 2026-12-04 18:29 CET found 78 test
records, all passed, including idle/accept/receive/send I/O lifetime scenarios,
application, CLI and media-routing tests. The build cache has testing enabled
and all optional feature flags disabled. The failure-list file in that directory
is dated 2026-11-09 and does not describe this run.

This is an observed historical local run, not a fresh run executed by the agent
or proof of a clean build. Agent CMake integration still fails without compiler
output. Fresh baseline/final builds, optional feature configurations, sanitizers
and hardware acceptance remain unverified and are deferred by the user's
acceptance decision. They are not recorded as passed. No application source
changes were needed during this follow-up review or handover closure.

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

A6 client review: terminal input now waits at the application transition gate
before validation, preserving timeout/error ordering for invalid commands too.
The terminal owns connection/instruction banners through a ready event. Session
identity is immutable after creation. Presentation sinks are synchronous,
non-reentrant and called without the lifecycle lock held.

A6 disconnect review: an explicit CloseTransport effect follows revocation and
precedes watcher notification. This preserves TCP EOF and active-count changes
as observable barriers after media revocation, without holding transport locks
across callbacks. Disconnect retains the original separate audio/video lock
scopes; room changes retain combined revocation. A domain assertion covers the
revoke/close ordering during a re-entrant recipient disconnect.

Static review results: all 58 original executable definitions and all five build
options remain (62 executable definitions with the four new test executables).
No missing CMake source paths, missing quoted project includes, include cycles,
common-to-executable includes or application-to-I/O includes were found in the
static source scan. Whitespace checks and editor problem queries passed. This
does not substitute for compiler or runtime verification.

## Verification history and deferred checks

Follow-up verification: the explicit empty Operation connection initializer is
already present in commit `6407787`. Another CMake Tools build attempt returned
-1 with undefined output and no diagnostics, so no additional compiler/test
result is claimed. Dependency inspection found liburing 2.5, Opus 1.4, JPEG
2.1.5, ALSA 1.2.11, libportal 0.7.1 and PipeWire 1.0.5 on kernel
6.8.0-151-generic. Optional audio/screen build prerequisites are available, but
those configurations have not been built by the agent. `/dev/snd`, `/dev/video0`
and `/dev/dri` are absent in the agent environment; display variables alone do
not establish access to a working capture session. A locally generated I/O
lifetime test executable exists in `build/`; its presence is not a test result.

Final build-tool retry after source review again returned result -1 with
undefined stdout/stderr. No compiler/test pass can be established. The final
static scan checked 207 quoted project includes with no missing paths, cycles
or upward/domain-I/O include violations; root source paths and original target,
option and test-registration inventories were also compared.

- A0.2: fresh default/optional configuration, target/CTest discovery and baseline
  execution remain unexecuted due unavailable agent build/test integration.
- A6.2: final clean compilation, default regression, optional audio/screen builds,
  ASan/UBSan and relevant thread checks remain unexecuted for the same reason.
- Live ALSA/V4L2/Wayland, Docker and LAN acceptance have not run.
- A6.1/A6.3: source boundary review and architecture handover are recorded in
  [ARCHITECTURE.md](./ARCHITECTURE.md) and accepted for the current setup based on
  the user's reported passing tests. This acceptance does not turn the deferred
  checks into verified results or establish behavior in other configurations.

Known lifecycle corrections are explicit: logical connection keys avoid descriptor
reuse collisions; failed submissions retain SQE metadata and stop further
submissions; shutdown drains submitted requests before freeing buffers and
closes accept results racing with shutdown. The submission failure path now
stops the server rather than continuing with a potentially queued failed SQE.
These are within the plan's pending-operation lifecycle work, not new features.

Other observed existing behavior is left for separate work: the getpeername
failure branch does not re-arm accept; the client receiver treats EOF like a
timeout until terminal input exits; server sends retain their existing signal
flags. No unrelated fixes are bundled for those paths.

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

The original verification protocol called for fresh compilation, automated
regression and optional feature builds. The user accepted the current setup
without further checks; unavailable checks remain unexecuted. Source review
alone is not proof that behavior is preserved. No performance claim is made.
