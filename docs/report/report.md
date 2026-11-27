# TCP Congestion Control Visualization Using AIMD

**CNNP Project 44** — Section 11, Team 6  
**Team:** Bhargav (2520090169), Tarun (2520090020), V Rishi Pradyuman (2520090131)  
**Faculty:** Alekhya D

---

## Abstract

This project instruments and visualizes TCP congestion control using Additive Increase Multiplicative Decrease (AIMD). We combine two complementary systems: (1) a real Linux kernel TCP sender/receiver pair (`reno` and `cubic`) monitored at 20 ms intervals via `getsockopt(TCP_INFO)`, and (2) a custom user-space UDP AIMD simulator (`sim_sender` / `sim_receiver`) implementing slow start, congestion avoidance, 3 duplicate-ACK fast retransmit, RTT-based packet pacing, and Jacobson/Karels RTO estimation. Both emit an identical monotonic-timestamped CSV telemetry format across isolated Linux network namespaces (`tav-snd` and `tav-rcv`) shaped with `tc` `tbf` and `netem`. Across 39 scenarios (10–100 ms RTT, 0–5% loss, 5–50 Mbit/s bottleneck, 1–4 flows, plus 30 s Reno vs. Cubic under 1% loss), we observe AIMD sawtooth behavior, throughput degradation under high loss × RTT, multi-flow fairness (Jain's index `0.8581–0.9212`), and the quantitative differences between kernel TCP and our user-space simulator.

## 1. Introduction to AIMD

TCP congestion control prevents network collapse by dynamically sizing the congestion window (`cwnd`) to match available bottleneck capacity:

- **Slow Start (`cwnd < ssthresh`):** `cwnd` increases by 1 MSS per ACK, doubling every RTT.
- **Congestion Avoidance (`cwnd >= ssthresh`):** `cwnd` increases by `1 / cwnd` MSS per ACK (~1 MSS per RTT) — **Additive Increase**.
- **Loss Recovery:** On 3 duplicate ACKs, `ssthresh = max(cwnd / 2, 2)` and `cwnd = ssthresh` — **Multiplicative Decrease**. On RTO timeout, `ssthresh = max(cwnd / 2, 2)` and `cwnd = 1` MSS.

## 2. Design

### 2.1 Dual-Mode Architecture
1. **Real Kernel TCP (`src/sender/`, `src/receiver/`):** Uses `setsockopt(IPPROTO_TCP, TCP_CONGESTION)` *before* `connect()` to select `reno` or `cubic` and verifies via `getsockopt()`. A `pthread` sampler polls `TCP_INFO` every 20 ms (`tcpi_snd_cwnd`, `tcpi_snd_ssthresh`, `tcpi_rtt`, `tcpi_total_retrans`, `tcpi_snd_mss`).
2. **UDP AIMD Simulator (`include/aimd.h`, `src/sender/aimd.c`, `src/sim/`):** Implements a pure C11 AIMD state machine (`aimd_init`, `aimd_on_ack`, `aimd_on_dupack_loss`, `aimd_on_timeout`) verified by unit tests (`tests/test_aimd.c`), coupled to a custom UDP transport with 1200-byte segments, cumulative ACKs, 3 dup-ACK fast retransmit, RTT-based pacing, and a 200 ms minimum RTO.

### 2.2 Telemetry Schema
Both senders write `results/raw/<scenario>_flow<k>.csv` with columns:
`t_ms,flow_id,cwnd,cwnd_bytes,ssthresh,rtt_us,retrans,event`
using `CLOCK_MONOTONIC` timestamps. `ssthresh = 2147483647` (`0x7fffffff`) denotes an unset threshold and is masked in visualizations.

## 3. Implementation

- **C11 & POSIX:** Compiled with `gcc -std=c11 -Wall -Wextra -O2 -g` with zero warnings and checked syscall error handling (`strerror(errno)`).
- **Concurrent Receiver:** `build/receiver` spawns a detached `pthread` per accepted TCP connection so 2-flow and 4-flow experiments share port `5001` concurrently.
- **Visualization (`viz/`):** Headless Matplotlib (`Agg`) scripts generate sawtooth (`plot_cwnd.py`), multi-flow Jain fairness (`plot_flows.py` -> `results/fairness.csv`), side-by-side comparison (`plot_compare.py`), and matrix throughput (`plot_matrix.py`) figures.

## 4. Experimental Setup

- **Namespace Isolation:** `tav-snd` (`10.10.0.1/24`) and `tav-rcv` (`10.10.0.2/24`) connected via `veth-snd` ↔ `veth-rcv`.
- **Shaping (`scripts/netem_apply.sh`):**
  - Symmetric propagation delay: `delay_ms / 2` on `veth-snd` egress and `delay_ms / 2` on `veth-rcv` egress.
  - Bottleneck rate: `tbf` on `veth-snd` with `burst 32768` and `limit = max(65536, bw_mbit * 125 * delay_ms)` bytes (~1× BDP).
  - Bounded `netem` packet limit: `max(45, BDP_BYTES / 1448)` packets to prevent the default 1000-packet `netem` bufferbloat.
- **Matrix & Comparisons (`results/summary.csv`):** 39 scenarios total (27 1-flow Reno runs across `delay {10,50,100} ms × loss {0,1,5}% × bw {5,10,50} Mbit/s` at 15 s; 6 multi-flow Reno runs for `flows {2,4}` at 30 s; 3 `sim` runs at `50 ms / 10 Mbit/s`; 1 `cubic` 0%-loss baseline; 2 30 s `reno` vs. `cubic` runs at `50 ms / 1% loss / 10 Mbit/s`).

## 5. Results

### 5.1 Single-Flow AIMD Sawtooth
At 50 ms RTT / 10 Mbit/s (`results/summary.csv`):
- **0% loss (`m_d50_l0_bw10_f1_reno`):** `9.540 Mbit/s`, `0` retransmissions.
- **1% loss (`m_d50_l1_bw10_f1_reno`):** `3.575 Mbit/s`, `53` retransmissions.
- **5% loss (`m_d50_l5_bw10_f1_reno`):** `1.884 Mbit/s`, `109` retransmissions.

![cwnd_loss1_reno](../../results/figures/cwnd_loss1_reno.png)

### 5.2 Matrix Throughput vs. Loss & RTT
As shown in `results/figures/matrix_throughput_vs_loss.png`, throughput tracks bottleneck capacity at 0% loss (`4.758–4.797 Mbit/s` at 5 Mbit/s, `9.445–9.579 Mbit/s` at 10 Mbit/s, `46.318–47.793 Mbit/s` at 50 Mbit/s), and decreases sharply with `loss × RTT` (e.g., at 100 ms RTT and 5% loss: `0.705 Mbit/s` at 5 Mbit/s, `0.991 Mbit/s` at 10 Mbit/s, `0.648 Mbit/s` at 50 Mbit/s).

![matrix_throughput_vs_loss](../../results/figures/matrix_throughput_vs_loss.png)

### 5.3 Multi-Flow Competition & Fairness (`results/fairness.csv`)
Competing Reno flows share the 10 Mbit/s bottleneck at 50 ms RTT (`results/fairness.csv`, `results/summary.csv`):
- **2 flows, 0% loss (`m_d50_l0_bw10_f2_reno`):** `9.563 Mbit/s` aggregate, mean cwnd `54.71;34.99`, Jain's index = `0.8973`.
- **2 flows, 1% loss (`m_d50_l1_bw10_f2_reno`):** `7.591 Mbit/s` aggregate, mean cwnd `16.33;20.25`, Jain's index = `0.9212`.
- **2 flows, 5% loss (`m_d50_l5_bw10_f2_reno`):** `2.730 Mbit/s` aggregate, mean cwnd `7.09;6.30`, Jain's index = `0.9122`.
- **4 flows, 0% loss (`m_d50_l0_bw10_f4_reno`):** `9.569 Mbit/s` aggregate, mean cwnd `20.53;22.35;21.39;30.67`, Jain's index = `0.8749`.
- **4 flows, 1% loss (`m_d50_l1_bw10_f4_reno`):** `9.478 Mbit/s` aggregate, mean cwnd `18.63;13.91;17.80;15.95`, Jain's index = `0.8915`.
- **4 flows, 5% loss (`m_d50_l5_bw10_f4_reno`):** `5.188 Mbit/s` aggregate, mean cwnd `6.98;7.53;6.37;5.95`, Jain's index = `0.8581`.

![flows_2_loss0](../../results/figures/flows_2_loss0.png)

## 6. Validation (`results/validation.md`)

Running `scripts/validate_retrans.py` on `m_d50_l1_bw10_f1_reno` with dual-veth captures (`veth-snd` before `netem` drops and `veth-rcv` after `netem` drops):
- **Sender-side pcap (`veth-snd`):** `16` `tshark` retransmissions.
- **Receiver-side pcap (`veth-rcv`):** `16` `tshark` retransmissions.
- **CSV `tcpi_total_retrans`:** `53` (difference: `-37` segments vs. `tshark`); **CSV `cwnd` drops:** `43`.

Thus, `tshark` on `veth-snd` does **not** match `tcpi_total_retrans` one-to-one (`16` vs. `53`). *Hypothesis (unverified):* with TSO/GSO enabled on `veth`, a single retransmitted GSO super-frame on the wire can carry multiple 1448-byte MSS segments counted individually by `tcpi_total_retrans`, and `tshark` retransmission heuristics may not flag every kernel-retransmitted segment.

## 7. Comparison: Real vs. Simulated & Reno vs. Cubic

- **Real Kernel Reno vs. UDP AIMD Simulator (`compare_real_vs_sim_baseline.png`, `compare_real_vs_sim_loss1.png`):**
  - At 0% loss (`50 ms / 10 Mbit/s`): Real Reno achieved `9.540 Mbit/s` (`0` retrans), while paced `sim_baseline` achieved `9.016 Mbit/s` (`0` retrans). (Without pacing, `sim_baseline` previously got `5.220 Mbit/s` with `16` retransmissions due to `tbf` micro-burst drops.)
  - At 1% loss: Real Reno achieved `3.575 Mbit/s` (`53` retrans), while `sim_loss1` achieved `1.901 Mbit/s` (`38` retrans).
  - At 5% loss: Real Reno achieved `1.884 Mbit/s` (`109` retrans), while `sim_loss5` achieved `0.750 Mbit/s` (`50` retrans).
  - *Observation:* Under loss, the user-space simulator achieves roughly half the throughput of kernel Reno. *Hypothesis (unverified):* Linux Reno benefits from SACK/RACK and Proportional Rate Reduction (PRR), whereas `sim_sender` uses 3 dup-ACK Go-Back-N/Reno recovery with a 200 ms minimum RTO.
- **Reno vs. Cubic (`compare_reno_vs_cubic.png`):**
  - At 0% loss (15 s): Both `m_d50_l0_bw10_f1_reno` and `baseline_cubic` achieved `9.540 Mbit/s` (`0` retrans).
  - At 1% loss (30 s, 50 ms, 10 Mbit/s): `cmp_reno_loss1` achieved `4.176 Mbit/s` (`104` retrans), while `cmp_cubic_loss1` achieved `3.620 Mbit/s` (`115` retrans).

![compare_real_vs_sim_loss1](../../results/figures/compare_real_vs_sim_loss1.png)

## 8. Limitations

- **WSL2 timing jitter:** Virtualized timer jitter affects sub-millisecond `nanosleep` precision for both `20 ms` sampling and `sim_sender` pacing.
- **Simulator vs. kernel gap under loss:** Under 1% and 5% loss, `sim_sender` attains lower throughput than kernel Reno (`1.901` vs. `3.575 Mbit/s` at 1% loss).
- **Pcap vs. `TCP_INFO` mismatch:** `tshark` on `veth-snd` reports `16` retransmissions vs. `53` `tcpi_total_retrans`.

## 9. Conclusion

The project demonstrates TCP AIMD congestion control across Linux kernel `TCP_INFO` telemetry and a custom paced UDP AIMD simulator, backed by reproducible `netns`/`netem` experiments, unit tests, fairness metrics, dual-veth validation, and automated visualization.

## References

1. V. Jacobson, "Congestion Avoidance and Control," *ACM SIGCOMM*, 1988.
2. M. Allman, V. Paxson, E. Blanton, "TCP Congestion Control," *RFC 5681*, 2009.
3. Linux `tcp(7)` and `tc-netem(8)` manual pages.
