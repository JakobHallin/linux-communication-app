# Phase 8 — Multiple Rooms

**Version:** 0.8 · **Status:** Implemented — automated and container acceptance verified; hardware checks remain · **Prerequisite:** Phase 7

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

[RoomManager](../../server/src/rooms/room_manager.h) and its implementation provide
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
membership. Text and media routing use room membership. Media session IDs match room IDs;
membership changes revoke existing media registrations.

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

The shared [room protocol](../../common/include/protocol/room_protocol.h) validates
complete newline-delimited commands. `NAME`/`WELCOME` remains unchanged, and
the server joins each identified connection to `general`. Responses are sent
to the requester; `/who` refreshes participant lists and `/watch` subscribes
to subsequent membership changes.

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

The original text-room increment restricted media to general and rejected
switches while media was active. The later increments below replace those
restrictions with room-scoped registration, revocation, and client restart.
Screen sharing uses video registration.

On 2026-11-28, new protocol and real-socket tests failed first at `ROOMS`
parsing/handling. After server implementation they passed; the client API test
then failed at `listRooms()` with stubs and passed after implementation.
The terminal build and all **37 default automated tests passed** using the
`automated-tests` preset, with CTest outside the sandbox for local sockets and
`io_uring`. New coverage includes split/coalesced commands, malformed input,
sorted participant views, three-client text isolation, invalid-switch rollback,
leave/rejoin, disconnect/reconnect cleanup, client input validation, and media
restrictions. The CLI controls compile; interactive hardware checks were not run.

### Media registration and isolation — 8.5

A successful `VOICE_PORT` or `VIDEO_PORT` registration uses the connection's
current room ID as its media session ID. Both transports enforce room-scoped
sender authorization and recipient lists. Registrations without membership
return `ROOM_ERROR MEDIA_UNAVAILABLE`; disconnect revokes both transports.
Same-room joins preserve registrations. Switch/leave revocation is described below.

The native client accepts `--room ID` and waits for `ROOM_JOINED` before starting
voice, webcam, or screen sharing. The room must already exist; failed selection
stops startup instead of enabling media in general. Default startup is unchanged.

The relays validate each registered sender's UDP source IP and port. Video
identity headers are checked before reassembly so a foreign fragment cannot
contribute to an authorized member's frame. This does not provide cryptographic
authentication or protect against network-level source spoofing. The audio
transport's low-level `registerSender` API still permits endpoint-free use;
the TCP server always uses endpoint-bound `registerParticipant`.

The new [media integration test](../../tests/integration/phase8_room_media_test.cpp)
uses four clients across two rooms. It checks bidirectional room isolation for
synthetic audio, webcam frames, fragmented screen-sized frames, forged identities,
fragment poisoning, rejected switches, disconnect revocation, reconnect identity,
and rejection of registration after leaving. The
[CLI test](../../tests/integration/phase8_room_startup_test.cpp) launches the real
client and checks existing/missing/invalid startup rooms and default behavior.

On 2026-11-28, the new media test first failed at voice registration in room 2.
After room-based registration was implemented, it failed at the forged sender
check. Source endpoint validation then made the scenario pass. The CLI test
first failed because `--room 2` was ignored, then passed after startup selection
was implemented. Fresh configuration and the full default build succeeded with
`cmake --preset automated-tests` and
`cmake --build --preset automated-tests --parallel 4`; all **39 automated tests
passed** with `ctest --preset automated-tests`. Hardware capture and the
multi-room container scenario were not exercised. A separate client build in
`build-phase8-media` also succeeded with `ENABLE_LIVE_AUDIO_CLIENT=ON` and
`ENABLE_WAYLAND_SCREEN_CAPTURE=ON` (build verification only).

### Media revocation on room changes

Successful joins to a different room and leaves now revoke both media
registrations under the relay lock before acknowledgement. Invalid destinations
and same-room joins preserve registrations. Protocol clients register again in
the destination room; the terminal client stops capture when it receives a
successful membership change. The subsequent client increment below adds restart.

