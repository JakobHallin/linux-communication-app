# Phase 5 — Group Voice

**Version:** 0.5 · **Status:** In Progress · **Prerequisite:** Phase 4 (LAN Text Chat) · **MVP milestone**

[Roadmap](../PLAN.md) · [Testing strategy](../TEST_PLAN.md) · [README](../../README.md)

## Goal

Support group voice in the shared chat session. Verify it on one computer with
automated localhost tests, a separate-IP synthetic scenario, and native
microphone/headphone checks. Three-to-five-user physical LAN testing is optional.

**In scope:** capture/playback, codec, UDP-based transport, sender-to-session association, server forwarding, multiple streams, mute, jitter and packet-loss handling. **Out of scope:** webcam video, screen sharing, internet NAT traversal unless LAN tests demonstrate a need.

### Current acceptance scope

The immediate milestone is the [single-computer voice checklist](../TEST_PLAN.md#phase-5-real-client-acceptance).
It uses three native client processes and real audio hardware. Earlier local
two-client checks are documented; the consolidated checklist is pending.
Automated localhost tests remain the default. An opt-in separate-IP synthetic voice/text scenario passed its Docker build and bridge run on 2026-11-28;
see the test suite guide for its launcher. Physical LAN
acceptance is optional and unverified, and does not block starting rooms.
The physical LAN runbook below describes additional optional verification.

## Target media flow

```mermaid
flowchart LR
    M[Microphone / capture] --> E[Audio encoder]
    E --> U[UDP-based transport]
    U --> S[Server: verify session]
    S --> F[Forward to other group members]
    F --> D[Receiver: jitter buffer / decoder]
    D --> O[Speakers]
```

The implemented transport is UDP with Opus audio and ALSA device access.

## Build in this order (Red → Green → Refactor)

| Step | Behavior / implementation | New test first |
| --- | --- | --- |
| 5.1 | Choose audio API, codec, packet format, and latency target | Document compatibility and codec round-trip acceptance |
| 5.2 | Capture and encode local microphone audio | Synthetic samples encode/decode; manual device check |
| 5.3 | Add UDP I/O and authenticate/associate media session | Reject unassociated or unauthorized media packets |
| 5.4 | Forward packets to group participants | Fake recipient set excludes sender/nonmembers |
| 5.5 | Receive/play multiple independent audio streams | Deterministic fake-source tests |
| 5.6 | Implement mute and basic jitter/loss tolerance | Mute, reorder, loss, and stream stop tests |
| 5.7 | Verify voice end to end on one computer | Localhost regression, separate-IP synthetic scenario, and manual audio checklist; physical LAN optional |

The tests through 5.6 are protocol and media-component tests. They may use
synthetic audio or test sockets. The local acceptance milestone additionally
uses the real `communication_client` executable with voice enabled, following
the linked checklist. Loopback and test harnesses alone do not establish it.

## Initial media contract

The first implementation targets Opus-encoded, mono voice frames at 48 kHz
with a 20 ms audio duration and a 32 kbps target bitrate. The server forwards
encoded frames and does not mix them. Media uses UDP because occasional packet loss is preferable to
blocking later audio behind an old packet.

Each packet uses a small versioned header containing:

- protocol magic and version;
- session identifier;
- sender identifier;
- monotonically increasing sequence number; and
- encoded payload length followed by the Opus payload.

The complete packet is limited to 1,200 bytes so it remains below the usual
Ethernet path-MTU budget. The packet serializer/deserializer is tested before
adding capture devices, codecs, or network sockets.

The codec test requires the Opus development package on the host:

```bash
sudo apt update
sudo apt install libopus-dev
```

The Docker builder installs the equivalent `libopus-dev` package and the
runtime image carries `libopus0`.

### Manual real-device audio check

The synthetic codec test is automated; it does not prove that Linux can open
the selected microphone and speaker. Build the optional ALSA loopback after
installing the ALSA development package:

```bash
sudo apt install libasound2-dev
cmake -S . -B build -DENABLE_LIVE_AUDIO_DEMO=ON
cmake --build build --target live_audio_loopback
./build/live_audio_loopback
```

This gives the audible path `microphone -> Opus encode/decode -> speaker`.
Press `Ctrl-C` to stop. It is intentionally a manual check rather than a
CTest test because build agents often have no physical audio devices. The
actual network voice check remains step 5.7.

### Phase 5.3 progress

Before accepting a UDP media datagram, the server-side media layer must verify
that its session and sender are associated. `AudioSessionRegistry` now covers
that first security behavior: unregistered sessions, wrong senders, and
revoked senders are rejected by
`tests/unit/phase5_audio_session_test.cpp`. The real UDP receive path is now
covered by `tests/integration/phase5_udp_transport_test.cpp`: it rejects an
unassociated datagram and accepts a datagram after its sender is registered.
That same test now verifies Phase 5.4 forwarding: an authorized packet reaches
other members of the same session, excludes its sender, and does not reach a
different session.

Phase 5.5 now has a deterministic client-side mixer test in
`tests/unit/phase5_multi_stream_mixer_test.cpp`. It accepts independent decoded
frames by sender, mixes active streams without clipping, removes stopped
streams, and outputs silence when no streams remain. The optional unified
voice client connects received UDP frames to decoding, mixing, and ALSA playback.
The loopback executable remains an optional device troubleshooting tool.

Phase 5.6 now has `AudioJitterBuffer` and mute coverage in
`tests/unit/phase5_audio_resilience_test.cpp`. Out-of-order frames are emitted
in sequence order, a missing frame becomes a silent concealment frame, invalid
frames are rejected, and muted senders are excluded from the mix.

The automated Phase 5.7 precursor is
`tests/integration/phase5_voice_e2e_test.cpp`. It sends a real Opus-encoded
frame through localhost UDP, authorizes and forwards it, decodes it at the
receiver, and submits it to the mixer. Manual local acceptance and future
physical LAN acceptance are recorded separately.

Client implementation now starts with
`client/include/audio/audio_client_session.h` and
`tests/unit/phase5_audio_client_session_test.cpp`. The session owns the media
identity, sequence numbers, and mute decision before packets are sent. The
optional `communication_client` voice build now connects this session to
ALSA capture, Opus encoding, the UDP transport, decoding, per-sender jitter
buffers, mixing, and ALSA playback while retaining the TCP text/control
channel from Phase 4. Voice remains disabled in the default client build for CI
and machines without audio development packages.

The first registration contract is now tested by
`tests/unit/phase5_voice_registration_test.cpp` and
`tests/integration/phase5_voice_registration_integration_test.cpp`:
the client sends `VOICE_PORT <port>` over TCP and receives
`VOICE_READY <session> <sender> <media-port>` after the normal text handshake.
The server now associates the registered endpoint with the live UDP relay and
forwards a real authorized datagram to another registered client. Remaining
local verification follows the canonical checklist; multi-machine LAN and
broader device/network failure acceptance remain deferred.

The local two-client hardware check is now successful when using shared ALSA
devices and headphones. Microphone capture, Opus transport, playback, and the
`/mute` control have been manually verified in earlier checks. This historical
result does not complete the consolidated checklist on the current checkout.

An optional quick listening check is available with
`tests/scripts/phase5_local_voice_demo.sh`. It starts three real application
clients on one host, uses the desktop default ALSA devices, leaves one client microphone-only,
runs one client as playback-only, and runs one client as fully muted with both
microphone and playback disabled. This validates local participant registration,
UDP forwarding and playback. Its background clients do not expose interactive
text or mute controls; use the linked acceptance checklist to verify those
behaviors and reconnect handling.

### Optional physical LAN acceptance runbook

1. Build the voice-enabled targets on the server and each client machine.
2. On the server machine, run `./build-voice/communication_server`. Record the
   UDP audio relay port printed at startup.
3. Allow TCP port `8080` and the printed UDP relay port through the server
   machine's firewall.
4. Find the server machine's LAN address, for example with `hostname -I`.
5. On three to five client machines, run the client with the server address:

   ```bash
   ./build-voice/communication_client SERVER_LAN_IP 8080 Alice --voice default default
   ```

   Use a different display name on each machine and use headphones during the
   test. On a machine running multiple clients, use shared ALSA devices such as
   `plug:dsnoop:0 plug:dmix:0` instead.
6. Verify that text messages arrive, each participant can speak and hear other
   participants, `/mute` stops microphone transmission, and a client can leave
   without stopping the remaining session.

`tests/integration/phase5_unified_text_client_test.cpp` now verifies the
client-side TCP layer against the real server: two client sessions connect,
complete the display-name handshake, and exchange a text message. The client
executable now uses this session class for the manual unified text-and-voice
run.

## File ownership

| Area | Location |
| --- | --- |
| Media packet definitions | `common/` |
| UDP media transport and forwarding | `server/` |
| Capture, codec, playback, jitter buffer | `client/` |
| Synthetic audio/fake devices | `tests/mocks/`, `tests/unit/` |
| Real multi-client network checks | `tests/integration/`, `tests/scripts/` |

For the initial server, forward encoded streams rather than mixing audio on the server unless measurements show that mixing is necessary.

## Optional physical LAN acceptance criteria

- Three to five real application clients can speak and hear other participants simultaneously.
- The application client captures, sends, receives, decodes, mixes, and plays voice.
- Muting stops microphone transmission.
- Loss/disconnects do not crash the server or clients.
- Only valid group participants receive voice packets.
- Automated audio/transport tests pass; physical audio devices are checked manually.
- All earlier regression tests remain green.

## Audio transport restart regression

Two C++ socket regressions added on 2026-11-29 first failed because closing and
reopening the audio transport retained sender authorization and recipient
endpoints. Closing now clears both registries. The tests separately check that
old senders are rejected and that registering a sender again does not restore
old recipients. Both scenarios also verify that fresh participant registration
restores receive/forward delivery; repeated close calls remain safe.

Verification on 2026-11-29: configured the automated-tests preset, completed the
full default build, and passed all **53 CTest tests**. These checks used local
sockets and synthetic payloads; no audio hardware acceptance was performed.

## Independent playback streams

The live client's playback loop previously shared one stateful Opus decoder
across remote senders and retained their jitter buffers until playback stopped.
`AudioPlaybackStreams` now owns a decoder and jitter buffer per sender, mixes
only the current playback frames, and removes a stream after two seconds with
no accepted audio. Expiry runs on receive and on the regular playback tick, so
queued stale audio is discarded even when no new packets arrive. A returning
sender receives fresh codec and sequence state.

The component retains at most 16 remote senders. Existing streams can continue
at capacity; a new sender must wait for a slot. Invalid audio does not refresh
inactivity. Sender state and per-sender queues are bounded (see below); this
does not replace media endpoint authentication or packet-loss quality testing.

Three hardware-free C++ regressions first failed with the original shared
codec/no-cleanup behavior. They compare two interleaved Opus streams against
independent reference decoders, check stale-queue removal and sender restart,
and check capacity and inactivity recovery using a controlled clock.

Verification on 2026-12-02: the full default build succeeded and all three new
playback tests passed. Reconfigured the automated-tests build with
`-DENABLE_LIVE_AUDIO_CLIENT=ON`, completed the full build, and passed all **64
CTest tests**, including the real-client voice room-switch check. Tests used
synthetic Opus data and disabled devices; no microphone or speaker was opened.

## Bounded jitter queues and gap recovery

Each sender's jitter buffer retains at most 50 decoded frames (one second of
20 ms audio). At capacity it rejects incoming packets and keeps queued audio;
consuming a frame frees a slot. Duplicate sequences are rejected without
replacing the queued frame. The playback component checks sequence admission
before Opus decoding so rejected late/duplicate/full-queue packets do not
advance decoder state or refresh stream inactivity.

