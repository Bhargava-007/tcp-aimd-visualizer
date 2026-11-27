#!/usr/bin/env python3
"""Optional interactive live plot tailing a flow CSV (requires a display)."""

import argparse
import csv
import os
import sys
import time


def main():
    parser = argparse.ArgumentParser(description="Optional live cwnd CSV viewer")
    parser.add_argument("csv", help="CSV file to tail")
    parser.add_argument("--interval", type=float, default=0.25,
                        help="Poll interval in seconds (default: 0.25)")
    args = parser.parse_args()

    if not os.environ.get("DISPLAY") and not os.environ.get("WAYLAND_DISPLAY"):
        print("No graphical display detected (DISPLAY/WAYLAND_DISPLAY unset); "
              "use viz/plot_cwnd.py for headless PNG generation.", file=sys.stderr)
        sys.exit(0)

    import matplotlib.pyplot as plt
    plt.ion()
    fig, ax = plt.subplots(figsize=(9, 4.5))
    line, = ax.plot([], [], color="#1f77b4", linewidth=1.4)
    ax.set_xlabel("Time (s)")
    ax.set_ylabel("cwnd (segments)")
    ax.set_title(f"Live cwnd: {os.path.basename(args.csv)}")
    ax.grid(True, linestyle=":", alpha=0.6)

    try:
        while True:
            if os.path.exists(args.csv):
                t_s, cwnd = [], []
                with open(args.csv, newline="") as f:
                    for row in csv.DictReader(f):
                        t_s.append(float(row["t_ms"]) / 1000.0)
                        cwnd.append(float(row["cwnd"]))
                if t_s:
                    line.set_data(t_s, cwnd)
                    ax.relim()
                    ax.autoscale_view()
                    fig.canvas.draw()
                    fig.canvas.flush_events()
            time.sleep(args.interval)
    except KeyboardInterrupt:
        pass


if __name__ == "__main__":
    main()
