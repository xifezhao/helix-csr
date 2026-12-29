#!/bin/bash
# experiments/exp1_scalability/run_scalability.sh
# ---------------------------------------------------------------------------
# 描述: 自动化运行 HELIX-CSR 的摄取扩展性测试 (对应论文 Fig 4)
# 目标: 验证系统在 1 到 64 线程下的近线性吞吐量增长
# ---------------------------------------------------------------------------

# 遇到错误立即退出，未定义变量报错
set -e
set -u

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "${SCRIPT_DIR}/../.." && pwd)"
CPU_COUNT="$(sysctl -n hw.ncpu 2>/dev/null || echo 4)"

# ==========================================
# ⚙️ 1. 实验环境与参数配置
# ==========================================
BUILD_DIR="${ROOT_DIR}/build"
EXEC="${BUILD_DIR}/benchmarks/ingestion_runner"
DATASETS=("stackoverflow.tsv" "twitter_rv.tsv") # 测试两个具有代表性的真实数据集
DATA_DIR="${ROOT_DIR}/data"
OUTPUT_CSV="${SCRIPT_DIR}/fig4_scalability_results.csv"

BATCH_SIZE=100000       # 每次流式拉取的边数量
WARMUP_RUNS=1           # 学术规范: 剔除冷启动影响
RUNS_PER_CONFIG=3       # 每个配置运行 3 次取平均，确保数据严谨性
THREADS=(1 2 4 8 16 32 64) # 线程数梯度 (指数增长)

# ==========================================
# 🛠️ 2. 环境检查与预编译
# ==========================================
echo "🚀 [Step 1] Checking environment and building the project..."
if [ ! -f "$EXEC" ]; then
    echo "Executable not found! Triggering build process..."
    mkdir -p "$BUILD_DIR" && cd "$BUILD_DIR"
    cmake -DCMAKE_BUILD_TYPE=Release ..
    make -j"$CPU_COUNT" ingestion_runner
    cd - > /dev/null
fi

# 初始化 CSV 结果文件表头
echo "Dataset,Threads,Run1_QPS,Run2_QPS,Run3_QPS,Avg_QPS" > "$OUTPUT_CSV"

# ==========================================
# 📊 3. 核心压测循环
# ==========================================
echo "🚀 [Step 2] Starting Scalability Benchmark..."

for dataset_name in "${DATASETS[@]}"; do
    dataset_path="${DATA_DIR}/${dataset_name}"
    
    if [ ! -f "$dataset_path" ]; then
        echo "⚠️ Warning: Dataset $dataset_path not found. Skipping..."
        continue
    fi

    echo "--------------------------------------------------"
    echo "📂 Processing Dataset: $dataset_name"
    echo "--------------------------------------------------"

    for t in "${THREADS[@]}"; do
        echo -n "   ▶ Running with $t threads... "
        
        qps_array=()
        sum_qps=0

        # 学术规范: 隔离操作系统文件缓存 (需配置无密码 sudo，否则跳过)
        if sudo -n true 2>/dev/null; then
            if command -v purge >/dev/null 2>&1; then sudo purge; else sudo sh -c 'echo 3 > /proc/sys/vm/drop_caches' 2>/dev/null || true; fi
        fi

        # 学术规范: Warmup 阶段 (丢弃结果)
        for (( w=1; w<=WARMUP_RUNS; w++ )); do
            "$EXEC" "$dataset_path" "$t" "$BATCH_SIZE" > /dev/null 2>&1
        done

        # 真实评测阶段
        for (( r=1; r<=RUNS_PER_CONFIG; r++ )); do
            # 每次运行前强制清空操作系统缓存，防止 Page Cache 干扰 IO 性能
            if sudo -n true 2>/dev/null; then
                if command -v purge >/dev/null 2>&1; then sudo purge; else sudo sh -c 'echo 3 > /proc/sys/vm/drop_caches' 2>/dev/null || true; fi
            fi
            
            # 运行 C++ 引擎，并将输出捕获到变量中
            RAW_OUTPUT=$("$EXEC" "$dataset_path" "$t" "$BATCH_SIZE")
            
            # 使用 grep 和 awk 提取纯数字的吞吐量
            THROUGHPUT=$(echo "$RAW_OUTPUT" | grep "Average Throughput" | awk '{print $4}')
            
            # 学术规范: 异常处理 (引擎崩溃或输出为空时迅速中断，避免静默失败)
            if [ -z "$THROUGHPUT" ]; then
                echo "❌ Error: Engine crashed or invalid throughput output."
                exit 1
            fi
            
            qps_array+=("$THROUGHPUT")
            sum_qps=$(echo "$sum_qps + $THROUGHPUT" | bc)
        done

        # 计算平均吞吐量
        avg_qps=$(echo "scale=0; $sum_qps / $RUNS_PER_CONFIG" | bc)
        
        echo "Avg QPS: $avg_qps edges/s"
        
        # 将结果追加到 CSV 文件
        echo "$dataset_name,$t,${qps_array[0]},${qps_array[1]},${qps_array[2]},$avg_qps" >> "$OUTPUT_CSV"
    done
done

echo "--------------------------------------------------"
echo "✅ All benchmarks completed successfully!"
echo "📊 Results saved to: $(pwd)/$OUTPUT_CSV"
echo "🎨 You can now run 'python plot_fig4.py' to generate the chart."
