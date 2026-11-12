"""Figures from results/compare.csv and results/path.csv.  uv run --with matplotlib --with pandas scripts/plots.py"""

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import pandas as pd

ACCENT, DARK, GREY, LIGHT = "#b3261e", "#222222", "#8a8a8a", "#d9d9d9"
plt.rcParams.update({"font.family": "sans-serif", "font.size": 9, "axes.spines.top": False, "axes.spines.right": False,
                     "figure.dpi": 150, "savefig.bbox": "tight", "text.color": DARK, "axes.labelcolor": DARK,
                     "axes.edgecolor": DARK, "xtick.color": DARK, "ytick.color": DARK, "axes.titlesize": 9})

c = pd.read_csv("results/compare.csv")
fig, (a, b) = plt.subplots(1, 2, figsize=(9.5, 3))
s = c[c.group == "spread"]
a.bar(s.x - 0.1, s.spread_pnl, 0.2, color=LIGHT, label="earned at the quote")
a.bar(s.x + 0.1, s.inventory_pnl, 0.2, color=GREY, label="lost holding inventory")
a.plot(s.x, s.mean_pnl, color=ACCENT, marker="o", ms=3, label="net")
a.axhline(0, color=DARK, lw=0.6)
a.set_xlabel("half-spread, ticks")
a.set_ylabel("mean session profit")
a.set_title("fixed spread: tighter quotes earn more and lose more", loc="left")
a.legend(frameon=False, fontsize=8)
for grp, color, label in (("control", DARK, "no control"), ("limit", GREY, "hard inventory limit"), ("skew", ACCENT, "Avellaneda-Stoikov skew")):
    g = c[c.group == grp]
    b.scatter(g.std_pnl, g.mean_pnl, color=color, s=22, label=label, zorder=3)
    if grp == "skew":
        for _, r in g.iterrows():
            b.annotate(f"{r.x:g}", (r.std_pnl, r.mean_pnl), textcoords="offset points", xytext=(4, 4), fontsize=7, color=ACCENT)
b.set_xscale("log")
b.set_xticks([300, 500, 1000, 2000, 5000], ["300", "500", "1,000", "2,000", "5,000"])
b.minorticks_off()
b.set_xlabel("standard deviation of session profit (log scale)")
b.set_ylabel("mean session profit")
b.set_title("inventory control: same profit, a tenth of the risk", loc="left")
b.legend(frameon=False, fontsize=8, loc="upper right")
fig.savefig("results/compare.png")

p = pd.read_csv("results/path.csv")
fig, ax = plt.subplots(3, 1, figsize=(9.5, 5.2), sharex=True)
ax[0].plot(p.event, p.mid, color=DARK, lw=0.8)
ax[0].set_title("mid price", loc="left")
ax[1].plot(p.event, p.inv_fixed / 10, color=GREY, lw=0.8, label="fixed spread")
ax[1].plot(p.event, p.inv_as / 10, color=ACCENT, lw=0.8, label="Avellaneda-Stoikov skew")
ax[1].set_title("inventory, lots", loc="left")
ax[1].legend(frameon=False, fontsize=8, ncol=2)
ax[2].plot(p.event, p.pnl_fixed, color=GREY, lw=0.8)
ax[2].plot(p.event, p.pnl_as, color=ACCENT, lw=0.8)
ax[2].set_title("profit, marked to the mid", loc="left")
ax[2].set_xlabel("event")
fig.savefig("results/path.png")
