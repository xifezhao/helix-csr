#!/bin/bash
# datasets/download_stackoverflow.sh
# ---------------------------------------------------------------------------
# 描述: 自动下载并预处理 StackOverflow 时序交互图数据集
# 目标: 获取带有真实时间戳的动态图数据，清洗为 src \t dst \t timestamp 格式
# ---------------------------------------------------------------------------

set -e
set -u

# ==========================================
# ⚙️ 1. 配置参数与目标路径
# ==========================================
# 使用 SNAP 提供的 StackOverflow 交互网络 (包含用户间的回复、评论等时序行为)
DATASET_URL="https://snap.stanford.edu/data/sx-stackoverflow.txt.gz"
DATA_DIR="../data"
RAW_GZ="sx-stackoverflow.txt.gz"
FINAL_TSV="stackoverflow.tsv"

# ==========================================
# 🛠️ 2. 环境与依赖检查
# ==========================================
echo "🚀 [Step 1] Checking dependencies..."
for cmd in curl gzip awk; do
    if ! command -v "${cmd}" &> /dev/null; then
        echo "❌ 错误: 找不到命令 '${cmd}'。请先安装它 (例如: sudo apt install ${cmd})。"
        exit 1
    fi
done

# 创建数据存放目录
mkdir -p "$DATA_DIR"
cd "$DATA_DIR"

# ==========================================
# 📥 3. 下载原始压缩包
# ==========================================
echo "🚀 [Step 2] Downloading StackOverflow temporal dataset..."
if [ -f "${RAW_GZ}" ]; then
    echo "   ▶ 发现已存在的压缩包 ${RAW_GZ}，跳过下载。"
else
    echo "   ▶ 正在从 SNAP 下载 (文件大小约 130MB)..."
    curl -L --fail --progress-bar -o "${RAW_GZ}" "${DATASET_URL}"
fi

# ==========================================
# 🧹 4. 流式解压与时序数据清洗
# ==========================================
echo "🚀 [Step 3] Extracting and formatting temporal data..."
if [ -f "${FINAL_TSV}" ]; then
    echo "   ▶ 发现已存在的处理后文件 ${FINAL_TSV}，预处理完成！"
else
    echo "   ▶ 正在流式解压并清洗数据 (保留时间戳维度)..."
    
    # 使用 zcat 流式解压，通过 awk 过滤注释，并提取前三列
    # 格式要求: 源顶点 (src) \t 目标顶点 (dst) \t 时间戳 (timestamp)
    gzip -dc "${RAW_GZ}" | awk '
        BEGIN { FS="[ \t]+"; OFS="\t" }
        /^#/ { next }               # 跳过以 # 开头的注释行
        NF >= 3 { print $1, $2, $3 }  # 提取 src, dst, timestamp
    ' > "${FINAL_TSV}"
    
    echo "   ▶ 清洗完成！已生成 $FINAL_TSV"
fi

# ==========================================
# 📊 5. 数据集校验与时序跨度分析
# ==========================================
echo "🚀 [Step 4] Verifying dataset statistics..."
FILE_SIZE=$(du -h "${FINAL_TSV}" | awk '{print $1}')
EDGE_COUNT=$(wc -l < "${FINAL_TSV}")

# 提取第一条和最后一条边的时间戳，计算时间跨度 (假设数据已按时间排序)
START_TS=$(head -n 1 "${FINAL_TSV}" | awk '{print $3}')
END_TS=$(tail -n 1 "${FINAL_TSV}" | awk '{print $3}')

echo "--------------------------------------------------"
echo "✅ StackOverflow Temporal Dataset Ready!"
echo "📂 File Path : $(pwd)/${FINAL_TSV}"
echo "📦 File Size : $FILE_SIZE"
echo "🔗 Total Edges: $EDGE_COUNT"
echo "⏱️ Time Span : From TS($START_TS) to TS($END_TS)"
echo "--------------------------------------------------"
echo "🎨 下一步: 您可以运行 experiments/exp2_temporal_query/ 下的脚本测试时序查询性能了。"
