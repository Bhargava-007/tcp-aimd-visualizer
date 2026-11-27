# Pcap vs. CSV Retransmission Validation

- **Pcap:** `results/raw/m_d50_l1_bw10_f1_reno.pcap`
- **CSV:** `results/raw/m_d50_l1_bw10_f1_reno_flow1.csv`
- **Pcap retransmissions (`tshark`):** 18
- **CSV `tcpi_total_retrans`:** 53
- **CSV `cwnd` drop events:** 50

## Per-Interval Comparison

| Interval (s) | Pcap Retrans (`tshark`) | CSV `retrans` Delta | CSV `cwnd` Drops |
| --- | ---: | ---: | ---: |
| 0.0–3.0 | 12 | 15 | 20 |
| 3.0–6.0 | 2 | 7 | 5 |
| 6.0–9.0 | 1 | 9 | 9 |
| 9.0–12.0 | 0 | 8 | 5 |
| 12.0–15.0 | 3 | 13 | 10 |
| 15.0–18.0 | 0 | 1 | 1 |

## Assessment

Total pcap retransmissions detected by `tshark` on `veth-rcv` (18) are lower than the sender's kernel `TCP_INFO` `tcpi_total_retrans` (53) (difference: 35 segments; `cwnd` drops: 50). This discrepancy is expected because `tcpdump` captures on `veth-rcv` *after* `netem` has already dropped packets on `veth-snd` egress: when the original segment is dropped before reaching `veth-rcv`, the receiver-side capture sees the sender's retransmission as the first arrival of that sequence number rather than a duplicate. Thus, `tshark` on `veth-rcv` undercounts sender-side retransmissions, while `tcpi_total_retrans` tracks all segments retransmitted by the sender (53 retransmissions vs. 50 `cwnd` drop events).
