# Pcap vs. CSV Retransmission Validation

- **Sender-side Pcap (`veth-snd`):** `results/raw/m_d50_l1_bw10_f1_reno_snd.pcap`
- **Receiver-side Pcap (`veth-rcv`):** `results/raw/m_d50_l1_bw10_f1_reno_rcv.pcap`
- **CSV:** `results/raw/m_d50_l1_bw10_f1_reno_flow1.csv`
- **Sender-side Pcap retransmissions (`tshark`):** 16
- **Receiver-side Pcap retransmissions (`tshark`):** 16
- **CSV `tcpi_total_retrans`:** 53
- **CSV `cwnd` drop events:** 43

## Per-Interval Comparison (3 s bins)

| Interval (s) | Sender Pcap (`veth-snd`) | Receiver Pcap (`veth-rcv`) | CSV `retrans` Delta | CSV `cwnd` Drops |
| --- | ---: | ---: | ---: | ---: |
| 0.0–3.0 | 5 | 5 | 11 | 9 |
| 3.0–6.0 | 6 | 6 | 14 | 10 |
| 6.0–9.0 | 1 | 1 | 7 | 8 |
| 9.0–12.0 | 3 | 3 | 9 | 8 |
| 12.0–15.0 | 1 | 1 | 12 | 8 |
| 15.0–18.0 | 0 | 0 | 0 | 0 |

## Assessment

On `veth-snd` (sender side, before `netem` drops), `tshark` detected 16 retransmission(s), compared to 53 reported by kernel `TCP_INFO` `tcpi_total_retrans` (difference: -37 segment(s)) and 43 `cwnd` drop event(s). On `veth-rcv` (receiver side, after `netem` drops), `tshark` detected 16 retransmission(s) (difference vs. `tcpi_total_retrans`: -37 segment(s)).

Hypothesis for the gap between `tshark` (16) and `tcpi_total_retrans` (53): with TSO/GSO enabled on `veth`, a single retransmitted GSO super-frame on the wire can carry multiple 1448-byte MSS segments that `tcpi_total_retrans` counts individually, and `tshark` retransmission heuristics may not flag every kernel-retransmitted segment. Both hypotheses are unverified here.
