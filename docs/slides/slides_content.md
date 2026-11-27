# Slide Deck Content Outline

**Title:** TCP Congestion Control Visualization Using AIMD (CNNP Project 44)  
**Team 6 (Section 11):** Bhargav (2520090169), Tarun (2520090020), V Rishi Pradyuman (2520090131)  
**Faculty:** Alekhya D

---

### Slide 1: Title & Problem Statement
- **Title:** TCP Congestion Control Visualization Using AIMD
- **Goal:** Observe, measure, and visualize how TCP's Additive Increase Multiplicative Decrease (AIMD) regulates `cwnd` under varying RTT, packet loss, and bottleneck bandwidth.

### Slide 2: AIMD Background
- Slow Start: `cwnd += 1 MSS` per ACK (`cwnd < ssthresh`).
- Congestion Avoidance: `cwnd += 1/cwnd MSS` per ACK (~+1 MSS/RTT).
- Loss Recovery: 3 dup-ACKs → `ssthresh = max(cwnd/2, 2)`, `cwnd = ssthresh`; Timeout → `cwnd = 1`.

### Slide 3: System Architecture
- Two parallel implementations emitting the same CSV schema (`t_ms,flow_id,cwnd,cwnd_bytes,ssthresh,rtt_us,retrans,event`):
  1. Real kernel TCP (`reno`/`cubic`) + `pthread` `getsockopt(TCP_INFO)` sampler (20 ms).
  2. Custom C11 UDP AIMD simulator (`aimd.c`, cumulative ACKs, 3 dup-ACKs, RTT-based pacing, 200 ms min RTO).
- Isolated Linux `netns` (`tav-snd` ↔ `tav-rcv`) with `tbf` + symmetric `netem`.

### Slide 4: Single-Flow AIMD Sawtooth
- **Figure:** `results/figures/cwnd_loss1_reno.png`
- **Takeaway:** Clear slow-start spike, `ssthresh` step-down, and repeated linear-growth / multiplicative-halving cycles at 50 ms RTT, 1% loss, 10 Mbit/s (`3.575 Mbit/s`, `53` retransmissions).

### Slide 5: Throughput vs. Loss & RTT Matrix
- **Figure:** `results/figures/matrix_throughput_vs_loss.png`
- **Takeaway:** At 0% loss, Reno saturates 5/10/50 Mbit/s links (`4.79`, `9.54`, `47.25 Mbit/s` at 50 ms). Higher `loss × RTT` sharply reduces throughput (`1.884 Mbit/s` at 5% loss, 50 ms, 10 Mbit/s; `0.648–0.991 Mbit/s` at 100 ms, 5% loss).

### Slide 6: Multi-Flow Fairness (`results/fairness.csv`)
- **Figure:** `results/figures/flows_2_loss0.png` (and `results/figures/flows_4_loss0.png`)
- **Takeaway:** Competing Reno flows share the 10 Mbit/s bottleneck: Jain's Fairness Index = `0.8973` (2 flows, 0% loss), `0.9212` (2 flows, 1% loss), `0.8749` (4 flows, 0% loss).

### Slide 7: Real vs. Simulated & Reno vs. Cubic
- **Figures:** `results/figures/compare_real_vs_sim_loss1.png` and `results/figures/compare_reno_vs_cubic.png`
- **Takeaway:** Paced `sim_baseline` achieves `9.016 Mbit/s` (`0` retrans) vs. `9.540 Mbit/s` real Reno; under 1% loss, `sim_loss1` gets `1.901 Mbit/s` vs. `3.575 Mbit/s` real Reno. In 30 s 1%-loss comparison, Reno gets `4.176 Mbit/s` (`104` retrans) vs. Cubic `3.620 Mbit/s` (`115` retrans).

### Slide 8: Validation & Live Demo
- **Validation (`results/validation.md`):** Dual-veth `tshark` detected `16` retransmissions on both `veth-snd` and `veth-rcv` vs. `53` sender `tcpi_total_retrans` (`-37` difference; unverified hypothesis: TSO/GSO super-frames and `tshark` heuristics).
- **Demo:** `make run-demo` runs a live 15 s `loss1` transfer and outputs `results/figures/demo_cwnd.png`.
