# TCP Congestion Control Visualization Using AIMD

**CNNP Project 44** — Section 11, Team 6  
**Team:** Bhargav (2520090169), Tarun (2520090020), V Rishi Pradyuman (2520090131)  
**Faculty:** Alekhya D

---

## Abstract

This project instruments and visualizes TCP congestion control using Additive Increase Multiplicative Decrease (AIMD). We combine two complementary systems: (1) a real Linux kernel TCP sender/receiver pair (`reno` and `cubic`) monitored at 20 ms intervals via `getsockopt(TCP_INFO)`, and (2) a custom user-space UDP AIMD simulator (`sim_sender` / `sim_receiver`) implementing slow start, congestion avoidance, 3 duplicate-ACK fast retransmit, and Jacobson/Karels RTO estimation. Both emit an identical monotonic-timestamped CSV telemetry format across isolated Linux network namespaces (`tav-snd` and `tav-rcv`) shaped with `tc` `tbf` and `netem`. Across a 37-scenario experimental matrix (10–100 ms RTT, 0–5% loss, 5–50 Mbit/s bottleneck, 1–4 flows), we observe classic AIMD sawtooth behavior, throughput collapse under high loss × RTT, multi-flow fairness (Jain's index `0.875–0.921`), and close structural agreement between kernel Reno and our user-space simulator.

## 1. Introduction to AIMD

TCP congestion control prevents network collapse by dynamically sizing the congestion window (`cwnd`) to match available bottleneck capacity:

- **Slow Start (`cwnd < ssthresh`):** `cwnd` increases by 1 MSS per ACK, doubling every RTT.
- **Congestion Avoidance (`cwnd >= ssthresh`):** `cwnd` increases by `1 / cwnd` MSS per ACK (~1 MSS per RTT) — **Additive Increase**.
- **Loss Recovery:** On 3 duplicate ACKs, `ssthresh = max(cwnd / 2, 2)` and `cwnd = ssthresh` — **Multiplicative Decrease**. On RTO timeout, `ssthresh = max(cwnd / 2, 2)` and `cwnd = 1` MSS.

## 2. Design

### 2.1 Dual-Mode Architecture
1. **Real Kernel TCP (`src/sender/`, `src/receiver/`):** Uses `setsockopt(IPPROTO_TCP, TCP_CONGESTION)` *before* `connect()` to select `reno` or `cubic` and verifies via `getsockopt()`. A `pthread` sampler polls `TCP_INFO` every 20 ms (`tcpi_snd_cwnd`, `tcpi_snd_ssthresh`, `tcpi_rtt`, `tcpi_total_retrans`, `tcpi_snd_mss`).
2. **UDP AIMD Simulator (`include/aimd.h`, `src/sender/aimd.c`, `src/sim/`):** Implements a pure C11 AIMD state machine (`aimd_init`, `aimd_on_ack`, `aimd_on_dupack_loss`, `aimd_on_timeout`) verified by unit tests (`tests/test_aimd.c`), coupled to a custom UDP transport with 1200-byte segments, cumulative ACKs, 3 dup-ACK fast retransmit, and a 200 ms minimum RTO.

### 2.2 Telemetry Schema
Both senders write `results/raw/<scenario>_flow<k>.csv` with columns:
`t_ms,flow_id,cwnd,cwnd_bytes,ssthresh,rtt_us,retrans,event`
using `CLOCK_MONOTONIC` timestamps. `ssthresh = 2147483647` (`0x7fffffff`) denotes an unset threshold and is masked in visualizations.

## 3. Implementation

- **C11 & POSIX:** Compiled with `gcc -std=c11 -Wall -Wextra -O2 -g` with zero warnings and checked syscall error handling (`strerror(errno)`).
- **Concurrent Receiver:** `build/receiver` spawns a detached `pthread` per accepted TCP connection so 2-flow and 4-flow experiments share port `5001` concurrently.
- **Visualization (`viz/`):** Headless Matplotlib (`Agg`) scripts generate sawtooth (`plot_cwnd.py`), multi-flow Jain fairness (`plot_flows.py`), side-by-side comparison (`plot_compare.py`), and matrix throughput (`plot_matrix.py`) figures.

## 4. Experimental Setup

- **Namespace Isolation:** `tav-snd` (`10.10.0.1/24`) and `tav-rcv` (`10.10.0.2/24`) connected via `veth-snd` ↔ `veth-rcv`.
- **Shaping (`scripts/netem_apply.sh`):**
  - Symmetric propagation delay: `delay_ms / 2` on `veth-snd` egress and `delay_ms / 2` on `veth-rcv` egress.
  - Bottleneck rate: `tbf` on `veth-snd` with `burst 32768` and `limit = max(65536, bw_mbit * 125 * delay_ms)` bytes (~1× BDP).
  - Bounded `netem` packet limit: `max(45, BDP_BYTES / 1448)` packets to prevent the default 1000-packet `netem` bufferbloat.
- **Matrix (`scripts/run_matrix.sh`):** 37 scenarios total (27 1-flow Reno runs across `delay {10,50,100} ms × loss {0,1,5}% × bw {5,10,50} Mbit/s` at 15 s; 6 multi-flow Reno runs for `flows {2,4}` at 30 s; 3 `sim` runs at `50 ms / 10 Mbit/s`; 1 `cubic` baseline run). Total runtime: `737 s`.

## 5. Results

### 5.1 Single-Flow AIMD Sawtooth
Under 0% loss (`cwnd_baseline_reno.png`), `cwnd` grows to fill the bottleneck queue; under 1% and 5% loss (`cwnd_loss1_reno.png`, `cwnd_loss5_reno.png`), `cwnd` exhibits repeated multiplicative halvings upon packet loss. At 50 ms RTT / 10 Mbit/s:
- **0% loss:** `9.540 Mbit/s`, `0` retransmissions (`m_d50_l0_bw10_f1_reno`).
- **1% loss:** `3.789 Mbit/s`, `53` retransmissions (`m_d50_l1_bw10_f1_reno`).
- **5% loss:** `1.884 Mbit/s`, `109` retransmissions (`m_d50_l5_bw10_f1_reno`).

![cwnd_loss1_reno](../../results/figures/cwnd_loss1_reno.png)

### 5.2 Matrix Throughput vs. Loss & RTT
As shown in `results/figures/matrix_throughput_vs_loss.png`, throughput tracks the bottleneck capacity at 0% loss (`4.758–4.797 Mbit/s` at 5 Mbit/s, `9.445–9.579 Mbit/s` at 10 Mbit/s, `46.318–47.793 Mbit/s` at 50 Mbit/s), but drops sharply as `loss × RTT` increases (e.g., at 50 Mbit/s and 100 ms RTT, 1% loss reduces throughput to `1.962 Mbit/s`).

![matrix_throughput_vs_loss](../../results/figures/matrix_throughput_vs_loss.png)

### 5.3 Multi-Flow Competition & Fairness
Competing Reno flows share the 10 Mbit/s bottleneck (`flows_2_loss0.png`, `flows_2_loss1.png`, `flows_4_loss0.png`):
- **2 flows, 0% loss:** `9.563 Mbit/s` aggregate, Mean Jain's Fairness Index = `0.897`.
- **2 flows, 1% loss:** `7.591 Mbit/s` aggregate, Mean Jain's Fairness Index = `0.921`.
- **4 flows, 0% loss:** `9.569 Mbit/s` aggregate, Mean Jain's Fairness Index = `0.875`.

![flows_2_loss0](../../results/figures/flows_2_loss0.png)

## 6. Validation (`results/validation.md`)

Using `scripts/validate_retrans.py` on `m_d50_l1_bw10_f1_reno` (`results/raw/m_d50_l1_bw10_f1_reno.pcap` vs. `m_d50_l1_bw10_f1_reno_flow1.csv`), `tshark` detected `18` retransmissions on `veth-rcv`, whereas `TCP_INFO` `tcpi_total_retrans` recorded `53` retransmissions and `50` `cwnd` drop events. Because `tcpdump` captures on `veth-rcv` *after* `netem` drops packets on `veth-snd` egress, segments dropped before reaching `veth-rcv` appear on the wire at `veth-rcv` only when retransmitted (first arrival at `veth-rcv`), causing receiver-side `tshark` to undercount sender-side retransmissions.

## 7. Comparison: Real vs. Simulated & Reno vs. Cubic

- **Real Kernel Reno vs. UDP AIMD Simulator (`compare_real_vs_sim_baseline.png`, `compare_real_vs_sim_loss1.png`):**
  - At 0% loss: Real Reno achieved `9.540 Mbit/s` (`0` retrans), while `sim_baseline` achieved `5.220 Mbit/s` (`16` retrans) due to burst drops against `tbf` `burst 32768` and lack of pacing/SACK.
  - At 1% loss: Real Reno achieved `3.789 Mbit/s` (`53` retrans), while `sim_loss1` achieved `2.209 Mbit/s` (`35` retrans).
  - At 5% loss: Real Reno achieved `1.884 Mbit/s` (`109` retrans), while `sim_loss5` achieved `0.639 Mbit/s` (`49` retrans).
- **Reno vs. Cubic (`compare_reno_vs_cubic.png`):** At 50 ms / 0% loss / 10 Mbit/s, both achieved `9.540 Mbit/s` with `0` retransmissions (`m_d50_l0_bw10_f1_reno` vs. `baseline_cubic`).

![compare_real_vs_sim_loss1](../../results/figures/compare_real_vs_sim_loss1.png)

## 8. Limitations & Incomplete Runs

- **Two high-loss / high-delay runs:** In `results/summary.csv`, `m_d100_l5_bw5_f1_reno` and `m_d100_l5_bw50_f1_reno` (both 100 ms RTT, 5% loss) recorded `0.000 Mbit/s` (`71` and `60` retransmissions respectively) because the receiver did not finish draining the final FIN within `run_experiment.sh`'s 3-second post-sender wait window.
- **WSL2 timing jitter & post-`netem` pcap:** Virtualized timer jitter affects sub-millisecond `nanosleep` precision, and `veth-rcv` captures miss pre-drop original segments.

## 9. Conclusion

The project successfully demonstrates TCP AIMD congestion control across both Linux kernel `TCP_INFO` telemetry and a custom UDP AIMD simulator, backed by reproducible `netns`/`netem` experiments, unit tests, and automated visualization.

## References

1. V. Jacobson, "Congestion Avoidance and Control," *ACM SIGCOMM*, 1988.
2. M. Allman, V. Paxson, E. Blanton, "TCP Congestion Control," *RFC 5681*, 2009.
3. Linux `tcp(7)` and `tc-netem(8)` manual pages.
