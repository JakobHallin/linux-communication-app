# Phase 8 — Multiple Rooms

**Version:** 0.8 · **Status:** In progress — text rooms integrated and tested; media rooms pending · **Prerequisite:** Phase 7

[Roadmap](../PLAN.md) · [Testing strategy](../TEST_PLAN.md) · [README](../../README.md)

## Goal

Support multiple independent rooms in the same server process, with correct membership and separation of text and multimedia traffic.

**In scope:** create, join, leave, switch, room-scoped participant lists, authorized routing and cleanup. **Out of scope:** complex roles, public discovery, separate containers per room.

## Planned layout

```mermaid
flowchart TB
    S[One server]
    S --> R1[Room: general]
    S --> R2[Room: gaming]
    R1 --> A[Room 1 participants]
    R2 --> B[Room 2 participants]
    A -.->|No cross-room content| B
```

## Build in this order (Red → Green → Refactor)

| Step | Behavior / implementation | New test first |
| --- | --- | --- |
| 8.1 | Add room creation and stable IDs | Create/duplicate/invalid room unit tests |
| 8.2 | Add manual join/leave and room participant views | Correct membership + notification tests |
| 8.3 | Implement switching rooms in client/server | Atomic leave/join behavior and state update tests |
| 8.4 | Scope all text broadcasts to membership | Cross-room negative delivery tests |
| 8.5 | Scope audio/video/screen forwarding to membership | Cross-room media isolation tests |
| 8.6 | Run multiple concurrent rooms in five-client harness | Five-client cross-room integration regression |

## File ownership

| Area | Location |
| --- | --- |
| Room commands and events | `common/` |
| RoomManager, membership, media authorization | `server/` |
| Room list and switch controls | `client/` |
| Room and isolation tests | `tests/unit/`, `tests/integration/` |

Add room management to the existing server; do not create a new server per room.

## Current increment — 8.1

[RoomManager](../../server/src/room_manager.h) and its implementation provide
in-memory creation, name/ID lookup, and a list ordered by stable numeric IDs.
Every registry starts with `general` at ID `1`. Names are case-sensitive,
1–32 ASCII letters, digits, underscores, or hyphens. Duplicate or invalid
creations leave the registry unchanged. IDs are stable within a registry's
lifetime; persistence is not implemented.

[The unit test](../../tests/unit/phase8_room_manager_test.cpp) covers default
room creation, unique IDs, lookup, duplicates, invalid names, name length,
case sensitivity, and deterministic listing. It is registered in the default
CTest suite with `phase8;unit` labels and the shared timeout.

The registry test passed on 2026-11-28 after a fresh terminal configuration and
full build using the `automated-tests` preset. The earlier editor-tool attempt
never reached configuration, so it did not establish a red step for creation.

The registry is now owned by the running server's control thread. Successful
handshakes join `general`, and both connection teardown and shutdown remove
membership. Text routing uses the registry; media still uses the original
general session under the restrictions described below.

### Membership component — 8.2/8.3 foundation

[The membership test](../../tests/unit/phase8_room_membership_test.cpp) now
specifies idempotent join, room-scoped sorted participant lists, switching,
invalid-destination rollback, leave cleanup, rejoining, empty-room reuse, and
snapshot ownership and stability. Membership is held in one map keyed by
participant ID, so each participant belongs to at most one room and returned
lists are sorted. Invalid joins leave existing membership unchanged. `leave`
provides cleanup for the server's disconnect handler.

The test is registered as `phase8_room_membership_test` with the usual unit/phase
labels and timeout. On 2026-11-28, the compiling stubs failed at the first valid
join assertion, `rooms.join(10, general->id)`. After implementing membership,
both Phase 8 tests passed. The full build and all 34 default automated tests
passed using `cmake --preset automated-tests`,
`cmake --build --preset automated-tests --parallel 4`, and
`ctest --preset automated-tests`. CTest required execution outside the agent
sandbox because the sandbox denied `io_uring` and local socket operations.
That component increment has since been extended by the following integration.

### Text-room commands and routing — 8.2–8.4

The shared [room protocol](../../common/include/room_protocol.h) validates
complete newline-delimited commands. `NAME`/`WELCOME` remains unchanged, and
the server joins each identified connection to `general`. Responses are sent
to the requester; participant lists are refreshed explicitly with `/who`.

| Terminal command | TCP frame | Successful response |
| --- | --- | --- |
| `/rooms` | `ROOMS` | `ROOM <id> <name>` per room, then `ROOMS_END` |
| `/create NAME` | `ROOM_CREATE <name>` | `ROOM_CREATED <id> <name>` |
| `/join ID` | `ROOM_JOIN <id>` | `ROOM_JOINED <id> <name>` |
| `/leave` | `ROOM_LEAVE` | `ROOM_LEFT` |
| `/who` | `ROOM_PARTICIPANTS` | `PARTICIPANT <id> <name>` per member, then `PARTICIPANTS_END <room-id>` |

Room and participant lists are sorted by numeric ID. Create does not join;
joining the same room and leaving twice are idempotent. Joining a missing room
leaves current membership unchanged. Messages remain `MSG`/`FROM`, but only
other identified participants in the sender's room receive them. Connections
without a room cannot send or receive chat. Reconnecting starts in `general`
with a new participant ID.

Room errors are recoverable `ROOM_ERROR <reason>` responses:
`INVALID_COMMAND` for malformed room frames, `CREATE_FAILED` for duplicate or
failed creation, `NOT_FOUND` for missing destinations, and `NOT_IN_ROOM` for
chat or participant requests after leaving. IDs must be positive unsigned
32-bit decimal integers. Room names follow the registry's ASCII rules.

Media registration is limited to `general`; elsewhere it returns
`ROOM_ERROR MEDIA_UNAVAILABLE`. A voice/video-registered connection cannot
switch or leave (`ROOM_ERROR MEDIA_ACTIVE`), though rejoining its current room
succeeds. This keeps the existing media session in general until media-room
authorization and client switching are implemented. Reconnect without media
options to use text rooms. These restrictions also apply to screen sharing,
which uses video registration.

On 2026-11-28, new protocol and real-socket tests failed first at `ROOMS`
parsing/handling. After server implementation they passed; the client API test
then failed at `listRooms()` with stubs and passed after implementation.
The terminal build and all **37 default automated tests passed** using the
`automated-tests` preset, with CTest outside the sandbox for local sockets and
`io_uring`. New coverage includes split/coalesced commands, malformed input,
sorted participant views, three-client text isolation, invalid-switch rollback,
leave/rejoin, disconnect/reconnect cleanup, client input validation, and media
restrictions. The CLI controls compile; interactive hardware checks were not run.

Still pending: automatic participant-change notifications, media-room routing
and switching, and the five-client multi-room/container acceptance scenario.

## Completion criteria

- Clients can create and switch rooms, and see correct participants.
- Text, voice, webcam, and screens are not delivered across room boundaries.
- Abrupt disconnects remove clients from every relevant membership.
- Two or more rooms work concurrently in the same container.
- All earlier regression tests pass.
