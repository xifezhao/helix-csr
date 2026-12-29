#include "vertex_dir.h"

namespace helix_csr {

VertexDirectory::VertexDirectory(size_t max_vertices)
    : entries_(max_vertices) {}

VertexDirectory::~VertexDirectory() {
    for (auto& e : entries_) {
        storage::ChunkDirectory* dir = e.pma_dir.load(std::memory_order_relaxed);
        delete dir;
        storage::MicroLog* log = e.log_head.load(std::memory_order_relaxed);
        while (log != nullptr) {
            storage::MicroLog* next = log->next.load(std::memory_order_relaxed);
            delete log;
            log = next;
        }
    }
}

} // namespace helix_csr
