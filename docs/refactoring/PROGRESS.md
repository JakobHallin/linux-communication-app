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
