#!/usr/bin/env python3
# experiments/exp1_scalability/parse_results.py
# ---------------------------------------------------------------------------
# 描述: 解析 HELIX-CSR 扩展性测试结果，计算加速比 (Speedup) 与标准差 (StdDev)
# ---------------------------------------------------------------------------

import csv
import sys
import os
import statistics

INPUT_CSV = "fig4_scalability_results.csv"
OUTPUT_SUMMARY = "fig4_speedup_summary.csv"

def parse_and_analyze():
    if not os.path.exists(INPUT_CSV):
        print(f"❌ 错误: 找不到输入文件 {INPUT_CSV}")
        print("请先运行 ./run_scalability.sh 生成数据。")
        sys.exit(1)

    # 结构化存储解析结果: { dataset_name: { threads: [run1, run2, run3] } }
    results = {}

    print(f"📥 正在读取原始数据: {INPUT_CSV}...\n")
    
    with open(INPUT_CSV, mode='r', encoding='utf-8') as f:
        reader = csv.DictReader(f)
        for row in reader:
            dataset = row["Dataset"]
            threads = int(row["Threads"])
            r1 = float(row["Run1_QPS"])
            r2 = float(row["Run2_QPS"])
            r3 = float(row["Run3_QPS"])
            
            if dataset not in results:
                results[dataset] = {}
            results[dataset][threads] = [r1, r2, r3]

    summary_rows = []

    for dataset, data in results.items():
        print(f"📊 数据集: {dataset}")
        print("-" * 105)
        print(f"{'Threads':<10} | {'Avg QPS (edges/s)':<20} | {'StdDev':<15} | {'CV (%)':<10} | {'Speedup':<10} | {'Ideal Speedup':<15}")
        print("-" * 105)

        base_runs = data.get(1, None)
        if base_runs is None or statistics.mean(base_runs) == 0:
            print("⚠️ 警告: 缺少单线程基准数据，无法计算加速比。\n")
            continue
        
        base_mean = statistics.mean(base_runs)

        for threads in sorted(data.keys()):
            runs = data[threads]
            mean_qps = statistics.mean(runs)
            std_dev = statistics.stdev(runs) if len(runs) > 1 else 0.0
            cv = (std_dev / mean_qps) * 100 if mean_qps > 0 else 0.0
            
            speedup = mean_qps / base_mean
            ideal_speedup = float(threads)
            
            # 学术规范: 检查系统噪声
            cv_warning = " ⚠️ HIGH NOISE" if cv > 5.0 else ""
            
            print(f"{threads:<10} | {int(mean_qps):<20} | {int(std_dev):<15} | {cv:<10.2f}{cv_warning} | {speedup:<10.2f}x | {ideal_speedup:<15.1f}x")
            
            summary_rows.append({
                "Dataset": dataset,
                "Threads": threads,
                "Avg_QPS": int(mean_qps),
                "StdDev": int(std_dev),
                "CV_Pct": round(cv, 2),
                "Speedup": round(speedup, 2)
            })
        print("-" * 105 + "\n")

    with open(OUTPUT_SUMMARY, mode='w', encoding='utf-8', newline='') as f:
        writer = csv.DictWriter(f, fieldnames=["Dataset", "Threads", "Avg_QPS", "StdDev", "CV_Pct", "Speedup"])
        writer.writeheader()
        writer.writerows(summary_rows)
        
    print(f"✅ 解析完成！包含加速比的汇总数据已保存至: {OUTPUT_SUMMARY}")
    print("🎨 下一步: 您可以运行绘图脚本生成论文中的 Fig 4。")

if __name__ == "__main__":
    parse_and_analyze()
