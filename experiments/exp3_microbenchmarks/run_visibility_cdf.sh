#!/bin/bash
# experiments/exp3_microbenchmarks/run_visibility_cdf.sh
# ---------------------------------------------------------------------------
# 描述: 自动化运行 HELIX-CSR 的事务可见性延迟测试 (对应论文 Fig 6c)
# 目标: 追踪边插入到可被查询读取的延迟，生成 CDF (累积分布函数) 数据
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
# 假设 visibility_runner 内部会并发执行写入与轮询查询，并输出 CDF 统计
EXEC="${BUILD_DIR}/benchmarks/visibility_runner" 
DATASETS=("stackoverflow.tsv" "twitter_rv.tsv")
DATA_DIR="${ROOT_DIR}/data"
OUTPUT_CSV="${SCRIPT_DIR}/fig6c_visibility_cdf_results.csv"

THREADS=16
SAMPLE_SIZE=1000000  # 采样 100 万条边的可见性延迟
WARMUP_RUNS=1

# ==========================================
# 🛠️ 2. 环境检查与预编译
# ==========================================
echo "🚀 [Step 1] Checking environment and building the runner..."
if [ ! -f "$EXEC" ]; then
    echo "Executable not found! Triggering build process..."
    mkdir -p "$BUILD_DIR" && cd "$BUILD_DIR"
    cmake -DCMAKE_BUILD_TYPE=Release ..
    make -j"$CPU_COUNT" visibility_runner
    cd - > /dev/null
fi

# 初始化 CSV 结果文件表头
echo "Dataset,Latency_us,CDF_Percentage" > "$OUTPUT_CSV"

# ==========================================
# 📊 3. 核心追踪循环与 CDF 数据提取
# ==========================================
echo "🚀 [Step 2] Starting Visibility Latency Tracking..."

for dataset_name in "${DATASETS[@]}"; do
    dataset_path="${DATA_DIR}/${dataset_name}"
    
    if [ ! -f "$dataset_path" ]; then
        echo "⚠️ Warning: Dataset $dataset_path not found. Skipping..."
        continue
    fi

    echo "--------------------------------------------------"
    echo "📂 Tracking Visibility on Dataset: $dataset_name"
    echo "--------------------------------------------------"

    # 学术规范: 隔离操作系统文件缓存
    if sudo -n true 2>/dev/null; then
        if command -v purge >/dev/null 2>&1; then sudo purge; else sudo sh -c 'echo 3 > /proc/sys/vm/drop_caches' 2>/dev/null || true; fi
    fi

    # 学术规范: Warmup 阶段 (冷启动时锁竞争或缺页会导致延迟激增，必须丢弃)
    for (( w=1; w<=WARMUP_RUNS; w++ )); do
        "$EXEC" "$dataset_path" "$THREADS" "$SAMPLE_SIZE" > /dev/null 2>&1
    done

    # 每次真实测试前强制清空操作系统缓存
    if sudo -n true 2>/dev/null; then
        if command -v purge >/dev/null 2>&1; then sudo purge; else sudo sh -c 'echo 3 > /proc/sys/vm/drop_caches' 2>/dev/null || true; fi
    fi

    # 运行可见性测试，捕获标准输出
    "$EXEC" "$dataset_path" "$THREADS" "$SAMPLE_SIZE" | while read -r line; do
        
        # 仅捕获包含 "CDF |" 关键字的日志行
        if echo "$line" | grep -q "CDF |"; then
            
            # 使用 awk 提取延迟数值和百分比
            # 示例行: CDF | Latency <= 2.5 us : 89.2%
            LATENCY=$(echo "$line" | awk '{print $5}')
            PERCENTAGE=$(echo "$line" | awk '{print $8}' | tr -d '%')
            
            # 实时在终端回显
            echo "   ▶ Latency <= ${LATENCY} μs : ${PERCENTAGE}%"
            
            # 追加到 CSV 文件
            echo "$dataset_name,$LATENCY,$PERCENTAGE" >> "$OUTPUT_CSV"
        fi
    done
done

echo "--------------------------------------------------"
echo "✅ Visibility tracking completed successfully!"
echo "📊 Results saved to: $(pwd)/$OUTPUT_CSV"
echo "🎨 Next step: Run 'python plot_fig6c.py' to generate the CDF curve."
