#!/bin/bash
# experiments/exp3_microbenchmarks/run_mem_redundancy.sh
# ---------------------------------------------------------------------------
# 描述: 自动化运行 HELIX-CSR 的内存冗余率采样测试 (对应论文 Fig 6b)
# 目标: 验证系统在持续高并发写入下，内存冗余率严格有界 (1.2x - 1.35x)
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
# 假设 ingestion_runner 内部每摄取 100 万条边，会打印一次包含冗余率的日志
EXEC="${BUILD_DIR}/benchmarks/ingestion_runner" 
DATASETS=("stackoverflow.tsv" "twitter_rv.tsv")
DATA_DIR="${ROOT_DIR}/data"
OUTPUT_CSV="${SCRIPT_DIR}/fig6b_mem_redundancy_results.csv"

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
echo "Dataset,Edges_Ingested,Redundancy_Ratio" > "$OUTPUT_CSV"

# ==========================================
# 📊 3. 核心采样循环与数据清洗
# ==========================================
echo "🚀 [Step 2] Starting Memory Redundancy Sampling..."

for dataset_name in "${DATASETS[@]}"; do
    dataset_path="${DATA_DIR}/${dataset_name}"
    
    if [ ! -f "$dataset_path" ]; then
        echo "⚠️ Warning: Dataset $dataset_path not found. Skipping..."
        continue
    fi

    echo "--------------------------------------------------"
    echo "📂 Profiling Memory on Dataset: $dataset_name"
    echo "--------------------------------------------------"

    # 学术规范: 隔离操作系统文件缓存
    if sudo -n true 2>/dev/null; then
        if command -v purge >/dev/null 2>&1; then sudo purge; else sudo sh -c 'echo 3 > /proc/sys/vm/drop_caches' 2>/dev/null || true; fi
    fi

    # 学术规范: Warmup 阶段 (丢弃结果，使得内存页表预热)
    for (( w=1; w<=WARMUP_RUNS; w++ )); do
        "$EXEC" "$dataset_path" "$THREADS" "$BATCH_SIZE" > /dev/null 2>&1
    done

    # 每次真实采样前强制清空操作系统缓存
    if sudo -n true 2>/dev/null; then
        if command -v purge >/dev/null 2>&1; then sudo purge; else sudo sh -c 'echo 3 > /proc/sys/vm/drop_caches' 2>/dev/null || true; fi
    fi

    # 运行摄取测试，并将标准输出通过管道传给 awk 进行实时解析
    "$EXEC" "$dataset_path" "$THREADS" "$BATCH_SIZE" | while read -r line; do
        
        # 仅捕获包含 "Redundancy:" 关键字的日志行
        if echo "$line" | grep -q "Redundancy:"; then
            
            # 使用 awk 提取已摄取边数 (第2列) 和 冗余率 (剔除 'x' 字符)
            EDGES=$(echo "$line" | awk '{print $2}')
            RATIO=$(echo "$line" | awk -F'Redundancy: ' '{print $2}' | tr -d 'x')
            
            # 实时在终端回显采样进度
            echo "   ▶ Progress: $EDGES edges -> Memory Redundancy: ${RATIO}x"
            
            # 追加到 CSV 文件
            echo "$dataset_name,$EDGES,$RATIO" >> "$OUTPUT_CSV"
        fi
    done
done

echo "--------------------------------------------------"
echo "✅ Memory redundancy sampling completed successfully!"
echo "📊 Results saved to: $(pwd)/$OUTPUT_CSV"
echo "🎨 Next step: Run 'python plot_fig6b.py' to generate the bounded redundancy line chart."
