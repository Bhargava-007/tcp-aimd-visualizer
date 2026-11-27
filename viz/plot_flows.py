#!/usr/bin/env python3
"""Plot competing flows' cwnd on one axes plus Jain's fairness index over time."""

import argparse
import csv
import os
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt


def load_flow(path):
    t_s, cwnd = [], []
    flow_id = None
    with open(path, newline="") as f:
        reader = csv.DictReader(f)
        for row in reader:
            if flow_id is None:
                flow_id = row["flow_id"]
            t_s.append(float(row["t_ms"]) / 1000.0)
            cwnd.append(float(row["cwnd"]))
    return flow_id or os.path.basename(path), t_s, cwnd


def jain_index(vals):
    n = len(vals)
    if n == 0:
        return 0.0
    s = sum(vals)
    s2 = sum(v * v for v in vals)
    if s2 == 0.0:
        return 1.0
    return (s * s) / (n * s2)


def upsert_fairness_csv(csv_path, scenario, flows_n, per_flow_str, j_idx):
    header = ["scenario", "flows", "per_flow_mean_cwnd", "jain_index"]
    rows = []
    if os.path.exists(csv_path):
        with open(csv_path, newline="") as f:
            for row in csv.DictReader(f):
                if row.get("scenario") != scenario:
                    rows.append(row)
    rows.append({
        "scenario": scenario,
        "flows": str(flows_n),
        "per_flow_mean_cwnd": per_flow_str,
        "jain_index": f"{j_idx:.4f}",
    })
    os.makedirs(os.path.dirname(csv_path) or ".", exist_ok=True)
    with open(csv_path, "w", newline="") as f:
        writer = csv.DictWriter(f, fieldnames=header)
        writer.writeheader()
        writer.writerows(rows)


def main():
    parser = argparse.ArgumentParser(description="Plot multi-flow cwnd & Jain fairness")
    parser.add_argument("csvs", nargs="+", help="Input CSV files (one per flow)")
    parser.add_argument("--out", required=True, help="Output PNG path")
    parser.add_argument("--title", default="Competing TCP Flows & Fairness")
    parser.add_argument("--fairness-csv", help="Optional path to record Jain's index")
    parser.add_argument("--scenario", help="Scenario name for fairness CSV")
    args = parser.parse_args()

    flows = [load_flow(p) for p in args.csvs]
    if not flows:
        raise SystemExit("No flow CSVs provided")

    per_flow_means = [
        sum(cwnd) / len(cwnd) if cwnd else 0.0 for _, _, cwnd in flows
    ]

    # Bin cwnd onto 100 ms buckets to compute Jain's fairness index over time.
    max_t = max(max(t) for _, t, _ in flows if t)
    bin_w = 0.1
    nbins = max(1, int(max_t / bin_w))
    bins = [[[] for _ in flows] for _ in range(nbins + 1)]
    for idx, (_, t_s, cwnd) in enumerate(flows):
        for t, c in zip(t_s, cwnd):
            b = min(nbins, int(t / bin_w))
            bins[b][idx].append(c)

    jain_t, jain_v = [], []
    for b in range(nbins + 1):
        means = [sum(cell) / len(cell) for cell in bins[b] if cell]
        if len(means) == len(flows):
            jain_t.append((b + 0.5) * bin_w)
            jain_v.append(jain_index(means))

    overall_jain = sum(jain_v) / len(jain_v) if jain_v else 0.0

    if args.fairness_csv:
        sc_name = args.scenario or os.path.splitext(os.path.basename(args.out))[0]
        per_flow_str = ";".join(f"{m:.2f}" for m in per_flow_means)
        upsert_fairness_csv(
            args.fairness_csv, sc_name, len(flows), per_flow_str, overall_jain
        )

    fig, (ax1, ax2) = plt.subplots(
        2, 1, figsize=(10, 6.5), sharex=True,
        gridspec_kw={"height_ratios": [2.2, 1.0]}
    )

    for flow_id, t_s, cwnd in flows:
        ax1.plot(t_s, cwnd, label=f"Flow {flow_id}", linewidth=1.2, alpha=0.9)

    ax1.set_ylabel("cwnd (segments)")
    ax1.set_title(f"{args.title} (Mean Jain's Fairness Index = {overall_jain:.3f})")
    ax1.grid(True, linestyle=":", alpha=0.6)
    ax1.legend(loc="best", ncol=min(4, len(flows)))

    if jain_t:
        ax2.plot(jain_t, jain_v, color="#2ca02c", linewidth=1.3,
                 label=f"Jain's J(t) (mean={overall_jain:.3f})")
    ax2.axhline(1.0, color="#888888", linestyle="--", linewidth=0.9)
    ax2.set_ylim(0.0, 1.08)
    ax2.set_xlabel("Time (s)")
    ax2.set_ylabel("Jain's Index")
    ax2.grid(True, linestyle=":", alpha=0.6)
    ax2.legend(loc="lower right")

    fig.tight_layout()
    os.makedirs(os.path.dirname(args.out) or ".", exist_ok=True)
    fig.savefig(args.out, dpi=150)
    plt.close(fig)
    print(f"Saved {args.out} (Jain={overall_jain:.4f})")


if __name__ == "__main__":
    main()
