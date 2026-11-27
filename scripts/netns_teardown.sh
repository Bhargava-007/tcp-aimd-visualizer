#!/usr/bin/env bash
# Tear down network namespaces tav-snd and tav-rcv.
#
# sudo commands used:
#   sudo ip netns del <ns>
#   sudo ip link del <dev>

set -euo pipefail

if [[ $# -ne 0 ]]; then
    echo "Usage: $0" >&2
    exit 1
fi

sudo ip netns del tav-snd 2>/dev/null || true
sudo ip netns del tav-rcv 2>/dev/null || true
sudo ip link del veth-snd 2>/dev/null || true
sudo ip link del veth-rcv 2>/dev/null || true

echo "Namespaces tav-snd and tav-rcv torn down."
