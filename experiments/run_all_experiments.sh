#!/bin/bash
set -e

echo "Starting ALL HELIX-CSR experiments sequentially..."
echo "This will take several hours depending on your hardware."

cd exp1_scalability
bash run_scalability.sh
python3 parse_results.py || true
cd ..

cd exp2_temporal_query
bash run_queries.sh
cd ..

cd exp3_microbenchmarks
bash run_routing_hit.sh
bash run_mem_redundancy.sh
bash run_visibility_cdf.sh
cd ..

echo "All experiments finished successfully!"
