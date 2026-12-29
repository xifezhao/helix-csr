#include "baselines/baseline_interface.h"
#include "baselines/helix_wrapper.h"
#include "baselines/livegraph_wrapper/livegraph_wrapper.h"
#include "baselines/teseo_wrapper/teseo_wrapper.h"
#include "baselines/gtx_wrapper/gtx_wrapper.h"
#include "baselines/radixgraph_wrapper/radixgraph_wrapper.h"
#include "utils/config.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <memory>
#include <numeric>
#include <random>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

using namespace helix_csr;
using namespace helix_csr::benchmarks;

struct DatasetHeader {
    uint64_t num_vertices;
    uint64_t num_edges;
    uint64_t min_ts;
    uint64_t max_ts;
};

static bool load_binary_dataset(const std::string& path, DatasetHeader& hdr,
                                std::vector<RawEdge>& edges, size_t max_edges = 0) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        std::cerr << "Failed to open dataset: " << path << "\n";
        return false;
    }
    in.read(reinterpret_cast<char*>(&hdr), sizeof(DatasetHeader));
    size_t n = static_cast<size_t>(hdr.num_edges);
    if (max_edges > 0 && max_edges < n) n = max_edges;
    edges.resize(n);
    in.read(reinterpret_cast<char*>(edges.data()), static_cast<std::streamsize>(n * sizeof(RawEdge)));
    hdr.num_edges = n;
    // CRITICAL FIX: recompute exact [min_ts, max_ts] over the ACTUALLY LOADED edges
    // so truncated runs (--max_edges N) never query out-of-range timestamp windows!
    if (!edges.empty()) {
        uint64_t mn = std::numeric_limits<uint64_t>::max();
        uint64_t mx = 0;
        for (const auto& e : edges) {
            if (e.ts < mn) mn = e.ts;
            if (e.ts > mx) mx = e.ts;
        }
        hdr.min_ts = mn;
        hdr.max_ts = mx;
    }
    return static_cast<bool>(in);
}

// Introduce controlled bounded-jitter out-of-order arrival ratio (stream watermark model):
// each displaced edge is swapped with another edge within a local jitter window (5% of stream).
static void apply_out_of_order(std::vector<RawEdge>& edges, double ooo_ratio, uint64_t seed = 42) {
    if (ooo_ratio <= 0.0 || edges.size() < 2) return;
    std::mt19937_64 rng(seed);
    std::uniform_real_distribution<double> u01(0.0, 1.0);
    size_t n = edges.size();
    size_t jitter = std::max<size_t>(1024, n / 20);
    for (size_t i = 0; i < n; ++i) {
        if (u01(rng) < ooo_ratio) {
            size_t lo = (i > jitter) ? (i - jitter) : 0;
            size_t hi = std::min(n - 1, i + jitter);
            std::uniform_int_distribution<size_t> dist_idx(lo, hi);
            std::swap(edges[i], edges[dist_idx(rng)]);
        }
    }
}

static std::unique_ptr<TemporalGraphBaseline> make_system(const std::string& sys, const HelixConfig& base_cfg) {
    if (sys == "helix") {
        HelixConfig c = base_cfg;
        c.routing_mode = RoutingMode::FULL_HELIX;
        return std::make_unique<HelixWrapper>("HELIX-CSR", c);
    }
    if (sys == "pma_only") {
        HelixConfig c = base_cfg;
        c.routing_mode = RoutingMode::PMA_ONLY;
        return std::make_unique<HelixWrapper>("PMA-only", c);
    }
    if (sys == "fixed_log") {
        HelixConfig c = base_cfg;
        c.routing_mode = RoutingMode::FIXED_LOG_PMA;
        return std::make_unique<HelixWrapper>("Fixed-Log+PMA", c);
    }
    if (sys == "no_hysteresis") {
        HelixConfig c = base_cfg;
        c.routing_mode = RoutingMode::NO_HYSTERESIS;
        c.theta_cold = c.theta_hot;
        return std::make_unique<HelixWrapper>("w/o-Hysteresis", c);
    }
    if (sys == "helix_bit") {
        HelixConfig c = base_cfg;
        c.routing_mode = RoutingMode::FULL_HELIX;
        c.enable_bit_index = true;
        return std::make_unique<HelixWrapper>("HELIX-CSR+BIT", c);
    }
    if (sys == "helix_nofence") {
        HelixConfig c = base_cfg;
        c.routing_mode = RoutingMode::FULL_HELIX;
        c.enable_temporal_fence = false;
        return std::make_unique<HelixWrapper>("HELIX-CSR(no-fence)", c);
    }
#ifdef HELIX_ENABLE_LIVEGRAPH
    if (sys == "livegraph") return std::make_unique<LiveGraphWrapper>();
#endif
#ifdef HELIX_ENABLE_TESEO
    if (sys == "teseo") return std::make_unique<TeseoWrapper>();
#endif
#ifdef HELIX_ENABLE_GTX
    if (sys == "gtx") return std::make_unique<GTXWrapper>();
#endif
#ifdef HELIX_ENABLE_RADIXGRAPH
    if (sys == "radixgraph") return std::make_unique<RadixGraphWrapper>();
#endif
    std::cerr << "Unknown or disabled system: " << sys << "\n";
    return nullptr;
}

