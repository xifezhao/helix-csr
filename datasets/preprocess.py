#!/usr/bin/env python3
# datasets/preprocess.py
# ---------------------------------------------------------------------------
# 描述: 图数据集预处理工具 (顶点 ID 连续化映射 & 时间戳对齐)
# ---------------------------------------------------------------------------

import sys
import os
import time

def preprocess_graph(input_file, output_file, has_timestamp=False):
    if not os.path.exists(input_file):
        print(f"❌ 错误: 找不到输入文件 {input_file}")
        sys.exit(1)

    print(f"🚀 开始预处理: {input_file}")
    print(f"   ▶ 目标文件: {output_file}")
    print(f"   ▶ 包含时间戳: {has_timestamp}")

    vertex_map = {}
    next_vid = 0
    edge_count = 0
    
    # 用于时间戳归一化 (让时间戳从 0 开始)
    min_ts = float('inf')
    
    start_time = time.time()

    # 第一遍扫描 (可选): 如果需要严格的时间戳归一化，可以先找最小值
    # 为了极致的 I/O 性能，这里我们采取单遍扫描，动态生成或保留相对时间
    
    print("⏳ 正在流式映射顶点 ID 并写入数据 (这可能需要几分钟)...")
    
    with open(input_file, 'r') as fin, open(output_file, 'w') as fout:
        for line in fin:
            parts = line.strip().split()
            if len(parts) < 2:
                continue
                
            raw_src = parts[0]
            raw_dst = parts[1]
            
            # 1. 顶点 ID 连续化映射 (Remapping)
            if raw_src not in vertex_map:
                vertex_map[raw_src] = next_vid
                next_vid += 1
            if raw_dst not in vertex_map:
                vertex_map[raw_dst] = next_vid
                next_vid += 1
                
            mapped_src = vertex_map[raw_src]
            mapped_dst = vertex_map[raw_dst]
            
            # 2. 时间戳对齐与生成
            if has_timestamp and len(parts) >= 3:
                # 如果原始数据有时间戳，则直接使用 (可在此处加入归一化逻辑)
                ts = int(parts[2])
            else:
                # 如果原始数据无时间戳 (如 Twitter)，则用边序号模拟单调递增的时间戳
                ts = edge_count
                
            # 写入标准化的三元组: src \t dst \t timestamp
            fout.write(f"{mapped_src}\t{mapped_dst}\t{ts}\n")
            
            edge_count += 1
            if edge_count % 10_000_000 == 0:
                print(f"   ... 已处理 {edge_count // 1_000_000} 百万条边")

    elapsed = time.time() - start_time
    
    print("-" * 50)
    print("✅ 预处理完成！")
    print(f"📊 统计信息:")
    print(f"   - 总边数 (Edges)   : {edge_count}")
    print(f"   - 唯一顶点数 (Nodes): {next_vid}")
    print(f"   - 耗时            : {elapsed:.2f} 秒")
    print("-" * 50)

if __name__ == "__main__":
    # 简单的命令行参数解析
    if len(sys.argv) < 3:
        print("用法: python3 preprocess.py <input.tsv> <output.tsv> [--has-ts]")
        sys.exit(1)
        
    in_file = sys.argv[1]
    out_file = sys.argv[2]
    has_ts = "--has-ts" in sys.argv
    
    preprocess_graph(in_file, out_file, has_timestamp=has_ts)
