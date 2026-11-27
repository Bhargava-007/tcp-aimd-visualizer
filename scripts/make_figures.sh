#!/usr/bin/env bash
# Generate all project figures into results/figures/ from results/raw/ and results/summary.csv.

set -euo pipefail

mkdir -p results/figures

# Single-flow cwnd sawtooths (real Reno)
python3 viz/plot_cwnd.py results/raw/m_d50_l0_bw10_f1_reno_flow1.csv \
    --out results/figures/cwnd_baseline_reno.png \
    --title "Real TCP Reno: 50 ms RTT, 0% Loss, 10 Mbit/s"

python3 viz/plot_cwnd.py results/raw/m_d50_l1_bw10_f1_reno_flow1.csv \
    --out results/figures/cwnd_loss1_reno.png \
    --title "Real TCP Reno: 50 ms RTT, 1% Loss, 10 Mbit/s"

python3 viz/plot_cwnd.py results/raw/m_d50_l5_bw10_f1_reno_flow1.csv \
    --out results/figures/cwnd_loss5_reno.png \
    --title "Real TCP Reno: 50 ms RTT, 5% Loss, 10 Mbit/s"

# Single-flow cwnd sawtooths (UDP AIMD simulator)
python3 viz/plot_cwnd.py results/raw/sim_baseline_flow1.csv \
    --out results/figures/cwnd_sim_baseline.png \
    --title "UDP AIMD Simulator: 50 ms RTT, 0% Loss, 10 Mbit/s"

python3 viz/plot_cwnd.py results/raw/sim_loss1_flow1.csv \
    --out results/figures/cwnd_sim_loss1.png \
    --title "UDP AIMD Simulator: 50 ms RTT, 1% Loss, 10 Mbit/s"

# Multi-flow fairness
python3 viz/plot_flows.py \
    results/raw/m_d50_l0_bw10_f2_reno_flow1.csv \
    results/raw/m_d50_l0_bw10_f2_reno_flow2.csv \
    --out results/figures/flows_2_loss0.png \
    --title "2 Competing TCP Reno Flows (50 ms, 0% Loss, 10 Mbit/s)"

python3 viz/plot_flows.py \
    results/raw/m_d50_l0_bw10_f4_reno_flow1.csv \
    results/raw/m_d50_l0_bw10_f4_reno_flow2.csv \
    results/raw/m_d50_l0_bw10_f4_reno_flow3.csv \
    results/raw/m_d50_l0_bw10_f4_reno_flow4.csv \
    --out results/figures/flows_4_loss0.png \
    --title "4 Competing TCP Reno Flows (50 ms, 0% Loss, 10 Mbit/s)"

python3 viz/plot_flows.py \
    results/raw/m_d50_l1_bw10_f2_reno_flow1.csv \
    results/raw/m_d50_l1_bw10_f2_reno_flow2.csv \
    --out results/figures/flows_2_loss1.png \
    --title "2 Competing TCP Reno Flows (50 ms, 1% Loss, 10 Mbit/s)"

# Comparisons: Reno vs Cubic, Real vs Sim
python3 viz/plot_compare.py \
    --left results/raw/cmp_reno_loss1_flow1.csv \
    --left-label "TCP Reno (30 s, 1% Loss)" \
    --right results/raw/cmp_cubic_loss1_flow1.csv \
    --right-label "TCP Cubic (30 s, 1% Loss)" \
    --title "Reno vs. Cubic (50 ms RTT, 1% Loss, 10 Mbit/s)" \
    --out results/figures/compare_reno_vs_cubic.png

python3 viz/plot_compare.py \
    --left results/raw/m_d50_l0_bw10_f1_reno_flow1.csv \
    --left-label "Real Kernel Reno" \
    --right results/raw/sim_baseline_flow1.csv \
    --right-label "UDP AIMD Simulator" \
    --title "Real vs. Simulated AIMD (50 ms RTT, 0% Loss, 10 Mbit/s)" \
    --out results/figures/compare_real_vs_sim_baseline.png

python3 viz/plot_compare.py \
    --left results/raw/m_d50_l1_bw10_f1_reno_flow1.csv \
    --left-label "Real Kernel Reno" \
    --right results/raw/sim_loss1_flow1.csv \
    --right-label "UDP AIMD Simulator" \
    --title "Real vs. Simulated AIMD (50 ms RTT, 1% Loss, 10 Mbit/s)" \
    --out results/figures/compare_real_vs_sim_loss1.png

# Matrix summary
python3 viz/plot_matrix.py results/summary.csv \
    --out results/figures/matrix_throughput_vs_loss.png

echo "All figures generated in results/figures/."
ls -lh results/figures/*.png
