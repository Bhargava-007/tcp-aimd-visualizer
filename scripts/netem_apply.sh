#!/usr/bin/env bash
# Apply symmetric delay (half each direction so RTT = delay_ms), packet loss,
# and bottleneck bandwidth shaping (tbf) on veth-snd / veth-rcv.
#
# Usage: netem_apply.sh <delay_ms> <loss_pct> <bw_mbit>
#
# sudo commands used:
#   sudo modprobe sch_netem
#   sudo modprobe sch_tbf
#   sudo ip netns exec <ns> tc qdisc ...

set -euo pipefail

if [[ $# -ne 3 ]]; then
    echo "Usage: $0 <delay_ms> <loss_pct> <bw_mbit>" >&2
    exit 1
fi

DELAY_MS="$1"
LOSS_PCT="$2"
BW_MBIT="$3"

# Ensure kernel qdisc modules are loaded if modular.
sudo modprobe sch_netem 2>/dev/null || true
sudo modprobe sch_tbf 2>/dev/null || true

# Clear existing qdiscs on both ends.
sudo ip netns exec tav-snd tc qdisc del dev veth-snd root 2>/dev/null || true
sudo ip netns exec tav-rcv tc qdisc del dev veth-rcv root 2>/dev/null || true

# Split RTT symmetrically: half on sender egress, half on receiver egress.
HALF_DELAY_MS=$(awk -v d="$DELAY_MS" 'BEGIN { printf "%.3f", d / 2.0 }')

# Size queue limit to ~1x BDP (minimum 64 KiB / 45 packets) so the bottleneck
# queue fills and drops cleanly, producing a visible AIMD cwnd sawtooth.
BDP_BYTES=$(awk -v bw="$BW_MBIT" -v d="$DELAY_MS" \
    'BEGIN { b = int(bw * 125.0 * d); if (b < 65536) b = 65536; print b }')
BDP_PKTS=$(awk -v b="$BDP_BYTES" \
    'BEGIN { p = int(b / 1448); if (p < 45) p = 45; print p }')
BURST_BYTES=32768

# Sender side: TBF rate limiter at root, netem delay + loss as child qdisc
# with bounded packet limit so netem does not buffer 1000 packets.
sudo ip netns exec tav-snd tc qdisc add dev veth-snd root handle 1: \
    tbf rate "${BW_MBIT}mbit" burst "${BURST_BYTES}" limit "${BDP_BYTES}"

if awk -v l="$LOSS_PCT" 'BEGIN { exit !(l > 0) }'; then
    sudo ip netns exec tav-snd tc qdisc add dev veth-snd parent 1:1 handle 10: \
        netem limit "${BDP_PKTS}" delay "${HALF_DELAY_MS}ms" loss "${LOSS_PCT}%"
else
    sudo ip netns exec tav-snd tc qdisc add dev veth-snd parent 1:1 handle 10: \
        netem limit "${BDP_PKTS}" delay "${HALF_DELAY_MS}ms"
fi

# Receiver side: symmetric return-path delay for ACKs.
if awk -v d="$DELAY_MS" 'BEGIN { exit !(d > 0) }'; then
    sudo ip netns exec tav-rcv tc qdisc add dev veth-rcv root handle 1: \
        netem delay "${HALF_DELAY_MS}ms"
fi

echo "=== tav-snd tc qdisc ==="
sudo ip netns exec tav-snd tc qdisc show dev veth-snd
echo "=== tav-rcv tc qdisc ==="
sudo ip netns exec tav-rcv tc qdisc show dev veth-rcv
