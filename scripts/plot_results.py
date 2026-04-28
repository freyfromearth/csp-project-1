#!/usr/bin/env python3

# this script reads benchmark CSV files and creates simple PNG plots in results/plots/
# scaling plots and affinity plots

from __future__ import annotations

import csv
from collections import defaultdict
from pathlib import Path

import matplotlib
matplotlib.use("Agg")

import matplotlib.pyplot as plt

# return absolute path to the project root directory
def project_root() -> Path:
    return Path(__file__).resolve().parent.parent

# read csv file and return list of rows (each row is a dict)
def read_csv_rows(csv_path: Path) -> list[dict]:
    rows: list[dict] = []
    
    if not csv_path.exists():
        print(f"[warning] CSV file not found: {csv_path}")
        return rows
    
    with csv_path.open("r", newline="") as f:
        reader = csv.DictReader(f)
        
        for raw in reader:
            row = {
                "algo": raw["algo"],
                "threads": int(raw["threads"]),
                "bits": int(raw["bits"]),
                "n_tuples": int(raw["n_tuples"]),
                "pin": int(raw["pin"]),
                "repeats": int(raw["repeats"]),
                "seconds": float(raw["seconds"]),
                "mtuples_per_sec": float(raw["mtuples_per_sec"]),
            }
            rows.append(row)
        
    return rows


def ensure_plot_dir() -> Path:
    outdir = project_root() / "results" / "plots"
    outdir.mkdir(parents=True, exist_ok=True)
    return outdir

def plot_scaling(rows: list[dict], outdir: Path) -> None:
    if not rows:
        print("[info] No scaling rows to plot")
        return
    
    rows_by_algo: dict[str, list[dict]] = defaultdict(list)
    for row in rows:
        rows_by_algo[row["algo"]].append(row)
        
    for algo, algo_rows in rows_by_algo.items():
        plt.figure(figsize=(8, 5))
        
        # collect all thread counts that appear for this algo
        thread_vals = sorted({row["threads"] for row in algo_rows})
        
        for threads in thread_vals:
            # keep only rows for this specific thread count
            thread_rows = [row for row in algo_rows if row ["threads"] == threads]
            
            # sort by bits
            thread_rows.sort(key=lambda r: r["bits"])
            
            x = [row["bits"] for row in thread_rows]
            y = [row["mtuples_per_sec"] for row in thread_rows]
            
            # plot one line per thread count
            plt.plot(x, y, marker="o", label=f"{threads} threads")
        
        plt.title(f"Scaling plot: {algo}")
        plt.xlabel("Hash bits")
        plt.ylabel("Throughput (million tuples/sec)")
        plt.grid(True)
        plt.legend()
        
        outfile = outdir / f"scaling_{algo}.png"
        plt.tight_layout()
        plt.savefig(outfile, dpi=150)
        plt.close()
        
        print(f"[ok] Wrote {outfile}")
        
def plot_affinity(rows: list[dict], outdir: Path) -> None:
    if not rows:
        print("[info] No scaling rows to plot")
        return
    
    rows_by_algo_and_pin: dict[tuple[str, int], list[dict]] = defaultdict(list)
    for row in rows:
        key = (row["algo"], row["pin"])
        rows_by_algo_and_pin[key].append(row)
        
    for (algo, pin), group_rows in rows_by_algo_and_pin.items():
        plt.figure(figsize=(8, 5))
        
        thread_vals = sorted({row["threads"] for row in group_rows})
        
        for threads in thread_vals:
            thread_rows = [row for row in group_rows if row ["threads"] == threads]
            thread_rows.sort(key=lambda r: r["bits"])
            
            x = [row["bits"] for row in thread_rows]
            y = [row["mtuples_per_sec"] for row in thread_rows]
            
            plt.plot(x, y, marker="o", label=f"{threads} threads")
        
        pin_label = "pinned" if pin == 1 else "unpinned"
        plt.title(f"Affinity plot: {algo} ({pin_label})")
        plt.xlabel("Hash bits")
        plt.ylabel("Throughput (million tuples/sec)")
        plt.grid(True)
        plt.legend()
        
        outfile = outdir / f"affinity_{algo}_pin{pin}.png"
        plt.tight_layout()
        plt.savefig(outfile, dpi=150)
        plt.close()
        
        print(f"[ok] Wrote {outfile}")
        
def main() -> None:
    root = project_root()
    outdir = ensure_plot_dir()
    
    scaling_csv = root / "results" / "raw" / "scaling_local.csv"
    affinity_csv = root / "results" / "raw" / "affinity_local.csv"
    
    scaling_rows = read_csv_rows(scaling_csv)
    affinity_rows = read_csv_rows(affinity_csv)
    
    plot_scaling(scaling_rows, outdir)
    plot_affinity(affinity_rows, outdir)
    
    print("[done] Plot generation finished")
    
if __name__ == "__main__":
    main()