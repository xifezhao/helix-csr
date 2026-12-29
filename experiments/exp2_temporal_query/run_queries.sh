#!/bin/bash
# experiments/exp2_temporal_query/run_queries.sh
# ---------------------------------------------------------------------------
# 描述: 自动化运行 HELIX-CSR 的时序查询测试 (对应论文 Fig 5)
# 目标: 验证系统在不同时间窗口 (1天 / 1周 / 全历史) 下的查询延迟与吞吐量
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
EXEC="${BUILD_DIR}/benchmarks/query_runner"
DATASETS=("stackoverflow.tsv" "twitter_rv.tsv")
DATA_DIR="${ROOT_DIR}/data"
OUTPUT_CSV="${SCRIPT_DIR}/fig5_temporal_query_results.csv"

THREADS=16               # 固定使用 16 线程模拟并发查询负载
TOTAL_QUERIES=1000000    # 每个配置执行 100 万次查询
WARMUP_RUNS=1            # 学术规范: 剔除冷启动影响
RUNS_PER_CONFIG=3        # 多轮运行取平均

# 定义查询的时间窗口大小 (单位: 秒)
# 86400 = 1天, 604800 = 1周, ALL = 全历史扫描
WINDOWS=("86400" "604800" "ALL")
WINDOW_LABELS=("1_Day" "1_Week" "Full_History")

# ==========================================
# 🛠️ 2. 环境检查与预编译
# ==========================================
echo "🚀 [Step 1] Checking environment and building the query runner..."
if [ ! -f "$EXEC" ]; then
    echo "Executable not found! Triggering build process..."
    mkdir -p "$BUILD_DIR" && cd "$BUILD_DIR"
    cmake -DCMAKE_BUILD_TYPE=Release ..
    make -j"$CPU_COUNT" query_runner
    cd - > /dev/null
fi

# 初始化 CSV 结果文件表头
echo "Dataset,Window_Label,Run1_QPS,Run2_QPS,Run3_QPS,Avg_QPS" > "$OUTPUT_CSV"

# ==========================================
# 📊 3. 核心查询压测循环
# ==========================================
echo "🚀 [Step 2] Starting Temporal Query Benchmark..."

for dataset_name in "${DATASETS[@]}"; do
    dataset_path="${DATA_DIR}/${dataset_name}"
    
    if [ ! -f "$dataset_path" ]; then
        echo "⚠️ Warning: Dataset $dataset_path not found. Skipping..."
        continue
    fi

    echo "--------------------------------------------------"
    echo "📂 Processing Dataset: $dataset_name"
    echo "--------------------------------------------------"

    # 遍历不同的时间窗口
    for i in "${!WINDOWS[@]}"; do
        window_val="${WINDOWS[$i]}"
        window_label="${WINDOW_LABELS[$i]}"
        
        echo -n "   ▶ Running queries for window: $window_label... "
        
        qps_array=()
        sum_qps=0

        # 学术规范: 隔离操作系统文件缓存 (需配置无密码 sudo，否则跳过)
        if sudo -n true 2>/dev/null; then
            if command -v purge >/dev/null 2>&1; then sudo purge; else sudo sh -c 'echo 3 > /proc/sys/vm/drop_caches' 2>/dev/null || true; fi
        fi

        # 学术规范: Warmup 阶段 (丢弃结果)
        for (( w=1; w<=WARMUP_RUNS; w++ )); do
            "$EXEC" "$dataset_path" "$THREADS" "$TOTAL_QUERIES" "$window_val" > /dev/null 2>&1
        done

        for (( r=1; r<=RUNS_PER_CONFIG; r++ )); do
            # 每次运行前强制清空操作系统缓存
            if sudo -n true 2>/dev/null; then
                if command -v purge >/dev/null 2>&1; then sudo purge; else sudo sh -c 'echo 3 > /proc/sys/vm/drop_caches' 2>/dev/null || true; fi
            fi
            
            # 运行 C++ 引擎，传入时间窗口参数
            RAW_OUTPUT=$("$EXEC" "$dataset_path" "$THREADS" "$TOTAL_QUERIES" "$window_val")
            
            # 提取 QPS 数据
            QPS=$(echo "$RAW_OUTPUT" | grep "Query Throughput" | awk '{print $4}')
            
            # 学术规范: 异常处理
            if [ -z "$QPS" ]; then
                echo "❌ Error: Engine crashed or invalid throughput output."
                exit 1
            fi
            
            qps_array+=("$QPS")
            sum_qps=$(echo "$sum_qps + $QPS" | bc)
        done

        # 计算平均 QPS
        avg_qps=$(echo "scale=0; $sum_qps / $RUNS_PER_CONFIG" | bc)
        
        echo "Avg QPS: $avg_qps req/s"
        
        # 追加到 CSV 文件
        echo "$dataset_name,$window_label,${qps_array[0]},${qps_array[1]},${qps_array[2]},$avg_qps" >> "$OUTPUT_CSV"
    done
done

echo "--------------------------------------------------"
echo "✅ All query benchmarks completed successfully!"
echo "📊 Results saved to: $(pwd)/$OUTPUT_CSV"
echo "🎨 Next step: Run 'python plot_fig5.py' to visualize the latency and throughput."