The expanded real-socket tests first failed at the previous `MEDIA_ACTIVE`
response. They now check revoked old-room sending and receiving, registration
in the destination, leave revocation, and return to the original room. On 2026-11-28, the full default build and all
39 automated tests passed again. The client also compiled with voice and
Wayland screen sharing enabled. Hardware capture was not tested.

The subsequent increments below complete notifications and five-client acceptance.
Physical-device restart checks remain manual.

## Completion criteria

- Clients can create and switch rooms, and see correct participants.
- Text, voice, webcam, and screens are not delivered across room boundaries.
- Abrupt disconnects remove clients from every relevant membership.
- Two or more rooms work concurrently in the same container.
- All earlier regression tests pass.

### Automatic client media restart

After a successful room change, the client joins its old capture/playback workers,
opens fresh UDP endpoints, registers them, and activates media using the returned
room identity. Leaving stops media until a subsequent join. Same-room and failed
joins preserve current media. Control commands wait for the transition, and chat
received while waiting for registration is displayed. Registration failures leave
the affected stream stopped and report an error; switching rooms retries it.
Screen sharing may require renewed portal consent when capture restarts.

The voice CLI regression initially timed out waiting for re-registration, before
implementation. The harness was then replaced with C++ as requested. The C++ test
launches the real voice-enabled client with `--voice none none`, tests switch,
same-room join, failed join, leave/rejoin, and interleaved chat. It passed without
physical devices. It is registered with CTest when `ENABLE_LIVE_AUDIO_CLIENT=ON`.
The default build also builds the harness, allowing this terminal command:

```bash
./build-tests/phase8_voice_switch_test ./build-phase8-media/communication_client
```

Voice, webcam, and Wayland restart code compiled in the enabled client build.
Physical playback/capture and portal restart behavior remain manual checks.

On 2026-11-28, configuration and the full default build succeeded, all 39 default
CTest tests passed, and the additional C++ voice-switch executable passed against
the voice/Wayland-enabled client. Its first sandbox run could not create a TCP
listener; the successful run used execution outside the sandbox.

### Five-client acceptance — 8.6

The five-client C++ harness keeps two rooms active, verifies text/audio/webcam
and fragmented screen-sized delivery from every sender, then repeats after a
switch and reconnect. Shared media socket helpers are reused from the existing
isolation test. It drains each publication before sending the next: this verifies
membership isolation, not UDP burst capacity. The first burst-oriented version
lost large datagrams with the default receive buffer; that harness was corrected
without changing production routing. All 40 default tests passed on 2026-11-28.

The `room-acceptance` Docker target builds the automated executables and runs this
same scenario with five client connections and the server in one container. It
uses no published ports and does not verify separate-machine networking:

```bash
docker build --target room-acceptance -t communication-room-acceptance .
docker run --rm --network none --security-opt seccomp=./docker/seccomp-io-uring.json communication-room-acceptance
```

The image build initially failed because `.dockerignore` excluded automated test
sources; the context now includes them. The Docker build and isolated container execution passed on 2026-11-28.
The container run verifies the pre-notification increment `e38605c`.

### Membership notifications

`/watch` sends `ROOM_WATCH` and receives `ROOM_WATCHING`; `/unwatch` sends
`ROOM_UNWATCH` and receives `ROOM_UNWATCHED`. A subscribed connection receives
`ROOM_EVENT <room-id> JOINED|LEFT <participant-id> <name>` for other participants
in its current room. Events cover handshakes, switching, leaving, and abrupt
disconnects. Same-room joins, invalid joins, repeated leaves, and activity in
other rooms produce no event. Subscription follows the connection's current
membership and resets on reconnect. Use `/who` for an initial/full snapshot.

The C++ integration test first failed at `ROOM_WATCH` with `INVALID_COMMAND`.
After implementation it passed join/leave/switch/disconnect, room isolation,
idempotency, malformed commands, unsubscribe, and resubscribe checks. The client
API and protocol tests cover subscription commands. Event delivery snapshots
recipients; chat delivery now also relooks up recipients after slow-client
cleanup so notification-triggered disconnections cannot leave stale pointers.

