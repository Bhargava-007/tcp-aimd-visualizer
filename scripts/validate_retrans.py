#!/usr/bin/env python3
"""Compare sender-side & receiver-side pcap retransmissions against CSV events."""

import argparse
import csv
import math
import os
import shutil
import subprocess


def parse_pcap_retrans_tshark(pcap_path):
    cmd = [
        "tshark", "-r", pcap_path,
        "-Y", "tcp.analysis.retransmission || tcp.analysis.fast_retransmission",
        "-T", "fields", "-e", "frame.time_relative"
    ]
    res = subprocess.run(cmd, capture_output=True, text=True, check=True)
    times = []
    for line in res.stdout.splitlines():
        line = line.strip()
        if line:
            times.append(float(line))
    return times


def parse_csv_events(csv_path):
    """Return (duration_s, retrans_times, cwnd_drop_times, total_retrans)."""
    retrans_times = []
    drop_times = []
    prev_retrans = None
    prev_cwnd = None
    max_t = 0.0
    total_retrans = 0

    with open(csv_path, newline="") as f:
        for row in csv.DictReader(f):
            t_s = float(row["t_ms"]) / 1000.0
            max_t = max(max_t, t_s)
            cwnd = int(row["cwnd"])
            retrans = int(row["retrans"])
            total_retrans = retrans

            if prev_retrans is not None and retrans > prev_retrans:
                for _ in range(retrans - prev_retrans):
                    retrans_times.append(t_s)
            if prev_cwnd is not None and cwnd < prev_cwnd:
                drop_times.append(t_s)

            prev_retrans = retrans
            prev_cwnd = cwnd

    return max_t, retrans_times, drop_times, total_retrans


def bin_counts(times, nbins, bin_s):
    bins = [0] * nbins
    for t in times:
        b = min(nbins - 1, max(0, int(t / bin_s)))
        bins[b] += 1
    return bins


def main():
    parser = argparse.ArgumentParser(description="Validate dual-veth pcaps vs CSV")
    parser.add_argument("--snd-pcap", required=True, help="Sender-side pcap (veth-snd)")
    parser.add_argument("--rcv-pcap", required=True, help="Receiver-side pcap (veth-rcv)")
    parser.add_argument("--csv", required=True, help="Input flow CSV path")
    parser.add_argument("--out", default="results/validation.md",
                        help="Output markdown summary")
    parser.add_argument("--bin-s", type=float, default=3.0,
                        help="Interval bin width in seconds (default: 3.0)")
    args = parser.parse_args()

    for p in (args.snd_pcap, args.rcv_pcap, args.csv):
        if not os.path.exists(p):
            raise SystemExit(f"File not found: {p}")
    if not shutil.which("tshark"):
        raise SystemExit("tshark is required for pcap retransmission analysis")

    snd_times = parse_pcap_retrans_tshark(args.snd_pcap)
    rcv_times = parse_pcap_retrans_tshark(args.rcv_pcap)
    dur_s, csv_retrans_times, csv_drop_times, csv_total = parse_csv_events(args.csv)

    nbins = max(1, int(math.ceil(dur_s / args.bin_s)))
    snd_bins = bin_counts(snd_times, nbins, args.bin_s)
    rcv_bins = bin_counts(rcv_times, nbins, args.bin_s)
    csv_bins = bin_counts(csv_retrans_times, nbins, args.bin_s)
    drop_bins = bin_counts(csv_drop_times, nbins, args.bin_s)

    diff_snd = len(snd_times) - csv_total
    diff_rcv = len(rcv_times) - csv_total

    lines = [
        "# Pcap vs. CSV Retransmission Validation",
        "",
        f"- **Sender-side Pcap (`veth-snd`):** `{args.snd_pcap}`",
        f"- **Receiver-side Pcap (`veth-rcv`):** `{args.rcv_pcap}`",
        f"- **CSV:** `{args.csv}`",
        f"- **Sender-side Pcap retransmissions (`tshark`):** {len(snd_times)}",
        f"- **Receiver-side Pcap retransmissions (`tshark`):** {len(rcv_times)}",
        f"- **CSV `tcpi_total_retrans`:** {csv_total}",
        f"- **CSV `cwnd` drop events:** {len(csv_drop_times)}",
        "",
        "## Per-Interval Comparison (3 s bins)",
        "",
        "| Interval (s) | Sender Pcap (`veth-snd`) | Receiver Pcap (`veth-rcv`) | CSV `retrans` Delta | CSV `cwnd` Drops |",
        "| --- | ---: | ---: | ---: | ---: |",
    ]

    for b in range(nbins):
        lo = b * args.bin_s
        hi = (b + 1) * args.bin_s
        lines.append(
            f"| {lo:.1f}–{hi:.1f} | {snd_bins[b]} | {rcv_bins[b]} | {csv_bins[b]} | {drop_bins[b]} |"
        )

    lines.extend([
        "",
        "## Assessment",
        "",
        (
            f"On `veth-snd` (sender side, before `netem` drops), `tshark` detected "
            f"{len(snd_times)} retransmission(s), compared to {csv_total} reported by "
            f"kernel `TCP_INFO` `tcpi_total_retrans` (difference: {diff_snd:+d} segment(s)) "
            f"and {len(csv_drop_times)} `cwnd` drop event(s). "
            f"On `veth-rcv` (receiver side, after `netem` drops), `tshark` detected "
            f"{len(rcv_times)} retransmission(s) (difference vs. `tcpi_total_retrans`: "
            f"{diff_rcv:+d} segment(s))."
        ),
        "",
        (
            "Hypothesis for any remaining gap between `veth-snd` `tshark` and "
            "`tcpi_total_retrans`: `tshark` classifies retransmissions by sequence "
            "numbers seen on the wire (including TSO/GSO-segmented frames or spurious "
            "retransmissions), whereas `tcpi_total_retrans` counts kernel-level "
            "retransmitted segments; `veth-rcv` sees fewer retransmissions when the "
            "original segment was dropped by `netem` before reaching `veth-rcv`."
        ),
        "",
    ])

    os.makedirs(os.path.dirname(args.out) or ".", exist_ok=True)
    with open(args.out, "w") as f:
        f.write("\n".join(lines))

    print("\n".join(lines))


if __name__ == "__main__":
    main()
