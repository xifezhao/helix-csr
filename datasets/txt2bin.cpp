// Fast streaming graph preprocessor: converts edge list (from stdin or file)
// into contiguous 0-based vertex IDs and 24-byte binary RawEdge stream.
// Usage: zcat file.txt.gz | ./txt2bin <out.bin> [--has-ts] [--max-edges N] [--undirected]
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <limits>
#include <string>
#include <unordered_map>
#include <vector>

struct DatasetHeader {
    uint64_t num_vertices;
    uint64_t num_edges;
    uint64_t min_ts;
    uint64_t max_ts;
};

struct RawEdge {
    uint32_t src;
    uint32_t dst;
    uint64_t ts;
    float weight;
    uint32_t pad;
};

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "Usage: zcat file.txt.gz | " << argv[0]
                  << " <out.bin> [--has-ts] [--max-edges N] [--undirected]\n";
        return 1;
    }
    std::string out_path = argv[1];
    bool has_ts = false;
    bool undirected = false;
    uint64_t max_edges = 0;

    for (int i = 2; i < argc; ++i) {
        std::string a = argv[i];
        if (a == "--has-ts") has_ts = true;
        else if (a == "--undirected") undirected = true;
        else if (a == "--max-edges" && i + 1 < argc) max_edges = std::stoull(argv[++i]);
    }

    std::ios::sync_with_stdio(false);
    std::cin.tie(nullptr);

    std::ofstream out(out_path, std::ios::binary);
    if (!out) {
        std::cerr << "Cannot open output: " << out_path << "\n";
        return 1;
    }

    DatasetHeader hdr{0, 0, std::numeric_limits<uint64_t>::max(), 0};
    out.write(reinterpret_cast<const char*>(&hdr), sizeof(hdr));

    std::unordered_map<uint64_t, uint32_t> id_map;
    id_map.reserve(1 << 22);
    uint32_t next_vid = 0;

    auto map_id = [&](uint64_t raw) -> uint32_t {
        auto [it, inserted] = id_map.emplace(raw, next_vid);
        if (inserted) ++next_vid;
        return it->second;
    };

    std::vector<RawEdge> buf;
    buf.reserve(1 << 20);
    std::string line;
    uint64_t edge_cnt = 0;

    auto flush_buf = [&]() {
        if (!buf.empty()) {
            out.write(reinterpret_cast<const char*>(buf.data()),
                      static_cast<std::streamsize>(buf.size() * sizeof(RawEdge)));
            buf.clear();
        }
    };

    while (std::getline(std::cin, line)) {
        if (line.empty() || line[0] == '#' || line[0] == '%') continue;
        const char* p = line.c_str();
        char* end1 = nullptr;
        uint64_t u_raw = std::strtoull(p, &end1, 10);
        if (end1 == p) continue;
        char* end2 = nullptr;
        uint64_t v_raw = std::strtoull(end1, &end2, 10);
        if (end2 == end1) continue;

        uint64_t ts = edge_cnt;
        if (has_ts) {
            char* end3 = nullptr;
            uint64_t parsed_ts = std::strtoull(end2, &end3, 10);
            if (end3 != end2) ts = parsed_ts;
        }

        uint32_t u = map_id(u_raw);
        uint32_t v = map_id(v_raw);
        if (ts < hdr.min_ts) hdr.min_ts = ts;
        if (ts > hdr.max_ts) hdr.max_ts = ts;

        buf.push_back(RawEdge{u, v, ts, 1.0f, 0});
        ++edge_cnt;
        if (undirected && (!max_edges || edge_cnt < max_edges)) {
            buf.push_back(RawEdge{v, u, ts, 1.0f, 0});
            ++edge_cnt;
        }
        if (buf.size() >= (1 << 20)) flush_buf();
        if (max_edges > 0 && edge_cnt >= max_edges) break;
    }
    flush_buf();

    hdr.num_vertices = next_vid;
    hdr.num_edges = edge_cnt;
    if (edge_cnt == 0) hdr.min_ts = 0;

    out.seekp(0, std::ios::beg);
    out.write(reinterpret_cast<const char*>(&hdr), sizeof(hdr));
    out.close();

    std::cout << "Done: " << out_path << " | V=" << hdr.num_vertices
              << " | E=" << hdr.num_edges
              << " | ts=[" << hdr.min_ts << ", " << hdr.max_ts << "]\n";
    return 0;
}
