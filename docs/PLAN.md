# Project Plan

[Back to README](../README.md) · [Testing plan](TEST_PLAN.md)

## Goal and scope

Maintain the implemented Linux communication application with TCP text/control,
UDP media and multiple rooms. Use the [current architecture](ARCHITECTURE.md)
for module ownership, dependencies and lifecycle rules.

The phases below record how the application grew from basic TCP connections to
voice, video, screen sharing and rooms. Their remaining acceptance work and
optional future features are distinct from the current source organization.

## Initial choices

| Area | Choice |
| --- | --- |
| Language / build | C++20 / CMake |
| Initial transport | TCP sockets |
| Server I/O | Blocking sockets first; Linux `io_uring` in Phase 2 |
| Interface | Terminal |
| Development | Test-Driven Development (Red → Green → Refactor) |

## First phases

The completed [Phase 1](phases/PHASE_01.md) and [Phase 2](phases/PHASE_02.md)
established connectivity and then io_uring; Phase 3 added text chat. These are
historical milestones, not instructions to repeat the implementation. Continue
using Red → Green → Refactor for new behavior and real sockets for connection
and delivery acceptance tests.

## Roadmap

| Phase | Goal | Status |
| --- | --- | --- |
| 1 — Basic connections | Connect one client, then two, to a local TCP server | Complete |
| 2 — `io_uring` server | Move server network I/O to Linux `io_uring`; retain connection behavior | Complete |
| 3 — Text chat | Two clients exchange messages through the server | Complete |
| 4 — LAN text chat | Dockerized server and five native clients exchange text | Complete |
| 5 — Group voice | Verify group voice on one computer using localhost tests, separate-IP synthetic traffic, and native audio | Implemented; consolidated local checklist pending; virtual-network scenario verified |
| 6 — Webcam video | Share webcam streams alongside voice and text | Complete |
| 7 — Screen sharing | Share a desktop or supported application window | Complete |
| 8 — Multiple rooms | Isolate text and media among independently managed rooms | Implemented; automated and container acceptance verified; hardware checks remain |
| 9 — Persistence | Add SQLite only if retained data is wanted | Optional |

Later phases describe the intended direction, not completed functionality.
Use TDD within each phase, and refine implementation details when that phase
is near; the immediate commitment is to finish and test the current phase.

## Phase 5 client milestone

The Phase 5 automated tests currently validate the media protocol, UDP
authorization, forwarding, mixing, jitter handling, and Opus processing. Those
tests use synthetic frames or test sockets; they are not a substitute for the
real hardware check.

Phase 5 now has an opt-in real unified client implementation. The immediate
milestone is local voice acceptance using the single checklist in
[the testing plan](TEST_PLAN.md#phase-5-real-client-acceptance).
Automated localhost tests, a verified separate-IP virtual-network check, and
manual audio checks provide distinct evidence. Physical LAN testing is optional
and is not required to begin rooms.
The client retains the existing LAN text connection and adds a separate UDP
voice path. Each client must be able to:

1. establish the TCP application connection and complete the text handshake;
2. send and receive LAN text messages over that TCP connection;
3. establish or reuse its application session for media;
4. register its session and sender identity for media authorization;
5. capture microphone frames through the supported Linux audio API;
6. encode and send Opus frames over UDP;
7. receive forwarded frames from other participants;
8. decode, reorder, mix, and play received audio; and
9. shut down both channels cleanly, including mute and disconnect behavior.

Use native local client processes for manual audio acceptance. The opt-in
virtual-network scenario uses synthetic audio across separate IPs without
container audio access. Record each verification layer separately.
