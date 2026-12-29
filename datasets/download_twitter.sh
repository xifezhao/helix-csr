#!/bin/bash
# datasets/download_twitter.sh
# ---------------------------------------------------------------------------
# 描述: 自动下载并预处理 Twitter-2010 幂律图数据集
# 目标: 获取真实世界的高度倾斜图，并清洗为标准的 src \t dst \t timestamp 格式
# ---------------------------------------------------------------------------

set -e
set -u

# ==========================================
# ⚙️ 1. 配置参数与目标路径
# ==========================================
# 使用 SNAP (Stanford Network Analysis Project) 提供的标准镜像
DATASET_URL="https://snap.stanford.edu/data/twitter-2010.txt.gz"
DATA_DIR="../data"
RAW_GZ="twitter-2010.txt.gz"
FINAL_TSV="twitter_rv.tsv"
PREPROCESS_SCRIPT="$(cd "$(dirname "$0")" && pwd)/preprocess.py"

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
echo "🚀 [Step 2] Downloading Twitter dataset..."
if [ -f "${RAW_GZ}" ]; then
    echo "   ▶ 发现已存在的压缩包 ${RAW_GZ}，跳过下载。"
else
    echo "   ▶ 正在从 SNAP 下载 (文件较大，约 1.2GB，请耐心等待)..."
    curl -L --fail --progress-bar -o "${RAW_GZ}" "${DATASET_URL}"
fi

# ==========================================
# 🧹 4. 流式解压与数据清洗
# ==========================================
echo "🚀 [Step 3] Extracting and preprocessing data..."
if [ -f "${FINAL_TSV}" ]; then
    echo "   ▶ 发现已存在的处理后文件 ${FINAL_TSV}，预处理完成！"
else
    echo "   ▶ 正在流式解压并清洗数据 (去注释、补齐时间戳并格式化为 TSV)..."
    
    TEMP_TSV="twitter_rv_raw.tsv"
    gzip -dc "${RAW_GZ}" | awk '
        BEGIN { FS="[ \t]+"; OFS="\t" }
        /^#/ { next }
        NF >= 2 { print $1, $2 }
    ' > "${TEMP_TSV}"

    python3 "${PREPROCESS_SCRIPT}" "${TEMP_TSV}" "${FINAL_TSV}"
    rm -f "${TEMP_TSV}"
    
    echo "   ▶ 清洗完成！已生成 $FINAL_TSV"
fi

# ==========================================
# 📊 5. 数据集校验
# ==========================================
echo "🚀 [Step 4] Verifying dataset statistics..."
FILE_SIZE=$(du -h "${FINAL_TSV}" | awk '{print $1}')
EDGE_COUNT=$(wc -l < "${FINAL_TSV}")

echo "--------------------------------------------------"
echo "✅ Twitter Dataset Ready!"
echo "📂 File Path : $(pwd)/${FINAL_TSV}"
echo "📦 File Size : $FILE_SIZE"
echo "🔗 Total Edges: $EDGE_COUNT"
echo "--------------------------------------------------"
echo "🎨 下一步: 您现在可以运行 experiments/ 目录下的压测脚本了。"