Final verification on 2026-11-29: the full default build and all **41 default
CTest tests passed**, the C++ voice-switch regression passed against the enabled
client build, and the rebuilt `room-acceptance` image passed its isolated
five-client/two-room scenario with the notification code included. The automated
Phase 8 implementation is complete. Physical audio/video/screen restart and
sustained-load acceptance are not established by these synthetic checks.

### TCP client receive reliability

On 2026-11-29, two C++ socket regressions exposed lost partial responses after a
receive timeout and timeout renewal after every byte. `TextClient::receiveLine`
now preserves partial frames across calls and uses one steady-clock deadline per
call. A zero timeout polls available data; a negative timeout consumes nothing.
Closing/reconnecting or receiving EOF clears incomplete data. The receiver still
has a single-reader contract. Tests also cover CRLF, coalesced/empty frames,
nonblocking reads, and reconnect isolation.

Both new tests failed before the fix (lost prefix and renewed deadline), then
passed. Fresh configuration, the full default build, and all **43 default tests**
passed. The voice/Wayland-enabled client build and C++ voice-switch regression
also passed. These checks did not exercise physical devices or rebuild the
previously verified container image.

### Media registration with asynchronous traffic

The C++ registration regressions first failed when chat preceded `VOICE_READY`,
when a reply used session ID zero, and when chat caused an immediate failure
instead of waiting for the registration deadline. Registration now retains
`FROM` and `ROOM_EVENT` frames in arrival order for later `receiveLine` calls,
reads the control reply directly from the socket, and uses a single deadline
across intervening frames. Deferred data is also retained on registration errors
or timeout and cleared when the connection closes.

Startup and room-switch restart share strict media-reply parsing: three positive
unsigned decimal fields, 32-bit IDs, a 1–65535 port, and no extra fields or signs.
The tests exercise both voice and video replies, valid boundary values, malformed
fields, successive registrations with queued events, server errors, timeout,
ordered delivery, and reconnect cleanup. Registration requires sole ownership of
the receive stream until it returns, as before.

On 2026-11-29, fresh configuration and the full default build succeeded; all
**46 default CTest tests passed**. The voice/Wayland-enabled client built and the
C++ voice-switch regression passed with the shared strict parser. Physical-device
and container checks were not rerun for this client-only reliability increment.

### Room-aware manual video viewer

The manual `phase6_video_receive_smoke` viewer now accepts `--room ID` alongside
`--stdout-mjpeg`. It waits for a successful room join before registering video,
rejects invalid/missing rooms, and keeps room diagnostics off the MJPEG output.
This enables real camera/screen acceptance checks outside general. The C++ test
first failed because the viewer sent `VIDEO_PORT` instead of `ROOM_JOIN 2`; after
implementation, existing-room and missing-room cases passed, including chat
interleaved with the join acknowledgement. A sandbox-denied listener and an
approval-review timeout preceded the actual red run; neither was a program bug.

On 2026-11-29, the full default and voice/Wayland-enabled builds passed. All
**47 default tests** and **49 enabled-feature tests** passed, including viewer
room selection, the real-client voice-switch regression, and the screen-client
socket lifecycle check. No microphone, camera, speaker, or desktop capture was
opened during these checks; real-device results remain pending in the checklist.

### Video fragment cleanup across restarts

The transport lifecycle regressions found that pending fragments survived sender
revocation and UDP endpoint replacement, allowing a restarted sequence number to
combine old and new payload bytes. Closing/reopening the video transport also
retained old authorizations. Video teardown now clears authorization, endpoints,
and reassembly state; revocation and endpoint replacement discard only that
sender's pending frames. Identical registration preserves active assembly.

The tests failed first on revocation, endpoint replacement, and close/reopen,
while the unchanged-registration control passed. They also check that a second
participant's incomplete frame survives another participant's restart. This
addresses stored fragments, not delayed datagrams replayed with a reused sender
identity and endpoint; the protocol does not have a separate stream generation.

On 2026-11-29, configuration and the full default build with the automated-tests
preset succeeded, followed by all **51 tests passing**, including the four new
C++ lifecycle scenarios. Hardware acceptance remains pending.
