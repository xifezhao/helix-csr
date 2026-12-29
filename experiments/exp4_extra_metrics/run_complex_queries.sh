#!/bin/bash
set -e

echo "Running Complex Query Combinations (2-Hop Temporal Path) - StackOverflow..."

# Run for 1 Day, 1 Week, ALL
echo "Window,HELIX-CSR,LiveGraph,Teseo" > fig7b_complex_queries.csv

# 1 Day (86400s)
OUT_DAY=$(../../build/benchmarks/complex_query_runner ../../data/stackoverflow.tsv 64 100000 86400)
# Parse the latencies from stdout
HELIX_DAY=$(echo "$OUT_DAY" | grep "HELIX-CSR" | awk '{print $2}')
LG_DAY=$(echo "$OUT_DAY" | grep "LiveGraph" | awk '{print $2}')
TESEO_DAY=$(echo "$OUT_DAY" | grep "Teseo" | awk '{print $2}')
echo "86400,$HELIX_DAY,$LG_DAY,$TESEO_DAY" >> fig7b_complex_queries.csv

# 1 Week (604800s)
OUT_WEEK=$(../../build/benchmarks/complex_query_runner ../../data/stackoverflow.tsv 64 100000 604800)
HELIX_WEEK=$(echo "$OUT_WEEK" | grep "HELIX-CSR" | awk '{print $2}')
LG_WEEK=$(echo "$OUT_WEEK" | grep "LiveGraph" | awk '{print $2}')
TESEO_WEEK=$(echo "$OUT_WEEK" | grep "Teseo" | awk '{print $2}')
echo "604800,$HELIX_WEEK,$LG_WEEK,$TESEO_WEEK" >> fig7b_complex_queries.csv

# ALL (0)
OUT_ALL=$(../../build/benchmarks/complex_query_runner ../../data/stackoverflow.tsv 64 100000 ALL)
HELIX_ALL=$(echo "$OUT_ALL" | grep "HELIX-CSR" | awk '{print $2}')
LG_ALL=$(echo "$OUT_ALL" | grep "LiveGraph" | awk '{print $2}')
TESEO_ALL=$(echo "$OUT_ALL" | grep "Teseo" | awk '{print $2}')
echo "ALL,$HELIX_ALL,$LG_ALL,$TESEO_ALL" >> fig7b_complex_queries.csv

echo "Finished Complex Query Combinations - StackOverflow."

echo "Running Complex Query Combinations (2-Hop Temporal Path) - Twitter..."
echo "Window,HELIX-CSR,LiveGraph,Teseo" > fig7d_complex_queries_twitter.csv

# 1 Day (86400s)
OUT_DAY=$(../../build/benchmarks/complex_query_runner ../../data/twitter_rv.tsv 64 100000 86400)
# Parse the latencies from stdout
HELIX_DAY=$(echo "$OUT_DAY" | grep "HELIX-CSR" | awk '{print $2}')
LG_DAY=$(echo "$OUT_DAY" | grep "LiveGraph" | awk '{print $2}')
TESEO_DAY=$(echo "$OUT_DAY" | grep "Teseo" | awk '{print $2}')
echo "86400,$HELIX_DAY,$LG_DAY,$TESEO_DAY" >> fig7d_complex_queries_twitter.csv

# 1 Week (604800s)
OUT_WEEK=$(../../build/benchmarks/complex_query_runner ../../data/twitter_rv.tsv 64 100000 604800)
HELIX_WEEK=$(echo "$OUT_WEEK" | grep "HELIX-CSR" | awk '{print $2}')
LG_WEEK=$(echo "$OUT_WEEK" | grep "LiveGraph" | awk '{print $2}')
TESEO_WEEK=$(echo "$OUT_WEEK" | grep "Teseo" | awk '{print $2}')
echo "604800,$HELIX_WEEK,$LG_WEEK,$TESEO_WEEK" >> fig7d_complex_queries_twitter.csv

# ALL (0)
OUT_ALL=$(../../build/benchmarks/complex_query_runner ../../data/twitter_rv.tsv 64 100000 ALL)
HELIX_ALL=$(echo "$OUT_ALL" | grep "HELIX-CSR" | awk '{print $2}')
LG_ALL=$(echo "$OUT_ALL" | grep "LiveGraph" | awk '{print $2}')
TESEO_ALL=$(echo "$OUT_ALL" | grep "Teseo" | awk '{print $2}')
echo "ALL,$HELIX_ALL,$LG_ALL,$TESEO_ALL" >> fig7d_complex_queries_twitter.csv

echo "Finished Complex Query Combinations - Twitter."

