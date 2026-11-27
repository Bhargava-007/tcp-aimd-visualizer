#!/usr/bin/env python3
"""Side-by-side cwnd comparison (e.g., Reno vs Cubic or Real vs Sim)."""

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
        for row in csv.DictReader(f):
            t_s.append(float(row["t_ms"]) / 1000.0)
            cwnd.append(float(row["cwnd"]))
            ss = int(row["ssthresh"])
            ssthresh.append(None if ss >= UNSET_SSTHRESH else float(ss))
            events.append(row["event"].strip())
    return t_s, cwnd, ssthresh, events


def plot_panel(ax, path, label):
    t_s, cwnd, ssthresh, events = load_csv(path)
    ax.plot(t_s, cwnd, label="cwnd (segments)", color="#1f77b4", linewidth=1.3)
    ss_t = [t for t, s in zip(t_s, ssthresh) if s is not None]
    ss_v = [s for s in ssthresh if s is not None]
    if ss_t:
        ax.step(ss_t, ss_v, where="post", label="ssthresh",
                color="#ff7f0e", linestyle="--", linewidth=1.1, alpha=0.85)
    lt = [t for t, e in zip(t_s, events) if e in ("loss", "retrans")]
    lc = [c for c, e in zip(cwnd, events) if e in ("loss", "retrans")]
    if lt:
        ax.scatter(lt, lc, marker="v", color="#d62728", s=30, zorder=5,
                   label="loss/retrans")
    tt = [t for t, e in zip(t_s, events) if e == "timeout"]
    tc = [c for c, e in zip(cwnd, events) if e == "timeout"]
    if tt:
        ax.scatter(tt, tc, marker="x", color="#111111", s=35, zorder=6,
                   label="timeout")
    ax.set_title(label)
    ax.set_xlabel("Time (s)")
    ax.set_ylabel("Window (segments)")
    ax.grid(True, linestyle=":", alpha=0.6)
    ax.legend(loc="best", fontsize=8)


def main():
    parser = argparse.ArgumentParser(description="Side-by-side cwnd comparison")
    parser.add_argument("--left", required=True, help="Left CSV path")
    parser.add_argument("--left-label", required=True, help="Left panel title")
    parser.add_argument("--right", required=True, help="Right CSV path")
    parser.add_argument("--right-label", required=True, help="Right panel title")
    parser.add_argument("--title", required=True, help="Overall figure title")
    parser.add_argument("--out", required=True, help="Output PNG path")
    args = parser.parse_args()

    fig, (ax1, ax2) = plt.subplots(1, 2, figsize=(12, 4.8), sharey=True)
    plot_panel(ax1, args.left, args.left_label)
    plot_panel(ax2, args.right, args.right_label)
    fig.suptitle(args.title, fontsize=13)
    fig.tight_layout()

    os.makedirs(os.path.dirname(args.out) or ".", exist_ok=True)
    fig.savefig(args.out, dpi=150)
    plt.close(fig)
    print(f"Saved {args.out}")


if __name__ == "__main__":
    main()
