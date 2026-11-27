#!/usr/bin/env python3
"""Plot cwnd (segments), ssthresh, and loss/retrans/timeout events vs time."""

import argparse
import csv
import os
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

UNSET_SSTHRESH = 2147483647


def load_csv(path):
    t_s, cwnd, ssthresh, events = [], [], [], []
    with open(path, newline="") as f:
        reader = csv.DictReader(f)
        for row in reader:
            t_s.append(float(row["t_ms"]) / 1000.0)
            cwnd.append(float(row["cwnd"]))
            ss = int(row["ssthresh"])
            ssthresh.append(None if ss >= UNSET_SSTHRESH else float(ss))
            events.append(row["event"].strip())
    return t_s, cwnd, ssthresh, events


def main():
    parser = argparse.ArgumentParser(description="Plot cwnd sawtooth from CSV")
    parser.add_argument("csv", help="Input flow CSV path")
    parser.add_argument("--out", help="Output PNG path")
    parser.add_argument("--title", help="Plot title")
    args = parser.parse_args()

    t_s, cwnd, ssthresh, events = load_csv(args.csv)
    if not t_s:
        raise SystemExit(f"Empty CSV: {args.csv}")

    out_path = args.out
    if not out_path:
        base = os.path.splitext(os.path.basename(args.csv))[0]
        out_path = f"{base}_cwnd.png"

    title = args.title
    if not title:
        base = os.path.splitext(os.path.basename(args.csv))[0]
        title = f"AIMD Congestion Window: {base}"

    fig, ax = plt.subplots(figsize=(10, 5))
    ax.plot(t_s, cwnd, label="cwnd (segments)", color="#1f77b4", linewidth=1.4)

    ss_t = [t for t, s in zip(t_s, ssthresh) if s is not None]
    ss_v = [s for s in ssthresh if s is not None]
    if ss_t:
        ax.step(ss_t, ss_v, where="post", label="ssthresh (segments)",
                color="#ff7f0e", linestyle="--", linewidth=1.2, alpha=0.85)

    loss_t = [t for t, e in zip(t_s, events) if e in ("loss", "retrans")]
    loss_c = [c for c, e in zip(cwnd, events) if e in ("loss", "retrans")]
    if loss_t:
        ax.scatter(loss_t, loss_c, marker="v", color="#d62728", s=38,
                   zorder=5, label="loss / retrans")

    to_t = [t for t, e in zip(t_s, events) if e == "timeout"]
    to_c = [c for c, e in zip(cwnd, events) if e == "timeout"]
    if to_t:
        ax.scatter(to_t, to_c, marker="x", color="#111111", s=45,
                   zorder=6, label="timeout (RTO)")

    ax.set_xlabel("Time (s)")
    ax.set_ylabel("Window (segments)")
    ax.set_title(title)
    ax.grid(True, linestyle=":", alpha=0.6)
    ax.legend(loc="best")
    fig.tight_layout()

    os.makedirs(os.path.dirname(out_path) or ".", exist_ok=True)
    fig.savefig(out_path, dpi=150)
    plt.close(fig)
    print(f"Saved {out_path}")


if __name__ == "__main__":
    main()
