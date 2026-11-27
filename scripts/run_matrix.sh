#!/usr/bin/env bash
# Run the full experiment matrix and write results/summary.csv.
# Continues if a run fails (retries once and records status).

set -euo pipefail

mkdir -p results

SUMMARY_CSV="results/summary.csv"
echo "scenario,delay_ms,loss_pct,bw_mbit,flows,cc,mode,duration_s,throughput_mbps,retrans_total,status" > "$SUMMARY_CSV"

SCENARIOS=()
# 1. 1-flow real Reno matrix (27 runs)
for loss in 0 1 5; do
    for delay in 10 50 100; do
        for bw in 5 10 50; do
            SCENARIOS+=("m_d${delay}_l${loss}_bw${bw}_f1_reno")
        done
    done
done

# 2. Multi-flow real Reno (6 runs)
for flows in 2 4; do
    for loss in 0 1 5; do
        SCENARIOS+=("m_d50_l${loss}_bw10_f${flows}_reno")
    done
done

# 3. Sim-mode counterparts (3 runs)
SCENARIOS+=("sim_baseline" "sim_loss1" "sim_loss5")

# 4. Reno vs Cubic baseline comparison (1 run; reno baseline is m_d50_l0_bw10_f1_reno)
SCENARIOS+=("baseline_cubic")

TOTAL=${#SCENARIOS[@]}
IDX=0
T_START=$(date +%s)

for sc in "${SCENARIOS[@]}"; do
    IDX=$((IDX + 1))
    # shellcheck disable=SC1090
    source "experiments/${sc}.conf"

    EXTRA_ARGS=()
    # Capture pcap on 1% loss 50ms/10Mbit scenario for Phase 6 validation.
    if [[ "$sc" == "m_d50_l1_bw10_f1_reno" ]]; then
        EXTRA_ARGS+=(--pcap)
    fi

    echo "[${IDX}/${TOTAL}] Running ${sc} (delay=${DELAY_MS}ms loss=${LOSS_PCT}% bw=${BW_MBIT}Mbit flows=${FLOWS} cc=${CC} mode=${MODE} dur=${DURATION}s)..."

    OUT=""
    STATUS="ok"
    if ! OUT=$(./scripts/run_experiment.sh "$sc" "${EXTRA_ARGS[@]}" 2>&1); then
        echo "  First attempt failed for ${sc}; retrying once..."
        if ! OUT=$(./scripts/run_experiment.sh "$sc" "${EXTRA_ARGS[@]}" 2>&1); then
            STATUS="failed"
        fi
    fi

    echo "  $OUT"

    TPUT="0.000"
    RETRANS="0"
    if [[ "$STATUS" == "ok" ]]; then
        TPUT=$(echo "$OUT" | sed -n 's/.*throughput=\([0-9.]*\)Mbps.*/\1/p')
        RETRANS=$(echo "$OUT" | sed -n 's/.*retrans=\([0-9]*\).*/\1/p')
        TPUT=${TPUT:-0.000}
        RETRANS=${RETRANS:-0}
    fi

    echo "${sc},${DELAY_MS},${LOSS_PCT},${BW_MBIT},${FLOWS},${CC},${MODE},${DURATION},${TPUT},${RETRANS},${STATUS}" >> "$SUMMARY_CSV"
done

T_END=$(date +%s)
ELAPSED=$((T_END - T_START))
echo "Matrix complete: ${TOTAL} scenarios in ${ELAPSED}s. Summary written to ${SUMMARY_CSV}."
