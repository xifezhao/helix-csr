// benchmarks/workloads/graph_loader.h
#pragma once

#include <string>
#include <vector>
#include <cstdint>
#include <fstream>

namespace helix_csr {
namespace benchmarks {

// 原始时序边：用于从数据集中解析出的完整边信息
// (注：存储引擎内部的 TemporalEdge 不包含 source_id，因为它是挂载在源顶点的目录下的)
struct RawEdge {
    uint32_t source_id;
    uint32_t target_id;
    uint64_t timestamp;
    float weight;
};

class GraphLoader {
public:
    /**
     * @brief 构造函数，打开并初始化数据集文件
     * @param filepath 数据集文件路径 (支持 TSV/CSV 格式)
     * @param is_directed 是否为有向图 (如果是无向图，加载器会自动生成反向边)
     */
    explicit GraphLoader(const std::string& filepath, bool is_directed = true);
    ~GraphLoader();

    // 禁用拷贝与赋值
    GraphLoader(const GraphLoader&) = delete;
    GraphLoader& operator=(const GraphLoader&) = delete;

    /**
     * @brief 流式获取下一批次的边数据，用于模拟高吞吐摄取 (Ingestion)
     * @param batch_size 期望获取的边数量
     * @param batch_edges 用于接收数据的容器
     * @return 实际读取的边数量 (如果到达文件末尾，返回值可能小于 batch_size)
     */
    size_t next_batch(size_t batch_size, std::vector<RawEdge>& batch_edges);

    /**
     * @brief 重置读取指针到文件头部 (用于多轮 Benchmark)
     */
    void reset();

    // 获取图的元数据
    uint32_t get_max_vertex_id() const { return max_vertex_id_; }
    size_t get_total_edges_read() const { return total_edges_read_; }

private:
    std::string filepath_;
    std::ifstream file_stream_;
    bool is_directed_;

    uint32_t max_vertex_id_;
    size_t total_edges_read_;

    // 内部解析辅助函数
    bool parse_line(const std::string& line, RawEdge& edge);
};

} // namespace benchmarks
} // namespace helix_csr
