#!/usr/bin/env bash
# Set up network namespaces tav-snd (10.10.0.1/24) and tav-rcv (10.10.0.2/24)
# connected by a veth pair (veth-snd <-> veth-rcv).
#
# sudo commands used:
#   sudo ip netns del <ns>
#   sudo ip link del <dev>
#   sudo ip netns add <ns>
#   sudo ip link add veth-snd type veth peer name veth-rcv
#   sudo ip link set <dev> netns <ns>
#   sudo ip netns exec <ns> ip addr add ...
#   sudo ip netns exec <ns> ip link set ... up

set -euo pipefail

if [[ $# -ne 0 ]]; then
    echo "Usage: $0" >&2
    exit 1
fi

# Tear down any stale namespaces or veth devices first (idempotent).
sudo ip netns del tav-snd 2>/dev/null || true
sudo ip netns del tav-rcv 2>/dev/null || true
sudo ip link del veth-snd 2>/dev/null || true
sudo ip link del veth-rcv 2>/dev/null || true

sudo ip netns add tav-snd
sudo ip netns add tav-rcv

sudo ip link add veth-snd type veth peer name veth-rcv
sudo ip link set veth-snd netns tav-snd
sudo ip link set veth-rcv netns tav-rcv

sudo ip netns exec tav-snd ip link set lo up
sudo ip netns exec tav-rcv ip link set lo up

sudo ip netns exec tav-snd ip addr add 10.10.0.1/24 dev veth-snd
sudo ip netns exec tav-rcv ip addr add 10.10.0.2/24 dev veth-rcv

sudo ip netns exec tav-snd ip link set veth-snd up
sudo ip netns exec tav-rcv ip link set veth-rcv up

echo "Namespaces tav-snd (10.10.0.1) and tav-rcv (10.10.0.2) ready."
