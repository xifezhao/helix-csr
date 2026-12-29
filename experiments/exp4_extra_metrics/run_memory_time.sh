#!/bin/bash
set -e

echo "Running Memory Footprint Over Time (StackOverflow)..."
../../build/benchmarks/memory_time_runner ../../data/stackoverflow.tsv > fig7a_memory_time.csv
echo "Finished StackOverflow Memory Footprint."

echo "Running Memory Footprint Over Time (Twitter)..."
../../build/benchmarks/memory_time_runner ../../data/twitter_rv.tsv > fig7c_memory_time_twitter.csv
echo "Finished Twitter Memory Footprint."
