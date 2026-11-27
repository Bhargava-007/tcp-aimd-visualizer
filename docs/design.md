# Architecture & Design Document

**Project:** TCP Congestion Control Visualization Using AIMD (CNNP Project 44)

## 1. System Architecture

The project is split into four layers:

1. **Traffic & Telemetry Layer (`src/sender/`, `src/receiver/`, `src/common/`)**
   - `build/sender` opens a TCP connection, sets `TCP_CONGESTION` (`reno` or `cubic`) via `setsockopt()` *before* `connect()`, verifies it with `getsockopt()`, and streams data for a byte count or `--duration S`.
   - A `pthread` sampler (`src/sender/tcp_info.c`) polls `getsockopt(IPPROTO_TCP, TCP_INFO)` every `--sample-ms` ms (default `20`) and writes monotonic-timestamped CSV rows via `src/common/logger.c`.
   - `build/receiver` accepts concurrent connections using detached `pthread`s and reports bytes received and elapsed time.

2. **User-Space AIMD Simulator (`include/aimd.h`, `src/sender/aimd.c`, `src/sim/`)**
   - Pure AIMD state machine (`aimd_init`, `aimd_on_ack`, `aimd_on_dupack_loss`, `aimd_on_timeout`) decoupled from sockets for deterministic unit testing (`tests/test_aimd.c`).
   - `build/sim_sender` and `build/sim_receiver` implement a custom UDP protocol (1200-byte MSS segments, cumulative ACKs, 3 dup-ACK fast retransmit, RTT-based packet pacing, Jacobson/Karels RTT/RTO with 200 ms floor) emitting the exact same CSV schema as the real sender.

3. **Network Emulation & Experiment Runner (`scripts/`, `experiments/`)**
   - `scripts/netns_setup.sh` / `netns_teardown.sh` isolate sender (`tav-snd`, `10.10.0.1/24`) and receiver (`tav-rcv`, `10.10.0.2/24`) across a `veth` pair.
   - `scripts/netem_apply.sh` shapes bottleneck bandwidth, RTT, and packet loss.
   - `scripts/run_experiment.sh` and `scripts/run_matrix.sh` automate single runs and the matrix; `run_experiment.sh` polls up to 30 s for receiver drain and falls back to sender byte/time logs.

4. **Visualization & Validation (`viz/`, `scripts/validate_retrans.py`)**
   - Headless Matplotlib (`Agg`) scripts generate sawtooth, multi-flow fairness (`results/fairness.csv`), comparison, and matrix plots into `results/figures/`.
   - `scripts/validate_retrans.py` cross-checks `tshark` dual-veth pcap retransmission counts against `TCP_INFO` `tcpi_total_retrans`.

## 2. Two Approaches: Kernel Reno + `TCP_INFO` vs. UDP AIMD Simulator

| Aspect | Real Kernel TCP (`sender`) | UDP AIMD Simulator (`sim_sender`) |
| --- | --- | --- |
| Congestion control | Linux kernel `reno` / `cubic` | Custom C11 AIMD (`src/sender/aimd.c`) |
| Telemetry source | `getsockopt(TCP_INFO)` every 20 ms | Direct state inspection + event-driven logging |
| Loss detection | Kernel SACK/RACK/Reno + RTO | 3 duplicate ACKs (`loss`) + 200 ms min RTO (`timeout`) |
| Why both? | Shows real Linux TCP behavior under `netem` | Exposes textbook AIMD equations without kernel SACK/PRR |

## 3. CSV Schema

Every flow log (`results/raw/<scenario>_flow<k>.csv`) uses:

```text
t_ms,flow_id,cwnd,cwnd_bytes,ssthresh,rtt_us,retrans,event
```

- `t_ms`: milliseconds since `logger_open()` using `CLOCK_MONOTONIC`.
- `cwnd`: congestion window in segments (MSS units).
- `cwnd_bytes`: `cwnd * tcpi_snd_mss` (real) or `cwnd * 1200` (sim).
- `ssthresh`: slow-start threshold in segments (`2147483647` / `0x7fffffff` means unset; masked in plots).
- `rtt_us`: smoothed RTT in microseconds.
- `retrans`: cumulative retransmitted segments/events.
- `event`: `start`, `sample`, `retrans` (real), `loss` / `timeout` (sim), `end`.

