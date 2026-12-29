# Archived Raw Experimental Results (`results_colab`)

> **Note:** The accompanying manuscript (*IEEE Transactions on Computers*, `TCSI-2026-07-0808`) is currently **under peer review (Major Revision)** and has not yet been accepted or published.

All experiments in *HELIX-CSR: Scalable Tiered Adjacency Storage for Irregular Updates in Dynamic Temporal Graphs* were executed in isolated OS processes on a dedicated **50 GiB RAM AMD EPYC 7B12 (8 vCPUs)** Ubuntu 24.04.2 LTS server (`env_info.txt`).

| File | Experiment | Corresponding Paper Location |
| :--- | :--- | :--- |
| `env_info.txt` | Hardware, OS, RAM & Compiler Specs | Section VI-A (Experimental Setup) |
| `exp0_motivation.csv` | Zipfian Skew, Lock Wait, WA & Crossover | Section II-B, Fig. 1 |
| `exp1_scalability.csv` | Multi-Thread Scaling (1–8T, StackOverflow 5M) | Section VI-B, Fig. 4a |
| `exp1_datasets_full.csv` | 4-Dataset 10M & Full-Scale Runs (63.5M–117.2M) | Section VI-B, Fig. 4b–c, Table III |
| `exp2_temporal.csv` | Window Selectivity & Bounded-Jitter OOO | Section VI-C, Fig. 5a–c |
| `exp3_analytics.csv` | 1-Hop, 2-Hop, Full-Span BFS & SSSP | Section VI-D, Fig. 6a–c, Table IV |
| `exp4_ablation.csv` | 5-Variant Ablation & Global BIT Cost | Section VI-E, Fig. 7a, Table V |
| `exp5_sensitivity.csv` | Sensitivity to `θ_on`, `B`, and `L` | Section VI-E, Fig. 7b–c |
| `exp6_memory_vis.csv` | Physical `VmRSS` Progression & Visibility CDF | Section VI-F, Fig. 8a–c |

To regenerate all publication-grade vector PDF figures from these CSVs:

```bash
python3 experiments/generate_figures.py
```
