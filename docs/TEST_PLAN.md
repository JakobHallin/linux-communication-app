# Testing Plan

[Back to README](../README.md) · [Project plan](PLAN.md) · [Phase 1](phases/PHASE_01.md)

## Approach

See the [test suite guide](../tests/README.md) for directory layout, shared
helpers, checks, and timeout conventions.

Use **Test-Driven Development (Red → Green → Refactor)** for each behavior:

1. Write a focused test that expresses the expected behavior and confirm it
   fails for that reason.
2. Implement the smallest change that makes the test pass.
3. Refactor while keeping the test and existing tests green.

Tests should target real behavior. For example, verify message delivery over
real sockets; don't substitute a mock-based process harness for that. Deferred
features are not treated as tested or complete.

## Verification on one computer

Normal development and acceptance do not require multiple physical computers.
Use these layers, recording the results separately:

| Layer | Setup | Evidence |
| --- | --- | --- |
| Automated regression | CTest with local TCP/UDP sockets and synthetic media | Protocols, codecs, forwarding, ordering, and cleanup |
| Virtual-network integration | One server and three clients in separate containers or network namespaces on one private bridge | Communication across distinct IP addresses and network stacks |
| Manual audio | Native clients with the laptop microphone and headphones | Actual capture, audible playback, and mute |
| Optional physical LAN | Separate computers over Ethernet or Wi-Fi | Additional device, firewall, and physical network compatibility |

Localhost tests use real sockets and packets. A virtual network adds separate
interfaces and routing on the same machine; it does not require virtual machines
or passing audio devices into containers. Neither setup establishes physical
Wi-Fi behavior. Physical LAN testing is optional and does not block development.

### Small virtual-network scenario — implemented subset verified

Keep this outside the default CTest run because it requires container or network
namespace support. Reuse the existing server and protocol/codec components;
do not build a second application or a graphical test dashboard.

Use one private bridge, one server, and three client processes with distinct
IPv4 addresses. Clients must connect to the server's bridge IP, not loopback.
Use dynamically advertised UDP media ports directly on the bridge; do not assume
the existing Docker TCP port mapping also exposes media. The server needs the
existing `io_uring` container permissions described in [Phase 4](phases/PHASE_04.md).

- [x] Each client completes the real TCP name handshake and voice registration.
- [x] Text from one client reaches the other two while media is active.
- [x] Two clients generate distinguishable synthetic Opus streams; receivers
      verify sender identities, sequence numbers, decoded audio, and mixing.
- [x] Each sender receives the other stream, and the third client receives both.
- [x] Disconnect one sender; remaining text/media continues, and its registration
      is revoked. Reconnect it and verify delivery resumes with its new identity.
- [x] Shut down the scenario and remove its processes and private network.

Bound waits and report failures with the client role and scenario step. A single
launcher should own setup and cleanup. Record the source commit, topology/IPs,
runtime environment, and results. Synthetic test peers prove the exercised
protocol path; they do not prove microphone capture or audible playback.