## 4. Network Emulation & Buffer Choices

- **Symmetric RTT split:** `netem_apply.sh <delay_ms> <loss_pct> <bw_mbit>` applies `delay_ms / 2` on `veth-snd` egress and `delay_ms / 2` on `veth-rcv` egress so total propagation RTT equals `delay_ms`.
- **Bottleneck + bounded queue:** `tbf` is attached at root on `veth-snd` (`burst 32768`, `limit = max(65536, bw_mbit * 125 * delay_ms)` bytes, i.e., ~1× BDP). `netem` is attached as child `parent 1:1` with `limit = max(45, BDP_BYTES / 1448)` packets.
  - *Why:* Linux `netem` defaults to `limit 1000` packets (~1.5 MB). During smoke testing at 10 Mbit/s / 50 ms RTT, an unbounded `limit 1000` caused 2 s of bufferbloat (`cwnd` grew to 3263 segments). Bounding `netem limit` to ~1× BDP produces clean AIMD sawtooths.

## 5. Simulator Pacing Investigation

- **Original unpaced `sim_baseline`:** `5.220 Mbit/s` with `16` retransmissions (`0%` loss, `50 ms`, `10 Mbit/s`).
- **Larger `tbf` burst test (`burst 131072`, `limit 131072`, `netem limit 90`):** `sim_baseline` jumped to `9.286 Mbit/s` (`3` retransmissions), confirming that 0-µs micro-bursts from `sim_sender` were overflowing `tbf burst 32768`.
- **Adopted fix (RTT-based pacing in `sim_sender.c`):** Spacing segments by `0.9 * srtt_ms / win_segs` (capped at `5 ms`) against the unchanged `netem_apply.sh` (`burst 32768`) raised `sim_baseline` to `9.016 Mbit/s` (`0` retransmissions).

## 6. Sampling Interval

The default sampling interval is `20 ms` (`--sample-ms 20`). Across all runs, total CSV volume is ~2.1 MB, well below the 20 MB threshold, so `--sample-ms 20` was retained.

## 7. Limitations

1. **WSL2 virtualized kernel & timer jitter:** `nanosleep` and `netem` timers experience occasional millisecond-level scheduling jitter under WSL2.
2. **Simulator vs. kernel gap under loss:** Under 1% and 5% loss, `sim_sender` achieves lower throughput (`1.901` and `0.750 Mbit/s`) than kernel Reno (`3.575` and `1.884 Mbit/s`). *Hypothesis (unverified):* Linux Reno uses SACK/RACK and PRR, whereas `sim_sender` lacks SACK/NewReno partial-ACK recovery and uses a 200 ms minimum RTO.
3. **Loopback excluded:** Loopback (`127.0.0.1`) has near-zero RTT and 64 KiB MTU/MSS, so all experiments use `tav-snd`/`tav-rcv` namespaces with 1500-byte `veth` MTU.
4. **Pcap vs. `TCP_INFO` discrepancy:** `tshark` detected `16` retransmissions on both `veth-snd` and `veth-rcv` vs. `53` `tcpi_total_retrans`. *Hypothesis (unverified):* TSO/GSO super-frames on `veth` combine multiple MSS segments into fewer wire frames, and `tshark` heuristics may undercount kernel retransmissions.

## 8. Decision Log

- Used `double` for `cwnd` and `ssthresh` in `struct aimd_state` for exact `+1/cwnd` CA increments.
- Used detached `pthread`s in `build/receiver` so multi-flow tests (`FLOWS=2, 4`) run concurrently on port 5001.
- Added `next_seq = base_seq + 1` on RTO and accepted cumulative ACKs `> next_seq` in `sim_sender.c` to prevent post-RTO window stalls.
- Added RTT-based pacing in `sim_sender.c` to eliminate `tbf` micro-burst drops without altering `netem_apply.sh`.
- Extended `run_experiment.sh` drain poll to 30 s with sender-log fallback, eliminating `0.000 Mbit/s` measurements.
