#!/usr/bin/env python3
"""Plot throughput vs loss from results/summary.csv across delay & bandwidth."""

import argparse
import csv
import os
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt


def main():
    parser = argparse.ArgumentParser(description="Plot matrix throughput vs loss")
    parser.add_argument("summary_csv", help="Path to results/summary.csv")
    parser.add_argument("--out", required=True, help="Output PNG path")
    args = parser.parse_args()

    rows = []
    with open(args.summary_csv, newline="") as f:
        for row in csv.DictReader(f):
            if (row["mode"] == "real" and int(row["flows"]) == 1
                    and row["cc"] == "reno" and row["status"] == "ok"):
                rows.append({
                    "delay": int(row["delay_ms"]),
                    "loss": float(row["loss_pct"]),
                    "bw": int(row["bw_mbit"]),
                    "tput": float(row["throughput_mbps"]),
                })

    if not rows:
        raise SystemExit("No matching 1-flow real Reno rows in summary.csv")

    bws = sorted({r["bw"] for r in rows})
    delays = sorted({r["delay"] for r in rows})

    fig, axes = plt.subplots(1, len(bws), figsize=(4.5 * len(bws), 4.5), sharey=False)
    if len(bws) == 1:
        axes = [axes]

    for ax, bw in zip(axes, bws):
        for d in delays:
            pts = sorted(
                [(r["loss"], r["tput"]) for r in rows if r["bw"] == bw and r["delay"] == d],
                key=lambda x: x[0],
            )
            if pts:
                ax.plot([p[0] for p in pts], [p[1] for p in pts],
                        marker="o", linewidth=1.6, label=f"RTT={d} ms")
        ax.axhline(bw, color="#888888", linestyle="--", linewidth=0.9,
                   label=f"Cap ({bw} Mbps)")
        ax.set_title(f"Bottleneck = {bw} Mbit/s")
        ax.set_xlabel("Packet Loss (%)")
        ax.set_ylabel("Throughput (Mbit/s)")
        ax.set_xticks(sorted({r["loss"] for r in rows}))
        ax.grid(True, linestyle=":", alpha=0.6)
        ax.legend(loc="best", fontsize=8)

    fig.suptitle("TCP Reno Throughput vs. Packet Loss & RTT", fontsize=13)
    fig.tight_layout()

    os.makedirs(os.path.dirname(args.out) or ".", exist_ok=True)
    fig.savefig(args.out, dpi=150)
    plt.close(fig)
    print(f"Saved {args.out}")


if __name__ == "__main__":
    main()