static double percentile(std::vector<double>& v, double p) {
    if (v.empty()) return 0.0;
    std::sort(v.begin(), v.end());
    size_t idx = static_cast<size_t>(std::min<double>(v.size() - 1, std::floor(p * v.size())));
    return v[idx];
}

// Parallel ingestion helper
static double run_parallel_ingestion(TemporalGraphBaseline& db,
                                     const std::vector<RawEdge>& edges,
                                     size_t num_threads,
                                     std::vector<std::pair<double, double>>* mem_trace = nullptr) {
    size_t n = edges.size();
    std::atomic<size_t> ingested{0};
    std::atomic<bool> done{false};

    std::thread sampler;
    if (mem_trace != nullptr) {
        sampler = std::thread([&]() {
            size_t next_pct = 10;
            while (!done.load(std::memory_order_acquire)) {
                size_t cur = ingested.load(std::memory_order_relaxed);
                size_t pct = (n > 0) ? (cur * 100 / n) : 100;
                if (pct >= next_pct) {
                    auto mem = get_process_memory_info();
                    mem_trace->emplace_back(static_cast<double>(pct),
                                            static_cast<double>(mem.rss_bytes) / (1024.0 * 1024.0 * 1024.0));
                    next_pct += 10;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(20));
            }
        });
    }

    auto t0 = std::chrono::steady_clock::now();
    std::vector<std::thread> workers;
    workers.reserve(num_threads);
    size_t chunk = (n + num_threads - 1) / num_threads;

    for (size_t t = 0; t < num_threads; ++t) {
        size_t begin = t * chunk;
        size_t end = std::min(n, begin + chunk);
        workers.emplace_back([&, t, begin, end]() {
            db.register_worker(t);
            size_t local_cnt = 0;
            for (size_t i = begin; i < end; ++i) {
                const auto& e = edges[i];
                db.insert_edge(e.src, e.dst, e.ts, e.weight);
                if ((++local_cnt & 4095U) == 0) {
                    ingested.fetch_add(4096, std::memory_order_relaxed);
                }
            }
            ingested.fetch_add(local_cnt & 4095U, std::memory_order_relaxed);
            db.unregister_worker(t);
        });
    }
    for (auto& w : workers) w.join();
    db.flush();
    auto t1 = std::chrono::steady_clock::now();

    done.store(true, std::memory_order_release);
    if (sampler.joinable()) sampler.join();
    if (mem_trace != nullptr) {
        auto mem = get_process_memory_info();
        mem_trace->emplace_back(100.0, static_cast<double>(mem.rss_bytes) / (1024.0 * 1024.0 * 1024.0));
    }

    double sec = std::chrono::duration<double>(t1 - t0).count();
    return sec;
}

