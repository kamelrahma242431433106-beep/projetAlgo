# FILE: plots.py -- reads results.csv produced by the benchmark, then creates summary
# tables (CSV files), graphs (PNG files) and prints correctness checks.

# Module description (docstring): what the script does
# How to install the libraries and run it
# End of the docstring
"""Genere tableaux, graphiques et verifications a partir de results.csv
Usage :  pip install pandas matplotlib   puis   python plots.py
"""
import pandas as pd  # pandas handles data tables
import matplotlib  # matplotlib draws the graphs
matplotlib.use("Agg")  # "Agg" draws into files without opening a window
import matplotlib.pyplot as plt  # pyplot is the plotting interface

df = pd.read_csv("results.csv", dtype={"valid": str, "matches_ref": str, "instance_id": str})  # Load the results, keeping these three columns as text
ok = df[df.status == "OK"].copy()  # Keep only the successful runs
for c in ("time_ms", "peak_heap_kb", "value", "ref"):  # For each numeric column
    ok[c] = pd.to_numeric(ok[c], errors="coerce")  # convert it to numbers (invalid entries become empty)

t = ok.groupby(["algo", "n"]).time_ms.mean().reset_index()  # Average time for each algorithm and size
m = ok.groupby(["algo", "n"]).peak_heap_kb.mean().reset_index()  # Average peak memory for each algorithm and size

# ---------- Tableaux ----------
t.pivot(index="n", columns="algo", values="time_ms").to_csv("table_times_ms.csv")  # Table of times: one row per n, one column per algorithm
m.pivot(index="n", columns="algo", values="peak_heap_kb").to_csv("table_memory_kb.csv")  # Same table for memory
ok.groupby(["algo", "family", "n"]).time_ms.mean().reset_index().pivot_table(index=["family", "n"], columns="algo", values="time_ms").to_csv("table_times_by_family.csv")  # Table of times detailed by instance family
fails = df[df.status != "OK"].groupby(["algo", "n", "status"]).size().reset_index(name="count")  # Count the failed runs per algorithm, size and status
fails.to_csv("table_timeouts.csv", index=False)  # Save that count

# ---------- Graphiques ----------
def plot(algos, title, fname, col="time_ms", ylabel="Average execution time (ms)", data=t):  # Function that draws one graph for a list of algorithms
    plt.figure(figsize=(7, 4.5))  # Create a new figure of 7 x 4.5 inches
    for a in algos:  # For each algorithm
        s = data[data.algo == a]  # select its data
        if len(s):  # If there is at least one point
            plt.plot(s.n, s[col], marker="o", label=a)  # draw its curve with a dot on each point
    plt.xscale("log"); plt.yscale("log")  # Use logarithmic scales on both axes
    plt.xlabel("Number of items n"); plt.ylabel(ylabel); plt.title(title)  # Axis labels and title
    plt.legend(); plt.grid(True, which="both", alpha=0.3); plt.tight_layout()  # Legend, light grid and tidy layout
    plt.savefig(fname, dpi=200); plt.close()  # Save the image at 200 dpi and close the figure

plot(["dfs_recursive", "dfs_iterative", "bfs"], "Exhaustive search", "graph_exhaustive.png")  # Graph comparing the exhaustive searches
plot(["dp_topdown", "dp_bottomup"], "Dynamic programming: top-down vs bottom-up", "graph_dp.png")  # Graph comparing the two DP versions
plot(["dfs_recursive", "dfs_iterative", "bfs", "dp_topdown", "dp_bottomup"],  # Graph of exhaustive search vs DP: list of algorithms
     "Exhaustive search vs dynamic programming", "graph_exh_vs_dp.png")  # its title and file name
plot(["greedy_value", "greedy_weight", "greedy_ratio"], "Fractional knapsack: greedy strategies", "graph_greedy.png")  # Graph comparing the greedy strategies
plot(["dfs_recursive", "dfs_iterative", "bfs", "dp_topdown", "dp_bottomup"], "Peak heap memory",  # Memory graph: list of algorithms and title
     "graph_memory.png", col="peak_heap_kb", ylabel="Peak heap memory (KB)", data=m)  # file name, memory column, axis label and memory data

# ---------- Qualite des strategies gloutonnes ----------
g = ok[ok.algo.str.startswith("greedy")].copy()  # Keep only the greedy results
g["gap"] = g.ref - g.value  # Gap = optimal value minus value obtained
g["gap_pct"] = 100 * g.gap / g.ref  # Same gap as a percentage of the optimum
g.groupby(["algo", "n"])[["gap", "gap_pct"]].mean().reset_index().to_csv("table_greedy_gap.csv", index=False)  # Save the average gap per algorithm and size

# ---------- Verifications de correction ----------
exact = ["dfs_recursive", "dfs_iterative", "bfs", "dp_topdown", "dp_bottomup"]  # Names of the exact algorithms
e = ok[ok.algo.isin(exact)]  # Keep only their results
disagree = (e.groupby(["n", "instance_id"]).value.nunique() > 1).sum()  # Count instances where they found different values
print("Instances ou les algos exacts donnent des valeurs differentes :", disagree)  # Print that count
print("Solutions invalides (valid=0)                                 :", (ok.valid == "0").sum())  # Print the number of invalid solutions
print("0/1 : valeurs differentes de la reference (matches_ref=0)     :", ((ok.matches_ref == "0") & ok.algo.isin(exact)).sum())  # Print how many exact results differ from the reference
print("Fractionnaire : strategies non optimales (matches_ref=0)      :\n", ok[(ok.matches_ref == "0") & ok.algo.str.startswith("greedy")].groupby("algo").size().to_string())  # Print how often each greedy strategy was not optimal
print("Timeouts / erreurs memoire :\n", fails.to_string(index=False) if len(fails) else "aucun")  # Print the failures, or "aucun" (none)
print("Fichiers generes : table_*.csv, graph_*.png")  # Announce the generated files