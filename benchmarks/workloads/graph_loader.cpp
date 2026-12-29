// benchmarks/workloads/graph_loader.cpp
#include "graph_loader.h"
#include <iostream>
#include <sstream>
#include <algorithm>
#include <stdexcept>

namespace helix_csr {
namespace benchmarks {

GraphLoader::GraphLoader(const std::string& filepath, bool is_directed)
    : filepath_(filepath), is_directed_(is_directed), max_vertex_id_(0), total_edges_read_(0) {
    
    file_stream_.open(filepath_);
    if (!file_stream_.is_open()) {
        throw std::runtime_error("Failed to open dataset file: " + filepath_);
    }
}

GraphLoader::~GraphLoader() {
    if (file_stream_.is_open()) {
        file_stream_.close();
    }
}

void GraphLoader::reset() {
    file_stream_.clear();
    file_stream_.seekg(0, std::ios::beg);
    total_edges_read_ = 0;
}

bool GraphLoader::parse_line(const std::string& line, RawEdge& edge) {
    // 忽略空行和注释行 (通常以 # 或 % 开头)
    if (line.empty() || line[0] == '#' || line[0] == '%') {
        return false;
    }

    // 针对 StackOverflow 和 Twitter 数据集的标准解析 (Source, Target, Timestamp, [Weight])
    // 使用 sscanf 或轻量级 stringstream 提取数据
    std::istringstream iss(line);
    if (!(iss >> edge.source_id >> edge.target_id >> edge.timestamp)) {
        return false; // 格式错误或列数不足
    }

    // 尝试读取可选的权重列，如果没有则默认为 1.0
    if (!(iss >> edge.weight)) {
        edge.weight = 1.0f;
    }

    // 更新全局最大顶点 ID，用于初始化存储引擎的顶点目录大小
    max_vertex_id_ = std::max({max_vertex_id_, edge.source_id, edge.target_id});
    return true;
}

size_t GraphLoader::next_batch(size_t batch_size, std::vector<RawEdge>& batch_edges) {
    batch_edges.clear();
    batch_edges.reserve(is_directed_ ? batch_size : batch_size * 2);

    std::string line;
    size_t edges_collected = 0;

    while (edges_collected < batch_size && std::getline(file_stream_, line)) {
        RawEdge edge;
        if (parse_line(line, edge)) {
            batch_edges.push_back(edge);
            edges_collected++;
            total_edges_read_++;

            // 如果是无向图，自动注入反向边 (保持时间戳一致)
            if (!is_directed_) {
                RawEdge reverse_edge = {edge.target_id, edge.source_id, edge.timestamp, edge.weight};
                batch_edges.push_back(reverse_edge);
            }
        }
    }

    return edges_collected;
}

} // namespace benchmarks
} // namespace helix_csr