// Select active query vertices that actually have edges inside [w_start, w_end]
static std::vector<uint32_t> select_query_vertices(const std::vector<RawEdge>& edges,
                                                   size_t num_vertices,
                                                   uint64_t w_start, uint64_t w_end,
                                                   size_t count = 500,
                                                   bool top_by_degree = false) {
    std::vector<uint32_t> deg(num_vertices, 0);
    for (const auto& e : edges) {
        if (e.src < num_vertices && e.ts >= w_start && e.ts <= w_end) {
            deg[e.src]++;
        }
    }
    std::vector<uint32_t> active;
    active.reserve(num_vertices / 4);
    for (uint32_t v = 0; v < num_vertices; ++v) {
        if (deg[v] >= 3) active.push_back(v);
    }
    if (active.empty()) {
        for (uint32_t v = 0; v < num_vertices; ++v) {
            if (deg[v] >= 1) active.push_back(v);
        }
    }
    if (active.empty()) {
        for (uint32_t v = 0; v < std::min<size_t>(num_vertices, count); ++v) active.push_back(v);
        return active;
    }
    if (top_by_degree) {
        std::sort(active.begin(), active.end(),
                  [&deg](uint32_t a, uint32_t b) { return deg[a] > deg[b]; });
        if (active.size() > count) active.resize(count);
        return active;
    }
    std::mt19937 rng(12345);
    std::shuffle(active.begin(), active.end(), rng);
    if (active.size() > count) active.resize(count);
    return active;
}

// Exp-0: Synthetic Zipfian skew + PMA-vs-Log crossover microbenchmark (R3-W1)
static void run_exp0_motivation(const std::string& sys, size_t num_threads, const std::string& out_csv) {
    std::ofstream out(out_csv, std::ios::app);
    // Test across Zipfian skew exponents alpha in {0.0, 0.5, 1.0, 1.5, 2.0}
    const size_t V = 100000;
    const size_t E = 2000000;
    std::vector<double> alphas = {0.0, 0.5, 1.0, 1.5, 2.0};

    for (double alpha : alphas) {
        // Generate Zipfian edge stream
        std::vector<double> cdf(V);
        double sum = 0.0;
        for (size_t i = 0; i < V; ++i) {
            sum += 1.0 / std::pow(static_cast<double>(i + 1), alpha);
            cdf[i] = sum;
        }
        for (double& x : cdf) x /= sum;

        std::mt19937_64 rng(42 + static_cast<uint64_t>(alpha * 100));
        std::uniform_real_distribution<double> u01(0.0, 1.0);
        std::vector<RawEdge> edges(E);
        for (size_t i = 0; i < E; ++i) {
            double r = u01(rng);
            uint32_t src = static_cast<uint32_t>(std::lower_bound(cdf.begin(), cdf.end(), r) - cdf.begin());
            if (src >= V) src = V - 1;
            uint32_t dst = static_cast<uint32_t>(rng() % V);
            edges[i] = RawEdge{src, dst, static_cast<uint64_t>(i), 1.0f, 0};
        }

        HelixConfig cfg;
        cfg.collect_detailed_stats = true;
        auto db = make_system(sys, cfg);
        if (!db) return;
        db->init(V, num_threads);

        double sec = run_parallel_ingestion(*db, edges, num_threads);
        double mops = (static_cast<double>(E) / 1e6) / sec;

        double write_amp = 1.0;
        uint64_t spins = 0;
        double wait_ms = 0.0;
        uint64_t transitions = 0;
        if (auto* hw = dynamic_cast<HelixWrapper*>(db.get())) {
            const auto& st = hw->raw_engine()->stats();
            write_amp = 1.0 + static_cast<double>(st.pma_elements_copied.load()) / static_cast<double>(E);
            spins = st.lock_contention_spins.load();
            wait_ms = static_cast<double>(st.lock_wait_ns.load()) / 1e6;
            transitions = st.tier_transitions.load();
        }
        auto mem = get_process_memory_info();
        double hwm_gb = static_cast<double>(mem.hwm_bytes) / (1024.0 * 1024.0 * 1024.0);

        out << db->name() << "," << alpha << "," << num_threads << ","
            << std::fixed << std::setprecision(4) << mops << ","
            << write_amp << "," << spins << "," << wait_ms << ","
            << transitions << "," << hwm_gb << "\n";
        std::cout << "[Exp0] sys=" << db->name() << " alpha=" << alpha
                  << " mops=" << mops << " wa=" << write_amp
                  << " lock_wait_ms=" << wait_ms << "\n";
    }
}

