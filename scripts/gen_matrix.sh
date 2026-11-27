#!/usr/bin/env bash
# Generate named scenario configs and the full experiment matrix in experiments/.

set -euo pipefail

mkdir -p experiments

write_conf() {
    local name="$1"
    local delay="$2"
    local loss="$3"
    local bw="$4"
    local flows="$5"
    local cc="$6"
    local mode="$7"
    local dur="$8"
    cat > "experiments/${name}.conf" <<EOF
DELAY_MS=${delay}
LOSS_PCT=${loss}
BW_MBIT=${bw}
FLOWS=${flows}
CC=${cc}
MODE=${mode}
DURATION=${dur}
EOF
}

# Named reference scenarios
write_conf "baseline"      50  0 10 1 reno  real 15
write_conf "loss1"         50  1 10 1 reno  real 15
write_conf "loss5"         50  5 10 1 reno  real 15
write_conf "delay100"     100  0 10 1 reno  real 15
write_conf "bw5"           50  0  5 1 reno  real 15
write_conf "two_flows"     50  0 10 2 reno  real 30
write_conf "four_flows"    50  0 10 4 reno  real 30
write_conf "sim_baseline"  50  0 10 1 reno  sim  15
write_conf "sim_loss1"     50  1 10 1 reno  sim  15
write_conf "sim_loss5"     50  5 10 1 reno  sim  15
write_conf "baseline_cubic" 50 0 10 1 cubic real 15

# Full 1-flow matrix: loss {0,1,5} x delay {10,50,100} x bw {5,10,50} (27 runs)
for loss in 0 1 5; do
    for delay in 10 50 100; do
        for bw in 5 10 50; do
            write_conf "m_d${delay}_l${loss}_bw${bw}_f1_reno" \
                "$delay" "$loss" "$bw" 1 reno real 15
        done
    done
done

# Multi-flow matrix: flows {2,4} at delay=50, bw=10, loss {0,1,5} (6 runs)
for flows in 2 4; do
    for loss in 0 1 5; do
        write_conf "m_d50_l${loss}_bw10_f${flows}_reno" \
            50 "$loss" 10 "$flows" reno real 30
    done
done

echo "Generated $(ls experiments/*.conf | wc -l) scenario configs in experiments/."
