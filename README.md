# HELIX-CSR: Scalable Tiered Adjacency Storage for Irregular Updates in Dynamic Temporal Graphs

[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)

This repository contains the official implementation and artifact evaluation package for the paper:

> **HELIX-CSR: Scalable Tiered Adjacency Storage for Irregular Updates in Dynamic Temporal Graphs**
> Xiaofei Zhao, Fanglin Guo, Hua Wang, and Li Gao
> *IEEE Transactions on Computers*, 2026.

---

## Overview

HELIX-CSR is a high-performance in-memory dynamic graph storage engine designed for concurrent temporal graph ingestion and querying. It addresses the fundamental tension between high-throughput edge insertion and cache-efficient temporal neighborhood scans under extreme power-law skew.

### Key Features

- **Lock-Free Concurrent Ingestion**: A hysteresis routing mechanism dynamically decouples bursty updates via O(1) micro-logs (Tier-2) from sparse updates absorbed by a cache-friendly Chunked PMA (Tier-1).
- **Zero-Wait Temporal Queries**: Window-level Copy-On-Write (COW) with Read-Copy-Update (RCU) semantics ensures temporal range queries execute on immutable snapshots with deterministic latency.
- **Strictly Bounded Memory**: Background multiway merge maintains physical memory redundancy below 1.35×.
- **Near-Linear Scalability**: Sustains 2.2×10⁶ edges/sec under extreme power-law distributions, scaling near-linearly from 1 to 64 threads.

---

## Repository Structure

```
helix-csr/
├── CMakeLists.txt              # Top-level CMake build configuration
├── src/                        # Core engine source code
│   ├── core/                   # Engine entry point and routing logic
│   │   ├── helix_engine.{h,cpp}       # Main HELIX-CSR engine interface
│   │   ├── hysteresis_router.{h,cpp}  # Hysteresis routing (hot/cold classification)
│   │   └── vertex_dir.{h,cpp}        # Per-vertex directory (Tier-1/Tier-2 metadata)
│   ├── storage/                # Tiered storage backends
│   │   ├── chunked_pma.{h,cpp}       # Tier-1: Chunked Packed Memory Array
│   │   └── micro_log.{h,cpp}         # Tier-2: Lock-free append-only micro-logs
│   ├── concurrency/            # Concurrency control primitives
│   │   ├── atomic_cas.h               # CAS-based lock-free operations
│   │   ├── background_merger.{h,cpp}  # Background multiway merge thread
│   │   └── rcu_manager.{h,cpp}       # RCU epoch-based memory reclamation
│   └── utils/                  # Utilities
│       ├── memory_pool.{h,cpp}        # Slab-based memory allocator
│       └── metrics_profiler.h         # Lightweight performance counters
├── benchmarks/                 # Benchmark drivers and baseline wrappers
│   ├── workloads/              # Benchmark executables
│   │   ├── ingestion_runner.cpp       # Edge ingestion throughput benchmark
│   │   ├── query_runner.cpp           # Temporal query latency benchmark
│   │   ├── complex_query_runner.cpp   # Multi-hop query benchmark
│   │   ├── memory_time_runner.cpp     # Memory over time tracking
│   │   ├── visibility_runner.cpp      # Visibility latency (CDF) benchmark
│   │   └── graph_loader.{h,cpp}       # Dataset loader (TSV format)
│   └── baselines/              # Wrappers for baseline systems
│       ├── graphone_wrapper/          # GraphOne adapter (placeholder)
│       ├── livegraph_wrapper/         # LiveGraph adapter (placeholder)
│       └── teseo_wrapper/             # Teseo adapter (placeholder)
├── tests/                      # Unit and smoke tests
│   └── smoke_test.cpp                 # Basic correctness verification
├── experiments/                # Reproducibility scripts (paper Section 7)
│   ├── run_all_experiments.sh         # Master script to run all experiments
│   ├── exp1_scalability/              # Fig. 4: Multi-thread scalability
│   ├── exp2_temporal_query/           # Fig. 5: Temporal query latency
│   ├── exp3_microbenchmarks/          # Fig. 6: Routing hit, memory, visibility
│   └── exp4_extra_metrics/            # Fig. 7: Memory over time & complex queries
├── datasets/                   # Dataset download and preprocessing scripts
│   ├── download_twitter.sh            # Twitter-2010 power-law graph
│   ├── download_stackoverflow.sh      # StackOverflow temporal graph
│   └── preprocess.py                  # TSV format normalization
└── .gitignore
```

---

## Prerequisites

| Requirement  | Version       |
| :----------- | :------------ |
| OS           | Ubuntu 20.04 / 22.04 LTS (recommended) |
| Compiler     | GCC 9.0+ or Clang 10.0+ (C++17 required) |
| Build System | CMake 3.14+   |
| Scripts      | Python 3.8+, Bash |

