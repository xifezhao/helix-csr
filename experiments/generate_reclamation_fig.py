#!/usr/bin/env python3
"""Generate crisp grayscale single-column timeline diagram for Epoch-Coupled DelIndex Reclamation."""
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.patches import FancyBboxPatch, Rectangle

plt.rcParams.update({
    "font.family": "serif",
    "font.serif": ["Times New Roman", "Times", "DejaVu Serif"],
    "mathtext.fontset": "stix",
    "pdf.fonttype": 42,
    "ps.fonttype": 42,
})

fig, ax = plt.subplots(figsize=(3.60, 2.65), dpi=300)
ax.set_xlim(0.0, 11.45)
ax.set_ylim(-0.42, 4.05)
ax.axis("off")

lanes = [
    (3.30, "Writer"),
    (2.25, "Reader\n(r=100)"),
    (1.22, "Bg\nMerger"),
    (0.24, "DelIndex\n& RCU"),
]
for y, lbl in lanes:
    ax.plot([1.45, 11.25], [y, y], color="#C4C4C4", linewidth=0.75, zorder=1)
    ax.text(1.32, y, lbl, ha="right", va="center", fontsize=7.5, fontweight="bold", color="black")

# Unified crisp arrowhead helper (display-space proportions, never dashed/squashed)
ARROW_SOLID = dict(arrowstyle="-|>,head_length=0.42,head_width=0.20", color="black", lw=0.85,
                   shrinkA=0, shrinkB=0, mutation_scale=10)
ARROW_BI = dict(arrowstyle="<|-|>,head_length=0.40,head_width=0.19", color="black", lw=0.85,
                shrinkA=0, shrinkB=0, mutation_scale=10)

# Bottom time axis
ax.annotate("", xy=(11.32, -0.25), xytext=(1.45, -0.25), arrowprops=ARROW_SOLID)
ax.text(6.38, -0.34, "Execution Time (t)", ha="center", va="top", fontsize=7.3, color="black")

def box(x, y, w, h, text, fc="white", ec="black", lw=0.85, fs=6.3, bold=False, ls="-"):
    p = FancyBboxPatch((x, y - h/2), w, h, boxstyle="round,pad=0.04,rounding_size=0.06",
                       facecolor=fc, edgecolor=ec, linewidth=lw, linestyle=ls, zorder=4)
    ax.add_patch(p)
    ax.text(x + w/2, y, text, ha="center", va="center", fontsize=fs,
            fontweight="bold" if bold else "normal", color="black", zorder=5)

# 1. Writer lane: delete e at seq=50
box(1.55, 3.30, 1.75, 0.48, "Delete(e)\nseq = 50", fc="#EFEFEF", bold=True, fs=6.5)
# Dashed shaft + crisp solid arrowhead tip (avoids dashed/broken triangle)
ax.plot([2.42, 2.42], [3.04, 0.62], color="#333333", lw=0.85, ls="--", zorder=2)
ax.annotate("", xy=(2.42, 0.45), xytext=(2.42, 0.72),
            arrowprops=dict(arrowstyle="-|>,head_length=0.42,head_width=0.20",
                            color="#333333", lw=0.85, shrinkA=0, shrinkB=0, mutation_scale=10),
            zorder=3)

# 2. Reader lane: RCU Read Section [2.72 .. 7.56]
rcu_bg = Rectangle((2.72, 1.88), 4.84, 0.74, facecolor="#EAEAEA", edgecolor="#555555",
                   linewidth=0.7, linestyle=":", zorder=2)
ax.add_patch(rcu_bg)
ax.text(5.14, 2.68, r"RCU Read Section (Epoch $E_k$, holds $\mathrm{Chunk}_{\mathrm{old}}$)",
        ha="center", va="bottom", fontsize=6.1, style="italic", color="black")

