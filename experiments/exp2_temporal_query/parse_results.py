#!/usr/bin/env python3
# experiments/exp2_temporal_query/parse_results.py
# ---------------------------------------------------------------------------
# 描述: 解析时序查询测试结果，将吞吐量 (QPS) 转换为平均延迟 (Latency)，并输出汇总表
# ---------------------------------------------------------------------------

import csv
import sys
import os

INPUT_CSV = "fig5_temporal_query_results.csv"
OUTPUT_SUMMARY = "fig5_latency_summary.csv"
THREADS = 16  # 与 run_queries.sh 中保持一致的并发线程数

def parse_and_analyze():
    if not os.path.exists(INPUT_CSV):
        print(f"❌ 错误: 找不到输入文件 {INPUT_CSV}")
        print("请先运行 ./run_queries.sh 生成数据。")
        sys.exit(1)

    results = {}

    print(f"📥 正在读取原始数据: {INPUT_CSV}...\n")
    
    with open(INPUT_CSV, mode='r', encoding='utf-8') as f:
        reader = csv.DictReader(f)
        for row in reader:
            dataset = row["Dataset"]
            window = row["Window_Label"]
            avg_qps = float(row["Avg_QPS"])
            
            if dataset not in results:
                results[dataset] = []
            
            # 计算平均查询延迟 (微秒)
            # 公式: Latency (us) = (Threads / QPS) * 1,000,000
            if avg_qps > 0:
                latency_us = (THREADS / avg_qps) * 1_000_000
            else:
                latency_us = float('inf')
                
            results[dataset].append({
                "Window": window,
                "Avg_QPS": int(avg_qps),
                "Latency_us": round(latency_us, 2)
            })

    summary_rows = []

    # 遍历每个数据集，打印精美表格
    for dataset, data_list in results.items():
        print(f"📊 数据集: {dataset} (并发线程: {THREADS})")
        print("-" * 65)
        print(f"{'Time Window':<15} | {'Avg QPS (req/s)':<18} | {'Avg Latency (μs)':<15}")
        print("-" * 65)

        # 按照时间窗口大小的逻辑顺序进行排序输出
        window_order = {"1_Day": 1, "1_Week": 2, "Full_History": 3}
        data_list.sort(key=lambda x: window_order.get(x["Window"], 99))

        for item in data_list:
            window = item["Window"]
            qps = item["Avg_QPS"]
            latency = item["Latency_us"]
            
            print(f"{window:<15} | {qps:<18} | {latency:<15.2f}")
            
            summary_rows.append({
                "Dataset": dataset,
                "Window_Label": window,
                "Avg_QPS": qps,
                "Latency_us": latency
            })
        print("-" * 65 + "\n")

    # 导出包含延迟数据的汇总 CSV
    with open(OUTPUT_SUMMARY, mode='w', encoding='utf-8', newline='') as f:
        writer = csv.DictWriter(f, fieldnames=["Dataset", "Window_Label", "Avg_QPS", "Latency_us"])
        writer.writeheader()
        writer.writerows(summary_rows)
        
    print(f"✅ 解析完成！包含延迟数据的汇总表已保存至: {OUTPUT_SUMMARY}")
    print("🎨 下一步: 您可以运行绘图脚本生成论文中的 Fig 5。")

if __name__ == "__main__":
    parse_and_analyze()