---

## Build

```bash
# Clone and enter the repository
git clone https://github.com/helix-csr/helix-csr.git
cd helix-csr

# Create build directory and compile in Release mode
mkdir -p build && cd build
cmake -DCMAKE_BUILD_TYPE=Release ..
make -j$(nproc)
```

All benchmark executables will be generated under `build/benchmarks/`.

---

## Dataset Preparation

The evaluation uses two real-world graph datasets. Automated download scripts are provided:

```bash
cd datasets

# Twitter-2010 power-law graph (~26 GB uncompressed)
./download_twitter.sh

# StackOverflow temporal interaction graph
./download_stackoverflow.sh
```

Preprocessed data will be placed in the `data/` directory.

---

## Reproducing Paper Experiments

*Note: The benchmarks provided below output HELIX-CSR metrics only. For baseline comparisons, see the `benchmarks/baselines/README.md` for integration instructions.*

All experiments from **Section 7** of the paper can be reproduced with the scripts in `experiments/`. Each sub-directory corresponds to a specific figure in the paper.

| Experiment | Script | Paper Figure | Description |
| :--- | :--- | :---: | :--- |
| Multi-thread Scalability | `exp1_scalability/run_scalability.sh` | **Fig. 4** | Throughput scaling from 1 to 64 threads |
| Temporal Query Latency | `exp2_temporal_query/run_queries.sh` | **Fig. 5** | 1-hop scan latency across temporal windows |
| Tier-2 Routing Hit Rate | `exp3_microbenchmarks/run_routing_hit.sh` | **Fig. 6a** | Hot-vertex absorption by micro-logs |
| Memory Redundancy | `exp3_microbenchmarks/run_mem_redundancy.sh` | **Fig. 6b** | Memory overhead tracking during ingestion |
| Visibility Latency CDF | `exp3_microbenchmarks/run_visibility_cdf.sh` | **Fig. 6c** | CAS commit latency distribution |
| Memory Over Time | `exp4_extra_metrics/run_memory_time.sh` | **Fig. 7a/c** | Memory footprint evolution |
| Complex Queries | `exp4_extra_metrics/run_complex_queries.sh` | **Fig. 7b/d** | Multi-hop temporal query performance |

### Quick Start Example

```bash
cd experiments

# Run all experiments at once
./run_all_experiments.sh

# Or run individually (e.g., scalability)
cd exp1_scalability
./run_scalability.sh
python3 parse_results.py   # Parse and summarize results
```

---

## Architecture

HELIX-CSR employs a two-tier storage architecture:

```
                    ┌─────────────────────────────┐
   Edge Stream ──►  │   Hysteresis Router          │
                    │   (hot/cold classification)  │
                    └──────┬──────────────┬────────┘
                           │              │
                    ┌──────▼──────┐ ┌─────▼───────┐
                    │  Tier-2     │ │  Tier-1      │
                    │  MicroLog   │ │  ChunkedPMA  │
                    │  (O(1) hot) │ │  (sorted,    │
                    │             │ │   contiguous)│
                    └──────┬──────┘ └──────────────┘
                           │              ▲
                    ┌──────▼──────────────┘
                    │  Background Merger
                    │  (multiway merge + COW/RCU)
                    └─────────────────────────────┘
```

- **Tier-1 (Chunked PMA)**: Cache-friendly sorted storage for temporal neighborhood scans.
- **Tier-2 (MicroLog)**: Lock-free append-only buffers absorbing bursty writes to hot vertices.
- **Hysteresis Router**: Classifies vertices as hot/cold with hysteresis thresholds to prevent oscillation.
- **Background Merger**: Asynchronously merges Tier-2 into Tier-1 using COW snapshots and RCU-based memory reclamation.

---

## Limitations

- **Baseline Systems**: The current release includes only the HELIX-CSR engine. The baseline comparisons reported in the paper (GraphOne, LiveGraph, Teseo) require separate installation of those systems. See `benchmarks/baselines/README.md` for integration instructions.
- **Platform**: The engine has been primarily tested on Linux (Ubuntu 20.04/22.04). macOS builds may require minor adjustments.

---

## Citation

If you use HELIX-CSR in your research, please cite our paper:

```bibtex
@article{zhao2026helixcsr,
  title     = {HELIX-CSR: Scalable Tiered Adjacency Storage for Irregular Updates in Dynamic Temporal Graphs},
  author    = {Zhao, Xiaofei and Guo, Fanglin and Wang, Hua and Gao, Li},
  journal   = {IEEE Transactions on Computers},
  year      = {2026},
  publisher = {IEEE}
}
```

---

## License

This project is licensed under the MIT License. See [LICENSE](LICENSE) for details.
