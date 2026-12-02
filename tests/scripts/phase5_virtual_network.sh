#!/usr/bin/env bash
set -euo pipefail
ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
IMAGE="${NETWORK_TEST_IMAGE:-communication-network-demo}"
RUN_ID="communication-net-$$-${RANDOM}"
NETWORK="${RUN_ID}"
SERVER="${RUN_ID}-server"
NAMES=("${SERVER}" "${RUN_ID}-Alice" "${RUN_ID}-Bob" "${RUN_ID}-Carol")
STAGE_ROOT="$(mktemp -d)"
cleanup() {
    local status=$?
    trap - EXIT
    if (( status != 0 )); then
        for name in "${NAMES[@]}"; do docker logs "${name}" 2>/dev/null || true; done
    fi
    docker rm -f "${NAMES[@]}" >/dev/null 2>&1 || true
    docker network rm "${NETWORK}" >/dev/null 2>&1 || true
    rm -rf "${STAGE_ROOT}"
    exit "${status}"
}
trap cleanup EXIT
command -v docker >/dev/null || { echo 'Docker is required' >&2; exit 1; }
docker image inspect "${IMAGE}" >/dev/null || {
    echo 'Build the network-demo Docker target first; see tests/README.md.' >&2
    exit 1
}
trap 'exit 130' INT
trap 'exit 143' TERM
mkdir "${STAGE_ROOT}/stages"
# Only this disposable child directory is writable by the non-root peers.
chmod 777 "${STAGE_ROOT}/stages"
docker network create --internal "${NETWORK}" >/dev/null
docker run -d --name "${SERVER}" --network "${NETWORK}" \
    --security-opt "seccomp=${ROOT_DIR}/docker/seccomp-io-uring.json" \
    "${IMAGE}" >/dev/null
ready=false
for ((attempt=0; attempt<100; ++attempt)); do
    if docker logs "${SERVER}" 2>&1 | grep -q 'Video UDP relay listening'; then
        ready=true
        break
    fi
    [[ "$(docker inspect -f '{{.State.Running}}' "${SERVER}")" == true ]] || break
    sleep 0.1
done
[[ "${ready}" == true ]] || { echo 'Server readiness failed' >&2; exit 1; }
SERVER_IP="$(docker inspect -f '{{range .NetworkSettings.Networks}}{{.IPAddress}}{{end}}' "${SERVER}")"
for role in Alice Bob Carol; do
    docker run -d --name "${RUN_ID}-${role}" --network "${NETWORK}" \
        --mount "type=bind,src=${STAGE_ROOT}/stages,dst=/stages" \
        --entrypoint /usr/local/bin/phase5_network_peer \
        "${IMAGE}" "${SERVER_IP}" "${role}" /stages >/dev/null
done
for name in "${NAMES[@]}"; do
    docker inspect -f '{{.Name}} {{range .NetworkSettings.Networks}}{{.IPAddress}}{{end}}' "${name}"
done
failed=0
for role in Alice Bob Carol; do
    name="${RUN_ID}-${role}"
    # The peer bounds its own run; timeout also bounds container failure/hangs.
    status="$(timeout 90 docker wait "${name}")"
    docker logs "${name}"
    [[ "${status}" == 0 ]] || failed=1
    docker logs "${name}" | grep -q 'PASS disconnect, revoked sender/recipient, continuing text/audio, reconnect new identity' || failed=1
done
[[ "${failed}" == 0 ]] || exit 1
echo 'PASS: separate-IP synthetic voice/text, disconnect revocation, continued traffic, and reconnect. Physical audio remains a separate check.'
