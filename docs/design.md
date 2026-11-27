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
   - `build/sim_sender` and `build/sim_receiver` implement a custom UDP protocol (1200-byte MSS segments, cumulative ACKs, 3 dup-ACK fast retransmit, Jacobson/Karels RTT/RTO with 200 ms floor) emitting the exact same CSV schema as the real sender.

3. **Network Emulation & Experiment Runner (`scripts/`, `experiments/`)**
   - `scripts/netns_setup.sh` / `netns_teardown.sh` isolate sender (`tav-snd`, `10.10.0.1/24`) and receiver (`tav-rcv`, `10.10.0.2/24`) across a `veth` pair.
   - `scripts/netem_apply.sh` shapes bottleneck bandwidth, RTT, and packet loss.
   - `scripts/run_experiment.sh` and `scripts/run_matrix.sh` automate single runs and the 37-scenario matrix.

4. **Visualization & Validation (`viz/`, `scripts/validate_retrans.py`)**
   - Headless Matplotlib (`Agg`) scripts generate sawtooth, multi-flow fairness, comparison, and matrix plots into `results/figures/`.
   - `scripts/validate_retrans.py` cross-checks `tshark` pcap retransmission counts against `TCP_INFO` `tcpi_total_retrans`.

## 2. Two Approaches: Kernel Reno + `TCP_INFO` vs. UDP AIMD Simulator

| Aspect | Real Kernel TCP (`sender`) | UDP AIMD Simulator (`sim_sender`) |
| --- | --- | --- |
| Congestion control | Linux kernel `reno` / `cubic` | Custom C11 AIMD (`src/sender/aimd.c`) |
| Telemetry source | `getsockopt(TCP_INFO)` every 20 ms | Direct state inspection + event-driven logging |
| Loss detection | Kernel SACK/RACK/Reno + RTO | 3 duplicate ACKs (`loss`) + 200 ms min RTO (`timeout`) |
| Why both? | Shows real Linux TCP behavior under `netem` | Exposes exact textbook AIMD equations without kernel optimizations (TSO/GSO, pacing, PRR) |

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
- **Bottleneck + bounded queue:** `tbf` is attached at root on `veth-snd` (`burst 32768`, `limit = max(65536, bw_mbit * 125 * delay_ms)` bytes, i.e., ~1x BDP). `netem` is attached as child `parent 1:1` with `limit = max(45, BDP_BYTES / 1448)` packets.
  - *Why:* Linux `netem` defaults to `limit 1000` packets (~1.5 MB). During smoke testing at 10 Mbit/s / 50 ms RTT, an unbounded `limit 1000` caused 2 s of bufferbloat (`cwnd` grew to 3263 segments). Bounding `netem limit` to ~1x BDP produces clean AIMD sawtooths.

## 5. Sampling Interval

The default sampling interval is `20 ms` (`--sample-ms 20`). Across all 37 matrix runs (49 flow CSVs), total CSV volume is ~2.0 MB, well below the 20 MB threshold, so `--sample-ms 20` was retained for all runs.

## 6. Limitations

1. **WSL2 virtualized kernel & timer jitter:** `nanosleep` and `netem` timers experience occasional millisecond-level scheduling jitter under WSL2.
2. **Kernel TCP vs. textbook Reno:** Linux's `reno` implementation uses Proportional Rate Reduction (PRR) and TSO/GSO bursts, whereas `sim_sender` uses strict 1-packet-per-ACK/RTO AIMD without SACK/PRR.
3. **Loopback excluded:** Loopback (`127.0.0.1`) has near-zero RTT and 64 KiB MTU/MSS, so all experiments use `tav-snd`/`tav-rcv` namespaces with 1500-byte `veth` MTU.
4. **Post-`netem` pcap visibility:** Capturing on `veth-rcv` occurs *after* `netem` drops packets on `veth-snd` egress, so `tshark` undercounts retransmissions when the original segment never reached `veth-rcv`.
5. **Receiver drain timeout:** In `run_experiment.sh`, waiting up to 3 s for the receiver to drain after sender exit caused two 100 ms / 5% loss runs (`m_d100_l5_bw5_f1_reno`, `m_d100_l5_bw50_f1_reno`) to record `0.000 Mbps` in `results/summary.csv`.

## 7. Decision Log

- Used `double` for `cwnd` and `ssthresh` in `struct aimd_state` for exact `+1/cwnd` CA increments.
- Used detached `pthread`s in `build/receiver` so multi-flow tests (`FLOWS=2, 4`) run concurrently on port 5001.
- Added `next_seq = base_seq + 1` on RTO and accepted cumulative ACKs `> next_seq` in `sim_sender.c` to prevent post-RTO window stalls.
- Used `tshark` for `scripts/validate_retrans.py` (installed in environment).
