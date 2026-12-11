# Tests

## Build and test independently of an editor

The build and automated tests use CMake and CTest directly. VS Code and its
extensions are optional; no editor configuration is required.

Configure, then complete the default build with `BUILD_TESTING` enabled before
running tests; see the root [build instructions](../README.md#build-test-and-run-from-a-clean-checkout).
The default build compiles the server, client, and test executables together.
CTest only runs existing executables; it does not build them. A server-only or
client-only build is insufficient. If the build fails, stop and resolve its
first error before running tests. **Unable to find executable** means a test
could not start because its binary is missing.

The supported workflow must allow a developer to configure from a clean source
checkout, build, run automated tests, and launch the server and client entirely
from a terminal on a supported Linux machine. Selecting a VS Code preset is
not a project prerequisite. Keep this workflow independent of editor state and
machine-specific build caches.

### Reporting verification results

- An editor extension or agent tool failure is a tooling failure, not evidence
  that the project failed to build or that a test failed.
- If configuration or test execution never started, report the run as
  **not executed**, including the tooling error. Do not ask users to configure
  an editor as though it were required to build this project.
- A previous passing test log is historical evidence, not verification of the
  current source or a clean rebuild.
- After removing generated builds, report a clean rebuild as verified only
  after fresh configuration, compilation, and test execution succeed. Report
  program startup separately if it was checked.

### Automated-test preset

The root [CMakePresets.json](../CMakePresets.json) defines an `automated-tests`
workflow preset that configures, builds, and runs the automated suite in
`build-tests/`. It requires CMake 3.25 or newer, Make, a C++20 compiler, and the
liburing, Opus, and JPEG development libraries on Linux. The runtime environment
must permit `io_uring` and local TCP/UDP sockets for integration tests.

This preset disables hardware-dependent features and container tests. Manual
audio, camera, screen-capture, and container acceptance checks remain separate.

For routine automated verification, use this preset as the shared configuration.
The optional VS Code tasks configure, build, and test the same preset in order.
For voice hardware acceptance, use the single
[local voice checklist](../docs/TEST_PLAN.md#phase-5-real-client-acceptance);
the testing plan also scopes a separate-IP virtual-network scenario using
synthetic audio (including disconnect/reconnect, verified 2026-12-02). Physical LAN checks are optional
and recorded separately.

The preset uses `build-tests/`, while the root README's explicit build steps
use `build/`. Both are supported; run tests against the same directory that you
just configured and built. Do not use results from an older build directory
as verification of a new build.

Local automated integration tests create their own servers on ephemeral ports;
you do not need to launch `communication_server` first. The opt-in container
tests are the exception: they require an externally running server as described
in [Phase 4](../docs/phases/PHASE_04.md).

## Virtual-network voice check

The opt-in [launcher](scripts/phase5_virtual_network.sh) runs the real server and
three [synthetic protocol peers](manual/phase5_network_peer.cpp) in separate
containers on an internal Docker bridge. No host ports or audio devices are
exposed. Alice and Bob send Opus tones; Carol receives and mixes both. All
participants also exchange TCP text. These peers reuse production protocol,
codec, mixer, and text-client code; they are not the hardware voice executable.

Build the `network-demo` target of the root Dockerfile, using image tag
`communication-network-demo`, then run `./tests/scripts/phase5_virtual_network.sh`
from the project root. `NETWORK_TEST_IMAGE` overrides the image tag. Docker
access, GNU `timeout`, and a host kernel permitting `io_uring` are required.
The launcher applies the existing seccomp profile to the server, prints the
container IPs and peer results, and removes its containers/network on exit.

This is separate from default CTest. The Docker image build and extended
three-peer scenario passed on 2026-12-02. After the initial exchange, Alice
disconnects while Bob and Carol continue text/audio. The peers check that her
old identity cannot send or receive audio, then reconnect her and verify a new
identity restores delivery while the old identity remains rejected.

A disposable shared directory coordinates stages and identities; application
traffic still uses real TCP/UDP across distinct container IPs. The peers wait
for server disconnect notifications before exercising revocation. Each stage
has a deadline, and the launcher removes containers, network, and stage files
on success or failure. A negative-control image with disconnect revocation
disabled failed the sender and recipient checks. This does not establish
hardware audio quality or physical LAN behavior.

## What a passing suite establishes

Automated tests cover the implemented scenarios: protocol validation, codecs,
framing, component lifecycle, and real local TCP/UDP exchanges. Synthetic media
tests do not require a microphone, webcam, or graphical desktop. Manual smoke
executables may be built alongside the suite without being registered as tests.

A passing suite does not establish live device quality, multi-machine LAN
behavior, or performance under sustained load. Record those acceptance checks
separately, including the environment and any remaining limitations. The
current suite is not a complete security audit. Server media registration now
checks UDP source endpoints, including each video fragment. Video reassembly
validates fragment sizes and caps pending frames at 16 overall and four per
(session, sender) pair. Cryptographic sender authentication and sustained-load
performance remain outside the verified guarantees.

## Test organization

Tests are grouped by how they run. Phase prefixes connect each scenario to
the project roadmap; executable names and CTest labels retain those prefixes.

Phase numbers record where a behavior was introduced; they do not freeze old
protocols. When a feature deliberately replaces an earlier contract, update or
retire the superseded assertions and retain the guarantees that still apply.
For example, the Phase 2 asynchronous round-trip test now uses the current
`NAME`/`WELCOME` handshake. Raw echo was a stepping stone and is no longer part
of the server protocol. Connection, ordering, and cleanup regressions remain.

The server buffers incomplete newline-delimited frames without replying. A
complete valid `NAME` frame receives `WELCOME`; a complete invalid first frame
closes the connection. Handshake tests cover splits inside the command prefix
as well as the display name, without relying on TCP preserving write boundaries.

| Directory | Purpose |
| --- | --- |
| `unit/` | Protocol, codec, and component behavior without a running server |
| `integration/` | Real socket and application interactions |
| `manual/` | Hardware and desktop checks requiring a person or local devices |
| `scripts/` | Shell scenarios and local demos |
| `support/` | Shared checks and test infrastructure, with no production dependencies on it |

Use `phaseN_behavior_test.cpp` for automated scenarios, directly within their
test category. Keep manual smoke checks separate from automated CTest tests.
CTest labels identify the category and phase; container tests additionally
carry the `container` label and require explicit enablement. Automated tests
have a 30-second process timeout as a final guard against blocking calls.

## Checks and shared setup

Architecture-focused tests use the `architecture` CTest label. Socket-free
[application tests](unit/server_application_test.cpp) check room/chat decisions,
media lifecycle effects and recursive disconnect ordering. The
[CLI tests](unit/client_cli_test.cpp) cover argument and command rules, and
[media policy tests](unit/media_routing_test.cpp) cover endpoint identity and
recipient selection without opening sockets. The
[I/O lifetime scenarios](integration/server_io_lifetime_test.cpp) exercise idle
shutdown and injected accept/receive/send submission failures against the real
server. Run these with the full existing regression suite; source review or a
passing subset does not establish lifecycle equivalence. Current boundaries are
recorded in the [current architecture](../docs/ARCHITECTURE.md#deliberate-choices-and-remaining-work).

Use [TEST_CHECK](support/check.h) for checks that report the source location
and failed expression. It evaluates the expression once in every build type,
including Release. Do not use standard `assert()` for test checks or setup:
`NDEBUG` removes the whole expression, including calls with side effects.
`TEST_CHECK` exits the test process on failure, matching the standalone test
executable model; it does not unwind the stack.

The local Phase 1–4 TCP scenarios use [TCP support](support/tcp_test_support.h) for
socket ownership, server shutdown, interrupted sends, complete-line reads,
and deadline-based waits. `require` and `expectLine` throw descriptive failures;
`run` catches them after local socket and server owners have cleaned up.
Prefer these helpers when adding TCP scenarios instead of copying low-level
socket loops. Keep scenario-specific behavior in the test itself.

Use ephemeral ports for local servers, wait for observable state rather than
fixed sleeps, and include the scenario step in failure messages. A receive
timeout applies to the whole line rather than restarting for every byte.

The [testing plan](../docs/TEST_PLAN.md) describes coverage and manual acceptance.

## Five-client room acceptance

`phase8_five_client_test` is part of default CTest. It keeps five connections in
two rooms and checks text, audio, webcam, and fragmented screen-sized frames,
then repeats after switching and reconnecting. It drains each publication and
does not establish UDP burst capacity or sustained media performance.

To run the same server/client scenario inside one isolated Linux container:

```bash
docker build --target room-acceptance -t communication-room-acceptance .
docker run --rm --network none --security-opt seccomp=./docker/seccomp-io-uring.json communication-room-acceptance
```

No host ports or hardware devices are exposed. This verifies in-container room
behavior, separately from the Phase 5 bridge scenario and physical LAN checks.