box(2.86, 2.25, 1.98, 0.48, "Enter $E_k$\nLoad $\\mathrm{Chunk}_{\\mathrm{old}}$", fc="white", fs=6.3)
box(5.14, 2.25, 2.28, 0.50, "Scan $e \\rightarrow$ Probe\n$50 \\leq 100$: Filtered!", fc="#DCDCDC", bold=True, fs=6.3)

# 3. Bg Merger lane: generous padding, cleanly left of Reader's Probe arrow
box(2.86, 1.22, 3.16, 0.50, "Build $\\mathrm{Chunk}_{\\mathrm{new}}$ (no $e$)\nCAS dir ($r_{\\min}{=}100 > 50$)",
    fc="white", fs=6.1)

# Defer arrow from Bg Merger down to DelIndex/RCU queue
ax.annotate("", xy=(5.12, 0.46), xytext=(4.62, 0.94), arrowprops=ARROW_SOLID, zorder=5)
ax.text(3.68, 0.72, "Defer ($\\mathrm{Chunk}_{\\mathrm{old}}$,\nDelIndex[$e$]) to $E_k$",
        ha="center", va="center", fontsize=5.9, color="black",
        bbox=dict(boxstyle="round,pad=0.10", fc="white", ec="none", alpha=0.9))

# Reader Probe <-> DelIndex vertical double-headed arrow at x=6.56
ax.annotate("", xy=(6.56, 0.46), xytext=(6.56, 1.94), arrowprops=ARROW_BI, zorder=5)
ax.text(7.16, 1.22, "Probe\nDelIndex", ha="center", va="center", fontsize=5.9, style="italic",
        color="black", bbox=dict(boxstyle="round,pad=0.08", fc="white", ec="none", alpha=0.9))

# 4. DelIndex & RCU lane: retained bar [1.75 .. 7.56]
ret_bar = Rectangle((1.75, 0.04), 5.81, 0.40, facecolor="#D8D8D8", edgecolor="black",
                    linewidth=0.85, zorder=3)
ax.add_patch(ret_bar)
ax.text(4.655, 0.24, "DelIndex[$e$]=50 Retained (Early Erase Blocked)",
        ha="center", va="center", fontsize=6.0, fontweight="bold", color="black", zorder=5)

# Grace Period Boundary vertical dashed line at x=7.84
ax.plot([7.84, 7.84], [-0.15, 3.62], color="black", linewidth=1.1, linestyle="--", zorder=6)
ax.text(7.84, 3.68, "Grace Period End\n(all $E_k$ readers exit)", ha="center", va="bottom",
        fontsize=6.5, fontweight="bold", color="black")

# Safe Reclamation box after Grace Period (clean gap for full arrow shaft)
box(8.34, 0.24, 2.90, 0.62, "Safe RCU Reclaim:\nFree $\\mathrm{Chunk}_{\\mathrm{old}}$ &\nErase DelIndex[$e$]",
    fc="#EFEFEF", ec="black", lw=1.0, fs=6.2, bold=True)

ax.annotate("", xy=(8.28, 0.24), xytext=(7.58, 0.24), arrowprops=ARROW_SOLID, zorder=7)

# Callout box on right
ax.text(9.78, 2.25, "Prevents ghost edge\nresurrection for\n$r=100$ reader",
        ha="center", va="center", fontsize=6.2, style="italic", color="#222222",
        bbox=dict(boxstyle="round,pad=0.22", fc="#F7F7F7", ec="#666666", lw=0.65, ls="--"))

plt.tight_layout(pad=0.12)
plt.savefig("figures/fig_delindex_reclamation.pdf", bbox_inches="tight")
plt.savefig("/Users/heguoliang/.gemini/antigravity/brain/3abb3c29-2651-43be-b3ff-7a3bcedeb6b5/scratch/fig_delindex_preview.png",
            bbox_inches="tight", dpi=220)
plt.close()
print("Regenerated clean figures/fig_delindex_reclamation.pdf!")
