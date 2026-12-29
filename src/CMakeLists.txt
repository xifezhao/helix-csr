add_library(helix_csr_runtime STATIC
    core/helix_engine.cpp
    core/hysteresis_router.cpp
    core/vertex_dir.cpp
    concurrency/rcu_manager.cpp
    concurrency/del_index.cpp
    concurrency/background_merger.cpp
    storage/chunked_pma.cpp
    storage/micro_log.cpp
)

target_include_directories(helix_csr_runtime
    PUBLIC
        ${CMAKE_CURRENT_SOURCE_DIR}
)

target_compile_features(helix_csr_runtime PUBLIC cxx_std_17)

target_link_libraries(helix_csr_runtime
    PUBLIC
        helix_compile_options
        Threads::Threads
)