Missing runs of up to five frames retain silence concealment. For larger gaps,
the next playback tick resumes at the earliest queued frame instead of emitting
potentially millions of silent frames. This is a fixed recovery policy, not an
adaptive jitter controller; audible quality under real packet loss remains a
manual acceptance concern.

Three new C++ regressions first failed for queue capacity, large-gap recovery,
and duplicate replacement. An extended reference-decoder test then exposed
that rejected late packets still altered decoder state; checking admission
before decoding fixes that regression too.

Verification on 2026-12-02: configured the automated-tests preset with
`-DENABLE_LIVE_AUDIO_CLIENT=ON`, completed the full build, and passed all **67
CTest tests**. The checks include capacity reuse, the five-frame concealment
boundary, stale packet rejection after resynchronization, and independent
reference decoding despite late duplicates. No audio devices were opened.

## Voice relay receive boundary

The live playback loop now uses a shared, hardware-free packet receiver that
checks both the server IPv4 address and its registered UDP media port before
parsing audio. It preserves session and self-sender checks, rejects malformed
packets, and uses `MSG_TRUNC` to reject oversized datagrams instead of accepting
a valid-looking 1200-byte prefix. Maximum-size valid datagrams remain accepted.
The playback loop consumes at most one packet per iteration before checking its
playback deadline, rather than draining an indefinitely busy socket.

Four C++ socket cases exercise a different source port, a different loopback
address using the same port, an oversized datagram, and existing identity/body
validation. The first three failed against the original receive behavior; the
identity control passed. Every scenario verifies that legitimate relay audio
still arrives after rejected traffic. These endpoint checks do not provide
cryptographic authentication or protect against forged source addresses.

Verification completed on 2026-12-03: the first full run passed all four new
receive cases but exposed an interrupted `io_uring` wait in the five-client
test. After adding a failing interruption regression and fixing the server
retry path, the full voice-enabled build and all **72 CTest tests** passed.
No capture or playback devices were opened.
