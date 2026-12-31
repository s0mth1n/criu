#!/bin/sh
# A connection whose peer did not negotiate window scaling must still move
# data at full speed after restore. CRIU raises the socket buffers to
# INT_MAX / 2 before the connection is re-established, so the kernel picks a
# large window scale; if that scale is not cleared when the peer has no
# scaling, the peer reads our window field literally and may send a handful
# of bytes at a time.
#
# The test puts the client in a netns with tcp_window_scaling=0, measures how
# many round trips it completes in a few seconds, dumps and restores the
# server, and measures again.

set -e -u

CRIU=${1:-$(pwd)/../../criu/criu}
NS=tw-test
VETH=tw-veth
ADDR=10.99.0.1
PEER=10.99.0.2
PORT=12345
SECONDS=${SECONDS:-5}
MIN_RATIO=10

here=$(cd "$(dirname "$0")" && pwd)
peer="$here/tcp-window.py"

cleanup() {
	[ -n "${SRV_PID:-}" ] && kill "$SRV_PID" 2>/dev/null || true
	[ -n "${CLI_PID:-}" ] && kill "$CLI_PID" 2>/dev/null || true
	ip netns del "$NS" 2>/dev/null || true
	ip link del "$VETH" 2>/dev/null || true
	rm -rf "$IMGDIR" 2>/dev/null || true
}
trap cleanup EXIT

if [ "$(id -u)" != 0 ]; then
	echo "SKIP: needs root to create a netns and to dump a process"
	exit 0
fi

for tool in ip python3; do
	command -v $tool >/dev/null || { echo "SKIP: $tool is missing"; exit 0; }
done
[ -x "$CRIU" ] || { echo "FAIL: no criu binary at $CRIU"; exit 1; }

IMGDIR=$(mktemp -d)

ip netns add "$NS"
ip link add "$VETH" type veth peer name "${VETH}-p"
ip link set "${VETH}-p" netns "$NS"
ip addr add "$ADDR/24" dev "$VETH"
ip link set "$VETH" up
ip netns exec "$NS" ip addr add "$PEER/24" dev "${VETH}-p"
ip netns exec "$NS" ip link set "${VETH}-p" up
ip netns exec "$NS" ip link set lo up
# The point of the test: this peer never offers window scaling.
ip netns exec "$NS" sh -c 'echo 0 > /proc/sys/net/ipv4/tcp_window_scaling'

python3 "$peer" server --addr "$ADDR" --port "$PORT" > "$IMGDIR/server.log" 2>&1 &
SRV_PID=$!
for _ in $(seq 50); do
	grep -q ready "$IMGDIR/server.log" && break
	sleep 0.1
done
grep -q ready "$IMGDIR/server.log" || { echo "FAIL: server did not start"; cat "$IMGDIR/server.log"; exit 1; }

before=$(ip netns exec "$NS" python3 "$peer" client --addr "$ADDR" --port "$PORT" --seconds "$SECONDS")
echo "round trips before dump:    $before"

"$CRIU" dump -t "$SRV_PID" -D "$IMGDIR" -o dump.log -v4 --shell-job || {
	echo "FAIL: dump failed, see $IMGDIR/dump.log"
	exit 1
}
wait "$SRV_PID" 2>/dev/null || true
"$CRIU" restore -D "$IMGDIR" -o restore.log -v4 -d --shell-job || {
	echo "FAIL: restore failed, see $IMGDIR/restore.log"
	exit 1
}
sleep 1

after=$(ip netns exec "$NS" python3 "$peer" client --addr "$ADDR" --port "$PORT" --seconds "$SECONDS")
echo "round trips after restore:  $after"

if [ "$before" -lt "$MIN_RATIO" ]; then
	echo "FAIL: the baseline is too slow ($before), the test cannot judge"
	exit 1
fi
if [ "$after" -lt $((before / MIN_RATIO)) ]; then
	echo "FAIL: the window collapsed after restore ($before -> $after)"
	exit 1
fi

echo "PASS: $before -> $after round trips"