The [launcher](../tests/scripts/phase5_virtual_network.sh) and synthetic peer
implement handshake, concurrent text, two audio senders, decoding/mixing, and
cleanup. The initial scenario passed on 2026-11-28; the extended disconnect and
reconnect scenario passed on 2026-12-02. See [setup instructions](../tests/README.md#virtual-network-voice-check). Existing localhost and
Docker text tests remain useful; they do not establish the separate-IP voice
scenario above. Delay/loss injection is optional later work if a concrete
reliability question requires it.

Recorded run: 2026-11-28, working tree based on commit `b5a23bb` with the
virtual-network additions and packaging/readiness fixes. Ubuntu 24.04 image,
GCC 13.3, Docker 29.10.0, host Linux 6.8.0-151-generic. Server `172.20.0.2`,
Alice `172.20.0.3`, Bob `172.20.0.4`, Carol `172.20.0.5` on an internal bridge.
All peers exited zero with handshake, text, Opus relay, sender/session exclusion,
sequence, and decode/mix checks passing. A subsequent Docker inspection found
no scenario containers or networks. The tone frequencies differ, but assertions
check decoded non-silence and stream counts, not spectral identification.
The default CTest suite was not run: the editor build tool could not configure
because no configure preset was active. This does not negate the successful
Docker build/run, and does not establish a full regression pass.

Recorded extension run: 2026-12-02, working tree based on `507714d` with the
network restart tests. Ubuntu 24.04 image, GCC 13.3, host Linux
6.8.0-151-generic. Server `172.21.0.2`, Alice `172.21.0.3`, Bob `172.21.0.4`,
Carol `172.21.0.5` on an internal Docker bridge, without exposed host ports or
audio devices. All three peers passed the baseline and restart checks.

Bob and Carol subscribe to room events before Alice disconnects. After both
observe her departure, the peers exercise stale-identity injection, recipient
revocation, continuing Bob-to-Carol Opus audio, and two-way text. Alice then
reconnects using the same UDP endpoint and a new sender ID; bidirectional audio
and three-client text resume, while packets claiming her old identity remain
rejected. Stage markers live in an isolated temporary directory and have
bounded waits; they carry coordination data only.

For a negative control, a temporary Docker build removed only the disconnect
path's `audioTransport.unregisterSender(client.sessionId, client.senderId)`
call. Alice failed on unexpected received audio; Bob and Carol failed because
the revoked identity was forwarded. The unmodified production server passed.
No production changes were needed. The configured full default build and all
53 CTest tests also passed; the opt-in C++ peer was built separately.
Post-run Docker inspection found no scenario containers or networks. The
launcher removed its stage directories, and the negative-control image was
removed after verification.

## Initial checks

Apply Red → Green → Refactor independently to behaviors in order:

1. One client connects to the local server.
2. A second client connects while the first remains connected.
3. The server handles either client disconnecting.
4. After the `io_uring` conversion, repeat the real connection tests and add
   asynchronous send/receive and shutdown coverage.
5. Once chat is implemented, verify message delivery between two real clients.

Build and run checks are useful setup checks, but a compiler error or missing
test infrastructure is not a meaningful failing behavior test.

## Definition of done

- The documented build and run steps work.
- One client and then two clients connect to the server.
- Disconnect behavior is handled and tested.
- Tests exercise actual behavior rather than placeholders or deferred features.

## Later roadmap checks

- **Phase 2:** `io_uring` lifecycle and error handling, async I/O, and cleanup.
- **Phase 3:** real-socket two-client message delivery, framing, order, and
  disconnect handling.
- **Phase 4:** Docker startup and real five-client text delivery.
- **Phase 5:** automated localhost audio/transport checks, the planned
  separate-IP virtual-network scenario, and a manual local-device check.
  Physical LAN verification is optional.
- **Phases 6–7:** synthetic video/screen frames and stream lifecycle, followed
  by checks on supported cameras and Linux desktop environments.
- **Phase 8:** room membership and cross-room text/media isolation.
- **Phase 9 (optional):** isolated SQLite tests for persistence and failures.

These categories follow the roadmap. Phases 1–7 now have implemented tests;
room-registry, membership, and command tests also pass, including three-client
text isolation, client controls, and disconnect/reconnect cleanup. The media-room
increment adds real UDP isolation across two rooms for audio, webcam frames, and
fragmented screen-sized payloads, rejection of forged room/sender identities,
fragment injection, registration without membership, and disconnect revocation.
A separate CLI test checks `--room ID`, malformed/missing rooms, and default
startup. These use synthetic media; hardware capture quality is not established.
Five-client room acceptance and opt-in membership notifications are now covered.
The five-client scenario also passed in an isolated container. Persistence remains
optional and unimplemented. See the root README for current feature
status. Keep tests for existing guarantees as features evolve, and update
assertions when an earlier protocol is deliberately replaced.

## Phase 5 live audio check

The normal CTest suite deliberately uses synthetic samples. That makes codec
and packet behavior repeatable, but it cannot prove that a real microphone and
speaker work. Use the real-client checklist below for hardware acceptance.
The separate loopback executable described here is optional troubleshooting,
not an additional required acceptance step.

Install the ALSA development package once:

```bash
sudo apt update
sudo apt install libasound2-dev
```

Build the loopback executable:

```bash
cmake -S . -B build -DENABLE_LIVE_AUDIO_DEMO=ON
cmake --build build --target live_audio_loopback
```

Run it with the default ALSA capture and playback devices:

```bash
./build/live_audio_loopback
```

The executable continuously captures 20 ms mono frames at 48 kHz, encodes
them with Opus, decodes them, and plays them back. Press `Ctrl-C` to stop. A
device name can be supplied when `default` is not appropriate:

```bash
./build/live_audio_loopback <capture-device> <playback-device>
```

List available ALSA devices with `arecord -l` and `aplay -l`. This is a local
capture/codec/playback check, separate from the implemented UDP forwarding and
multi-client playback paths. It does not establish LAN acceptance. Do not register this in
CTest because CI machines commonly have no sound hardware.

## Phase 5 real-client acceptance

This is the canonical local voice checklist. Use one Linux computer, headphones,
one voice-enabled server, and three real client processes in separate terminals.
Build using the [README voice instructions](../README.md#run-the-live-voice-client).
The automated suite must pass first. Synthetic tests do not establish hardware quality.

Start `./build-voice/communication_server` in one terminal, then run these
clients in three separate terminals:

```bash
./build-voice/communication_client 127.0.0.1 8080 Alice --voice default none
./build-voice/communication_client 127.0.0.1 8080 Bob --voice none default
./build-voice/communication_client 127.0.0.1 8080 Carol --voice none none
```

Alice captures the microphone, Bob plays received audio, and Carol exercises
an additional registered connection without opening audio hardware. Only one
process captures and one plays, avoiding competing hardware access. Use headphones
to prevent feedback. No containers or virtual machines are needed.

- [ ] All three clients connect and register voice successfully.
- [ ] Speaking into Alice's microphone is audible through Bob without persistent distortion.
- [ ] Text from each terminal reaches the other clients while voice continues.
- [ ] Alice's `/mute` stops transmission; a second `/mute` resumes it.
- [ ] Quit Bob, then reconnect him with the same command; audio resumes and the server stays up.
- [ ] Quit Alice and Bob, then restart Alice as `--voice none default` and Bob as
      `--voice default none`; speech now travels from Bob to Alice.
- [ ] Quit all clients and stop the server; no application processes remain.

Record the date, source commit, Linux/audio environment, selected devices,
each checklist result, and any distortion, delay, or failure. Leave unchecked
items pending; instructions alone are not verification.

The existing [local demo script](../tests/scripts/phase5_local_voice_demo.sh)
is an optional quick listening check. Its background clients do not expose
interactive text/mute controls, so it does not replace this checklist.

| Evidence | Current recorded status |
| --- | --- |
| Local voice | Earlier two-client capture/playback/mute checks documented; this consolidated three-client checklist has not been recorded as completed |
| Virtual-network voice | Docker build and three-client bridge run, including disconnect/reconnect and revocation, passed 2026-12-02 |
| Physical LAN voice | Optional and unverified |

This local milestone permits moving on to rooms while keeping physical LAN
verification explicit. It does not establish simultaneous multi-microphone
mixing on real devices, Wi-Fi behavior, or compatibility with other computers.

## Client TCP framing regression

`phase8_client_stream_test` exercises a partial room response split across receive
timeouts, coalesced/empty/CRLF frames, zero and negative timeouts, EOF, and
reconnect buffer cleanup. `phase8_client_deadline_test` uses a controlled byte
trickle to verify one timeout per call rather than per byte. Both use real local
TCP sockets and C++ test code; no external server or hardware is required.

The `phase8_client_registration*` cases add interleaved chat/membership events,
strict voice/video READY validation, and a single registration deadline. They
use a C++ local socket peer and retain deferred messages for the public receive
API, including failure and reconnect cases.

## Phase 8 real-device room acceptance

Use the voice/Wayland-enabled build and headphones. Keep this checklist unchecked
until someone has observed the result on the actual devices. Build and run the
synthetic tests first:

```bash
cmake -S . -B build-phase8-media -DBUILD_TESTING=ON -DENABLE_LIVE_AUDIO_CLIENT=ON -DENABLE_WAYLAND_SCREEN_CAPTURE=ON
cmake --build build-phase8-media --parallel 4
ctest --test-dir build-phase8-media --output-on-failure
```

Start `./build-phase8-media/communication_server`, then start Alice with
`--voice default none` and Bob with `--voice none default` using the same client
commands as the Phase 5 checklist, substituting `build-phase8-media` as the build
directory. Create `gaming` using `/create gaming` and confirm its ID with `/rooms`.

- [ ] Speech reaches Bob in general; text and `/watch` events also work.
- [ ] Alice switches to gaming; Bob in general no longer hears her.
- [ ] Bob switches to gaming; speech resumes after registration.
- [ ] Alice mutes, switches rooms, and Bob follows; mute remains active until toggled.
- [ ] Alice leaves; capture stops. Rejoining resumes audio in the selected room.
- [ ] Repeat with webcam capture and with screen sharing; accept portal prompts
      when screen capture restarts. Viewers in the other room must receive no frames.
- [ ] Disconnect/reconnect both clients, then quit; devices and processes are released.

Record the source commit, date, devices, desktop/session type, and each observed
result. This checklist is a procedure, not evidence of a hardware pass.

For webcam/screen room checks, the receiving viewer can select an existing room
before media registration. Replace `2` with the ID shown by `/rooms`:

```bash
./build-phase8-media/phase6_video_receive_smoke 127.0.0.1 8080 Viewer 0 --room 2 --stdout-mjpeg | ffplay -fflags nobuffer -f mjpeg -i -
```

Keep one viewer in general and another in gaming. Start the sender with `--video`
or `--screen-share`, then switch it between rooms. Only the matching viewer
should receive new frames; a stopped stream may leave the last image visible.
The viewer prints room diagnostics to stderr so its MJPEG stdout stays usable.
