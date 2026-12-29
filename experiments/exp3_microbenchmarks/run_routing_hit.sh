#!/bin/bash
# experiments/exp3_microbenchmarks/run_routing_hit.sh
# ---------------------------------------------------------------------------
# 描述: 自动化运行 HELIX-CSR 的路由命中率测试 (对应论文 Fig 6a)
# 目标: 统计突发流量下，Tier-2 MicroLog (Hot) 与 Tier-1 PMA (Cold) 的摄取比例
# ---------------------------------------------------------------------------

set -e
set -u

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "${SCRIPT_DIR}/../.." && pwd)"
CPU_COUNT="$(sysctl -n hw.ncpu 2>/dev/null || echo 4)"

# ==========================================
# ⚙️ 1. 实验环境与参数配置
# ==========================================
BUILD_DIR="${ROOT_DIR}/build"
# 假设 ingestion_runner 在运行结束时会打印 MetricsProfiler 中的路由统计
EXEC="${BUILD_DIR}/benchmarks/ingestion_runner" 
DATASETS=("stackoverflow.tsv" "twitter_rv.tsv" "kron_g500-logn21.tsv")
DATA_DIR="${ROOT_DIR}/data"
OUTPUT_CSV="${SCRIPT_DIR}/fig6a_routing_hit_results.csv"

THREADS=16
BATCH_SIZE=100000
WARMUP_RUNS=1

# ==========================================
# 🛠️ 2. 环境检查与预编译
# ==========================================
echo "🚀 [Step 1] Checking environment and building the runner..."
if [ ! -f "$EXEC" ]; then
    echo "Executable not found! Triggering build process..."
    mkdir -p "$BUILD_DIR" && cd "$BUILD_DIR"
    cmake -DCMAKE_BUILD_TYPE=Release ..
    make -j"$CPU_COUNT" ingestion_runner
    cd - > /dev/null
fi

# 初始化 CSV 结果文件表头
echo "Dataset,Total_Edges,Hot_Routed(Tier-2),Cold_Routed(Tier-1),Tier2_Hit_Rate(%)" > "$OUTPUT_CSV"

# ==========================================
# 📊 3. 核心压测与数据提取循环
# ==========================================
echo "🚀 [Step 2] Starting Routing Hit Rate Profiling..."

for dataset_name in "${DATASETS[@]}"; do
    dataset_path="${DATA_DIR}/${dataset_name}"
    
    if [ ! -f "$dataset_path" ]; then
        echo "⚠️ Warning: Dataset $dataset_path not found. Skipping..."
        continue
    fi

    echo "--------------------------------------------------"
    echo "📂 Profiling Dataset: $dataset_name"
    echo "--------------------------------------------------"

    # 学术规范: 隔离操作系统文件缓存 (需配置无密码 sudo，否则跳过)
    if sudo -n true 2>/dev/null; then
        if command -v purge >/dev/null 2>&1; then sudo purge; else sudo sh -c 'echo 3 > /proc/sys/vm/drop_caches' 2>/dev/null || true; fi
    fi

    # 学术规范: Warmup 阶段 (丢弃结果)
    for (( w=1; w<=WARMUP_RUNS; w++ )); do
        "$EXEC" "$dataset_path" "$THREADS" "$BATCH_SIZE" > /dev/null 2>&1
    done

    # 每次运行前强制清空操作系统缓存
    if sudo -n true 2>/dev/null; then
        if command -v purge >/dev/null 2>&1; then sudo purge; else sudo sh -c 'echo 3 > /proc/sys/vm/drop_caches' 2>/dev/null || true; fi
    fi

    # 运行摄取测试，捕获标准输出
    RAW_OUTPUT=$("$EXEC" "$dataset_path" "$THREADS" "$BATCH_SIZE")
    
    HOT_EDGES=$(echo "$RAW_OUTPUT" | grep "Hot Routed" | awk '{print $NF}' || echo "0")
    COLD_EDGES=$(echo "$RAW_OUTPUT" | grep "Cold Routed" | awk '{print $NF}' || echo "0")
    
    if [ "$HOT_EDGES" -eq 0 ] && [ "$COLD_EDGES" -eq 0 ]; then
        echo "❌ Error: Could not parse routing metrics from output."
        exit 1
    fi

    # 计算总边数与 Tier-2 命中率 (保留两位小数)
    TOTAL_EDGES=$(echo "$HOT_EDGES + $COLD_EDGES" | bc)
    HIT_RATE=$(echo "scale=2; ($HOT_EDGES / $TOTAL_EDGES) * 100" | bc)

    echo "   ▶ Total Edges : $TOTAL_EDGES"
    echo "   ▶ Tier-2 (Hot): $HOT_EDGES"
    echo "   ▶ Tier-1 (Cold): $COLD_EDGES"
    echo "   ▶ Hit Rate    : $HIT_RATE %"

    # 追加到 CSV 文件
    echo "$dataset_name,$TOTAL_EDGES,$HOT_EDGES,$COLD_EDGES,$HIT_RATE" >> "$OUTPUT_CSV"
done

echo "--------------------------------------------------"
echo "✅ Routing profiling completed successfully!"
echo "📊 Results saved to: $(pwd)/$OUTPUT_CSV"
echo "🎨 Next step: Run 'python plot_fig6a.py' to generate the pie/bar charts."
