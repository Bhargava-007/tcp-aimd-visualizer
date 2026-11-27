#!/usr/bin/env bash
# Run a single experiment scenario defined in experiments/<scenario>.conf.
# Usage: run_experiment.sh <scenario> [--pcap] [--sample-ms N]
#
# sudo commands used:
#   sudo -n ip netns exec <ns> ...
#   sudo -n ip netns exec tav-rcv tcpdump ... -Z bhargav

set -euo pipefail

if [[ $# -lt 1 ]]; then
    echo "Usage: $0 <scenario> [--pcap] [--sample-ms N]" >&2
    exit 1
fi

SCENARIO="$1"
shift

CAPTURE_PCAP=0
SAMPLE_MS=20
while [[ $# -gt 0 ]]; do
    case "$1" in
        --pcap)
            CAPTURE_PCAP=1
            shift
            ;;
        --sample-ms)
            SAMPLE_MS="$2"
            shift 2
            ;;
        *)
            echo "Unknown option: $1" >&2
            exit 1
            ;;
    esac
done

CONF_FILE="experiments/${SCENARIO}.conf"
if [[ ! -f "$CONF_FILE" ]]; then
    echo "Scenario config not found: $CONF_FILE" >&2
    exit 1
fi

# shellcheck disable=SC1090
source "$CONF_FILE"

mkdir -p results/raw

RX_LOG="/tmp/tav_rx_${SCENARIO}_$$.log"
TX_LOG="/tmp/tav_tx_${SCENARIO}_$$.log"
RX_PID=""
TCPDUMP_RCV_PID=""
TCPDUMP_SND_PID=""

cleanup() {
    if [[ -n "$TCPDUMP_SND_PID" ]]; then
        sudo -n ip netns exec tav-snd kill -INT "$TCPDUMP_SND_PID" 2>/dev/null || true
        wait "$TCPDUMP_SND_PID" 2>/dev/null || true
    fi
    if [[ -n "$TCPDUMP_RCV_PID" ]]; then
        sudo -n ip netns exec tav-rcv kill -INT "$TCPDUMP_RCV_PID" 2>/dev/null || true
        wait "$TCPDUMP_RCV_PID" 2>/dev/null || true
    fi
    if [[ -n "$RX_PID" ]]; then
        kill "$RX_PID" 2>/dev/null || true
        wait "$RX_PID" 2>/dev/null || true
    fi
    ./scripts/netns_teardown.sh >/dev/null 2>&1 || true
    rm -f "$RX_LOG" "$TX_LOG"
}
trap cleanup EXIT

./scripts/netns_setup.sh >/dev/null
./scripts/netem_apply.sh "$DELAY_MS" "$LOSS_PCT" "$BW_MBIT" >/dev/null

PORT=5001
RX_TIMEOUT=$((DURATION + 35))

if [[ "$MODE" == "real" ]]; then
    RX_BIN="./build/receiver"
    TX_BIN="./build/sender"
elif [[ "$MODE" == "sim" ]]; then
    RX_BIN="./build/sim_receiver"
    TX_BIN="./build/sim_sender"
else
    echo "Invalid MODE: $MODE (expected real or sim)" >&2
    exit 1
fi

timeout "$RX_TIMEOUT" sudo -n ip netns exec tav-rcv sudo -u bhargav \
    "$RX_BIN" "$PORT" >"$RX_LOG" 2>&1 &
RX_PID=$!

if [[ "$CAPTURE_PCAP" -eq 1 ]]; then
    PCAP_SND_PATH="results/raw/${SCENARIO}_snd.pcap"
    PCAP_RCV_PATH="results/raw/${SCENARIO}_rcv.pcap"
    rm -f "$PCAP_SND_PATH" "$PCAP_RCV_PATH"
    timeout "$RX_TIMEOUT" sudo -n ip netns exec tav-snd \
        tcpdump -i veth-snd -nn -w "$PCAP_SND_PATH" -Z bhargav >/dev/null 2>&1 &
    TCPDUMP_SND_PID=$!
    timeout "$RX_TIMEOUT" sudo -n ip netns exec tav-rcv \
        tcpdump -i veth-rcv -nn -w "$PCAP_RCV_PATH" -Z bhargav >/dev/null 2>&1 &
    TCPDUMP_RCV_PID=$!
fi

sleep 0.3

TX_PIDS=()
: > "$TX_LOG"
for k in $(seq 1 "$FLOWS"); do
    LOG_CSV="results/raw/${SCENARIO}_flow${k}.csv"
    if [[ "$MODE" == "real" ]]; then
        sudo -n ip netns exec tav-snd sudo -u bhargav \
            "$TX_BIN" 10.10.0.2 "$PORT" 0 \
            --duration "$DURATION" --cc "$CC" --flow-id "$k" \
            --sample-ms "$SAMPLE_MS" --log "$LOG_CSV" >>"$TX_LOG" &
    else
        sudo -n ip netns exec tav-snd sudo -u bhargav \
            "$TX_BIN" 10.10.0.2 "$PORT" \
            --duration "$DURATION" --flow-id "$k" \
            --sample-ms "$SAMPLE_MS" --log "$LOG_CSV" >>"$TX_LOG" &
    fi
    TX_PIDS+=($!)
done

FAIL=0
for pid in "${TX_PIDS[@]}"; do
    if ! wait "$pid"; then
        FAIL=1
    fi
done

# Wait up to 30s for receiver to finish draining all FLOWS connections and print stats.
for _ in $(seq 1 300); do
    RX_COUNT=$(grep -c "Received [0-9]* bytes" "$RX_LOG" 2>/dev/null || true)
    if [[ "$RX_COUNT" -ge "$FLOWS" ]]; then
        break
    fi
    sleep 0.1
done
if [[ -n "$TCPDUMP_SND_PID" ]]; then
    sudo -n ip netns exec tav-snd kill -INT "$TCPDUMP_SND_PID" 2>/dev/null || true
    wait "$TCPDUMP_SND_PID" 2>/dev/null || true
    TCPDUMP_SND_PID=""
fi
if [[ -n "$TCPDUMP_RCV_PID" ]]; then
    sudo -n ip netns exec tav-rcv kill -INT "$TCPDUMP_RCV_PID" 2>/dev/null || true
    wait "$TCPDUMP_RCV_PID" 2>/dev/null || true
    TCPDUMP_RCV_PID=""
fi
kill "$RX_PID" 2>/dev/null || true
wait "$RX_PID" 2>/dev/null || true
RX_PID=""

if [[ "$FAIL" -ne 0 ]]; then
    echo "SUMMARY ${SCENARIO}: FAILED" >&2
    exit 1
fi

# Compute real throughput from receiver output (Received X bytes in Y ms),
# falling back to sender output if receiver did not log all flows.
THROUGHPUT_MBPS=$(awk '
    /Received [0-9]+ bytes/ {
        bytes += $2
        if (NF >= 6 && $5 ~ /^[0-9.]+$/) {
            if ($5 > max_ms) max_ms = $5
        }
    }
    END {
        if (bytes > 0 && max_ms > 0) {
            printf "%.3f", (bytes * 8.0) / (max_ms * 1000.0)
        } else if (bytes > 0) {
            printf "%.3f", (bytes * 8.0) / ('"$DURATION"' * 1000000.0)
        } else {
            printf "0.000"
        }
    }
' "$RX_LOG")

if [[ "$THROUGHPUT_MBPS" == "0.000" && -s "$TX_LOG" ]]; then
    THROUGHPUT_MBPS=$(awk '
        /(Sent|Sim sent) [0-9]+ bytes/ {
            for (i = 1; i <= NF; i++) {
                if ($i == "bytes") { b = $(i-1); bytes += b }
                if ($i == "ms") { t = $(i-1); if (t > max_ms) max_ms = t }
            }
        }
        END {
            if (bytes > 0 && max_ms > 0) {
                printf "%.3f", (bytes * 8.0) / (max_ms * 1000.0)
            } else {
                printf "0.000"
            }
        }
    ' "$TX_LOG")
fi

# Sum final retrans count across all flow CSVs.
RETRANS_TOTAL=0
for k in $(seq 1 "$FLOWS"); do
    LOG_CSV="results/raw/${SCENARIO}_flow${k}.csv"
    if [[ -f "$LOG_CSV" ]]; then
        R=$(awk -F, 'NR>1 {val=$7} END {print val+0}' "$LOG_CSV")
        RETRANS_TOTAL=$((RETRANS_TOTAL + R))
    fi
done

echo "SUMMARY ${SCENARIO}: delay=${DELAY_MS}ms loss=${LOSS_PCT}% bw=${BW_MBIT}Mbit flows=${FLOWS} cc=${CC} mode=${MODE} dur=${DURATION}s throughput=${THROUGHPUT_MBPS}Mbps retrans=${RETRANS_TOTAL}"