int main(int argc, char** argv) {
    std::string exp = "exp1_scalability";
    std::string sys = "helix";
    std::string dataset_path;
    std::string dataset_name = "unknown";
    std::string out_csv = "results.csv";
    size_t num_threads = 8;
    size_t max_edges = 0;
    double ooo_ratio = 0.0;

    HelixConfig cfg;

    for (int i = 1; i < argc; ++i) {
        std::string a = argv[i];
        auto next_val = [&]() -> std::string {
            return (i + 1 < argc) ? std::string(argv[++i]) : "";
        };
        if (a == "--exp") exp = next_val();
        else if (a == "--system") sys = next_val();
        else if (a == "--dataset") dataset_path = next_val();
        else if (a == "--dataset_name") dataset_name = next_val();
        else if (a == "--output") out_csv = next_val();
        else if (a == "--threads") num_threads = std::stoull(next_val());
        else if (a == "--max_edges") max_edges = std::stoull(next_val());
        else if (a == "--ooo_ratio") ooo_ratio = std::stod(next_val());
        else if (a == "--theta_hot") cfg.theta_hot = std::stod(next_val());
        else if (a == "--theta_cold") cfg.theta_cold = std::stod(next_val());
        else if (a == "--chunk_cap") cfg.chunk_capacity = std::stoull(next_val());
        else if (a == "--log_cap") cfg.micro_log_capacity = std::stoull(next_val());
        else if (a == "--merge_thresh") cfg.merge_batch_threshold = std::stoull(next_val());
        else if (a == "--detailed_stats") cfg.collect_detailed_stats = true;
    }

    if (exp == "exp0_motivation") {
        run_exp0_motivation(sys, num_threads, out_csv);
        return 0;
    }

    DatasetHeader hdr{};
    std::vector<RawEdge> edges;
    if (!load_binary_dataset(dataset_path, hdr, edges, max_edges)) {
        return 1;
    }
    if (ooo_ratio > 0.0) {
        apply_out_of_order(edges, ooo_ratio);
    }

    auto db = make_system(sys, cfg);
    if (!db) return 1;

    db->init(static_cast<size_t>(hdr.num_vertices), num_threads);
    db->set_base_ts(hdr.min_ts);

    // Memory trace only for exp6
    std::vector<std::pair<double, double>> mem_trace;
    double sec = run_parallel_ingestion(*db, edges, num_threads,
                                        (exp == "exp6_memory_vis") ? &mem_trace : nullptr);
    double mops = (static_cast<double>(hdr.num_edges) / 1e6) / sec;
    auto mem = get_process_memory_info();
    double rss_gb = static_cast<double>(mem.rss_bytes) / (1024.0 * 1024.0 * 1024.0);
    double hwm_gb = static_cast<double>(mem.hwm_bytes) / (1024.0 * 1024.0 * 1024.0);

    std::ofstream out(out_csv, std::ios::app);

    if (exp == "exp1_scalability" || exp == "exp4_ablation" || exp == "exp5_sensitivity") {
        // Also measure 1-hop 10% window latency to provide complete latency-throughput trade-off
        uint64_t span = (hdr.max_ts > hdr.min_ts) ? (hdr.max_ts - hdr.min_ts) : 1;
        uint64_t w_start = hdr.min_ts + span * 45 / 100;
        uint64_t w_end   = hdr.min_ts + span * 55 / 100;
        auto qverts = select_query_vertices(edges, static_cast<size_t>(hdr.num_vertices), w_start, w_end, 500);

        db->register_worker(0);
        std::vector<double> lats;
        lats.reserve(qverts.size());
        std::vector<QueryEdge> buf;
        size_t total_matches = 0;
        for (uint32_t v : qverts) {
            buf.clear();
            auto qt0 = std::chrono::steady_clock::now();
            total_matches += db->scan_temporal_edges(v, w_start, w_end, buf);
            auto qt1 = std::chrono::steady_clock::now();
            lats.push_back(std::chrono::duration<double, std::micro>(qt1 - qt0).count());
        }
        db->unregister_worker(0);

        double avg_us = std::accumulate(lats.begin(), lats.end(), 0.0) / std::max<size_t>(1, lats.size());
        double p99_us = percentile(lats, 0.99);

        double write_amp = 0.0;
        uint64_t transitions = 0;
        double hot_ratio = 0.0;
        if (auto* hw = dynamic_cast<HelixWrapper*>(db.get())) {
            const auto& st = hw->raw_engine()->stats();
            uint64_t ins = std::max<uint64_t>(1, st.total_inserts.load());
            write_amp = 1.0 + static_cast<double>(st.pma_elements_copied.load()) / static_cast<double>(ins);
            transitions = st.tier_transitions.load();
            hot_ratio = static_cast<double>(st.hot_routed.load()) / static_cast<double>(ins);
        }

        out << dataset_name << "," << db->name() << "," << num_threads << ","
            << cfg.theta_hot << "," << cfg.theta_cold << "," << cfg.chunk_capacity << ","
            << cfg.micro_log_capacity << ","
            << std::fixed << std::setprecision(4) << mops << "," << sec << ","
            << avg_us << "," << p99_us << "," << rss_gb << "," << hwm_gb << ","
            << write_amp << "," << transitions << "," << hot_ratio << "," << total_matches << "\n";

        std::cout << "[" << exp << "] ds=" << dataset_name << " sys=" << db->name()
                  << " T=" << num_threads << " mops=" << mops << " q_avg_us=" << avg_us
                  << " rss=" << rss_gb << "GB hwm=" << hwm_gb << "GB\n";
    } else if (exp == "exp2_temporal") {
        // Vary window selectivity: 1%, 5%, 10%, 25%, 50%, 100%
        auto qverts = select_query_vertices(edges, static_cast<size_t>(hdr.num_vertices),
                                            hdr.min_ts, hdr.max_ts, 500);
        uint64_t span = (hdr.max_ts > hdr.min_ts) ? (hdr.max_ts - hdr.min_ts) : 1;
        std::vector<double> selectivities = {0.01, 0.05, 0.10, 0.25, 0.50, 1.00};

        db->register_worker(0);
        std::vector<QueryEdge> buf;
        for (double sel : selectivities) {
            uint64_t w_len = static_cast<uint64_t>(span * sel);
            uint64_t w_start = hdr.min_ts + (span - w_len) / 2;
            uint64_t w_end = w_start + w_len;

            std::vector<double> lats;
            lats.reserve(qverts.size());
            size_t total_matches = 0;
            for (uint32_t v : qverts) {
                buf.clear();
                auto qt0 = std::chrono::steady_clock::now();
                total_matches += db->scan_temporal_edges(v, w_start, w_end, buf);
                auto qt1 = std::chrono::steady_clock::now();
                lats.push_back(std::chrono::duration<double, std::micro>(qt1 - qt0).count());
            }
            double avg_us = std::accumulate(lats.begin(), lats.end(), 0.0) / std::max<size_t>(1, lats.size());
            double p99_us = percentile(lats, 0.99);

            out << dataset_name << "," << db->name() << "," << ooo_ratio << ","
                << sel << "," << std::fixed << std::setprecision(4)
                << avg_us << "," << p99_us << "," << total_matches << "," << mops << "\n";
            std::cout << "[Exp2] ds=" << dataset_name << " sys=" << db->name()
                      << " ooo=" << ooo_ratio << " sel=" << sel
                      << " avg_us=" << avg_us << " p99_us=" << p99_us << "\n";
        }
        db->unregister_worker(0);
    } else if (exp == "exp3_analytics") {
        // 1-hop & 2-hop temporal over 20% window; BFS & SSSP over full loaded temporal span
        // using top-10 high-out-degree sources to ensure large non-trivial traversals on all 4 datasets.
        uint64_t span = (hdr.max_ts > hdr.min_ts) ? (hdr.max_ts - hdr.min_ts) : 1;
        uint64_t w_start = hdr.min_ts + span * 40 / 100;
        uint64_t w_end   = hdr.min_ts + span * 60 / 100; // 20% temporal window
        auto qverts = select_query_vertices(edges, static_cast<size_t>(hdr.num_vertices), w_start, w_end, 200);
        auto bfs_sources = select_query_vertices(edges, static_cast<size_t>(hdr.num_vertices),
                                                 hdr.min_ts, hdr.max_ts, 10, /*top_by_degree=*/true);

        db->register_worker(0);

        // 1-hop (200 queries, 20% window)
        std::vector<double> l1;
        std::vector<QueryEdge> buf;
        for (uint32_t v : qverts) {
            buf.clear();
            auto t0 = std::chrono::steady_clock::now();
            db->scan_temporal_edges(v, w_start, w_end, buf);
            auto t1 = std::chrono::steady_clock::now();
            l1.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
        }

        // 2-hop temporal (50 queries, 20% window)
        std::vector<double> l2;
        size_t n2 = std::min<size_t>(50, qverts.size());
        for (size_t i = 0; i < n2; ++i) {
            auto t0 = std::chrono::steady_clock::now();
            db->two_hop_temporal_count(qverts[i], w_start, w_end);
            auto t1 = std::chrono::steady_clock::now();
            l2.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
        }

        // BFS (10 high-degree sources, full loaded window)
        std::vector<double> lbfs;
        size_t bfs_visited_sum = 0;
        for (uint32_t src_v : bfs_sources) {
            auto t0 = std::chrono::steady_clock::now();
            bfs_visited_sum += db->bfs(src_v, static_cast<size_t>(hdr.num_vertices), hdr.min_ts, hdr.max_ts);
            auto t1 = std::chrono::steady_clock::now();
            lbfs.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
        }

        // SSSP (10 high-degree sources, full loaded window)
        std::vector<double> lsssp;
        size_t sssp_settled_sum = 0;
        for (uint32_t src_v : bfs_sources) {
            auto t0 = std::chrono::steady_clock::now();
            sssp_settled_sum += db->sssp(src_v, static_cast<size_t>(hdr.num_vertices), hdr.min_ts, hdr.max_ts);
            auto t1 = std::chrono::steady_clock::now();
            lsssp.push_back(std::chrono::duration<double, std::milli>(t1 - t0).count());
        }

        db->unregister_worker(0);

        auto mean_of = [](const std::vector<double>& v) {
            return v.empty() ? 0.0 : std::accumulate(v.begin(), v.end(), 0.0) / v.size();
        };

        out << dataset_name << "," << db->name() << ","
            << std::fixed << std::setprecision(4)
            << mean_of(l1) << "," << mean_of(l2) << ","
            << mean_of(lbfs) << "," << mean_of(lsssp) << ","
            << bfs_visited_sum << "," << sssp_settled_sum << "\n";

        std::cout << "[Exp3] ds=" << dataset_name << " sys=" << db->name()
                  << " 1hop_ms=" << mean_of(l1) << " 2hop_ms=" << mean_of(l2)
                  << " bfs_ms=" << mean_of(lbfs) << " sssp_ms=" << mean_of(lsssp) << "\n";
    } else if (exp == "exp6_memory_vis") {
        // Output memory-over-time trace + visibility latency CDF (for HELIX-CSR & baselines)
        for (const auto& [pct, gb] : mem_trace) {
            out << "MEM," << dataset_name << "," << db->name() << ","
                << pct << "," << std::fixed << std::setprecision(4) << gb << "," << hwm_gb << "\n";
        }

        // Measure write-to-visibility latency (1000 probe writes observed by concurrent reader)
        std::vector<double> vis_us;
        vis_us.reserve(1000);
        uint32_t probe_v = 0;
        uint64_t base_ts = hdr.max_ts + 1000;
        db->register_worker(0);
        std::vector<QueryEdge> buf;
        for (int k = 0; k < 1000; ++k) {
            uint64_t ts = base_ts + static_cast<uint64_t>(k);
            auto t0 = std::chrono::steady_clock::now();
            db->insert_edge(probe_v, static_cast<uint32_t>((k % 100) + 1), ts, 1.0f);
            buf.clear();
            db->scan_temporal_edges(probe_v, ts, ts, buf);
            auto t1 = std::chrono::steady_clock::now();
            vis_us.push_back(std::chrono::duration<double, std::micro>(t1 - t0).count());
        }
        db->unregister_worker(0);

        out << "VIS," << dataset_name << "," << db->name() << ","
            << std::fixed << std::setprecision(4)
            << percentile(vis_us, 0.50) << ","
            << percentile(vis_us, 0.90) << ","
            << percentile(vis_us, 0.95) << ","
            << percentile(vis_us, 0.99) << ","
            << percentile(vis_us, 0.999) << "\n";
        std::cout << "[Exp6] ds=" << dataset_name << " sys=" << db->name()
                  << " hwm=" << hwm_gb << "GB vis_p50=" << percentile(vis_us, 0.50)
                  << "us vis_p99=" << percentile(vis_us, 0.99) << "us\n";
    }

    return 0;
}
