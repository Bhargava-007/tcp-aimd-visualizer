# TCP Congestion Control Visualization Using AIMD

**CNNP Project 44** — Real-time kernel `TCP_INFO` telemetry and a custom UDP AIMD simulator for visualizing TCP congestion control under emulated delay, loss, and bottleneck bandwidth.

## Requirements

- **Build & C toolchain:** `gcc` (C11), `make`, `pthread`, `libm`
- **Network emulation & capture:** `iproute2` (`ip`, `tc`), `tcpdump`, `tshark`
- **Visualization:** `python3`, `matplotlib`

Passwordless `sudo` is required only for `ip`, `tc`, `tcpdump`, and `modprobe` to manage the `tav-snd` and `tav-rcv` network namespaces.

## How It Works

- **Two approaches:** (1) Real Linux kernel TCP (`reno` or `cubic` set via `setsockopt(TCP_CONGESTION)` before `connect()`) monitored every `20 ms` by a `pthread` `getsockopt(TCP_INFO)` sampler, and (2) a custom UDP AIMD simulator (`src/sender/aimd.c`, `src/sim/`) with cumulative ACKs, 3 dup-ACK fast retransmit, RTT-based packet pacing, and a `200 ms` min RTO.
- **CSV telemetry:** Both modes emit `t_ms,flow_id,cwnd,cwnd_bytes,ssthresh,rtt_us,retrans,event` using `CLOCK_MONOTONIC` (`ssthresh=2147483647` means unset).
- **Network emulation:** `tav-snd` (`10.10.0.1/24`) and `tav-rcv` (`10.10.0.2/24`) namespaces use symmetric RTT splitting (`delay_ms / 2` per direction), `tbf` shaping, and a `netem` packet limit bounded to ~1× BDP (min 45 packets) to avoid the default 1000-packet bufferbloat.
- **Limitations:** `tshark` on both `veth` ends reports `16` retransmissions vs. `53` `tcpi_total_retrans` (unverified hypothesis: TSO/GSO super-frames and `tshark` heuristics); `sim_sender` attains `1.901` vs. kernel Reno `3.575 Mbit/s` under 1% loss (unverified hypothesis: SACK/PRR vs. 200 ms min RTO); WSL2 introduces sub-millisecond timer jitter.

## Build & Test

```bash
make clean && make
make test
```

## One-Command Demo

Runs a 15-second TCP Reno transfer (`50 ms` RTT, `1%` loss, `10 Mbit/s` bottleneck) inside `tav-snd`/`tav-rcv` namespaces and generates `results/figures/demo_cwnd.png`:

```bash
make run-demo
```

## Running Experiments & Generating Figures

- **Single scenario** (configs in `experiments/<name>.conf`):
  ```bash
  ./scripts/run_experiment.sh baseline
  ./scripts/run_experiment.sh m_d50_l1_bw10_f1_reno --pcap
  ```
- **Full matrix** (writes `results/raw/*.csv` and `results/summary.csv`):
  ```bash
  ./scripts/run_matrix.sh
  ```
- **Generate all plots** into `results/figures/`:
  ```bash
  ./scripts/make_figures.sh
  ```
- **Validate dual-veth pcaps vs. CSV retransmissions:**
  ```bash
  python3 scripts/validate_retrans.py \
    --snd-pcap results/raw/m_d50_l1_bw10_f1_reno_snd.pcap \
    --rcv-pcap results/raw/m_d50_l1_bw10_f1_reno_rcv.pcap \
    --csv results/raw/m_d50_l1_bw10_f1_reno_flow1.csv \
    --out results/validation.md
  ```

## Results

### Selected Scenarios (`results/summary.csv`)

| Scenario | Delay (ms) | Loss (%) | BW (Mbit/s) | Flows | CC | Mode | Duration (s) | Throughput (Mbit/s) | Retrans |
| --- | ---: | ---: | ---: | ---: | --- | --- | ---: | ---: | ---: |
| `m_d50_l0_bw10_f1_reno` | 50 | 0 | 10 | 1 | reno | real | 15 | 9.540 | 0 |
| `m_d50_l1_bw10_f1_reno` | 50 | 1 | 10 | 1 | reno | real | 15 | 3.575 | 53 |
| `m_d50_l5_bw10_f1_reno` | 50 | 5 | 10 | 1 | reno | real | 15 | 1.884 | 109 |
| `cmp_reno_loss1` | 50 | 1 | 10 | 1 | reno | real | 30 | 4.176 | 104 |
| `cmp_cubic_loss1` | 50 | 1 | 10 | 1 | cubic | real | 30 | 3.620 | 115 |
| `sim_baseline` | 50 | 0 | 10 | 1 | reno | sim | 15 | 9.016 | 0 |
| `sim_loss1` | 50 | 1 | 10 | 1 | reno | sim | 15 | 1.901 | 38 |
| `sim_loss5` | 50 | 5 | 10 | 1 | reno | sim | 15 | 0.750 | 50 |
| `m_d50_l0_bw10_f2_reno` | 50 | 0 | 10 | 2 | reno | real | 30 | 9.563 | 0 |
| `m_d50_l0_bw10_f4_reno` | 50 | 0 | 10 | 4 | reno | real | 30 | 9.569 | 0 |

### Key Figures

- **Reno AIMD Sawtooth (1% Loss):** ![cwnd_loss1_reno](results/figures/cwnd_loss1_reno.png)
- **Two Competing Flows & Jain's Fairness (`0.8973`):** ![flows_2_loss0](results/figures/flows_2_loss0.png)
- **Real Kernel Reno vs. UDP AIMD Simulator (1% Loss):** ![compare_real_vs_sim_loss1](results/figures/compare_real_vs_sim_loss1.png)
- **Reno vs. Cubic (30 s, 1% Loss):** ![compare_reno_vs_cubic](results/figures/compare_reno_vs_cubic.png)
- **Throughput vs. Packet Loss & RTT Matrix:** ![matrix_throughput_vs_loss](results/figures/matrix_throughput_vs_loss.png)

## Project Layout

```text
.
├── include/          # C headers (util.h, logger.h, tcp_info.h, aimd.h)
├── src/
│   ├── common/       # Socket helpers, monotonic clock, thread-safe CSV logger
│   ├── sender/       # TCP sender, TCP_INFO sampler, pure AIMD state machine
│   ├── receiver/     # Concurrent pthread TCP receiver
│   └── sim/          # User-space UDP AIMD sender & receiver
├── tests/            # AIMD unit tests (make test)
├── scripts/          # netns/netem setup, experiment runner, matrix, validation
├── experiments/      # Scenario .conf files
├── viz/              # Matplotlib plotting scripts (+ optional live_plot.py)
├── results/
│   ├── raw/          # Raw flow CSVs & summary.csv
│   ├── figures/      # Generated PNG figures
│   ├── fairness.csv  # Computed Jain's fairness index per multi-flow run
│   └── validation.md # Dual-veth pcap vs. CSV retransmission summary
└── docs/             # College submission files (reports, slides, abstract), added by the team
```

## Team

- **Section:** 11 | **Team:** 6 | **Faculty:** Alekhya D

| Name | Roll Number |
| --- | --- |
| Bhargav | 2520090169 |
| Tarun | 2520090020 |
| V Rishi Pradyuman | 2520090131 |
