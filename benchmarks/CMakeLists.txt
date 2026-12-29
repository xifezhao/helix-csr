# Unified benchmark driver + optional real SOTA baseline integrations
set(BASELINES_ROOT "" CACHE PATH "Root directory containing cloned SOTA baseline repositories")

add_executable(unified_bench
    workloads/unified_bench.cpp
)

target_include_directories(unified_bench
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
        ${PROJECT_SOURCE_DIR}/src
)

target_link_libraries(unified_bench
    PRIVATE
        helix_csr_runtime
)

if(BASELINES_ROOT)
    # 1. LiveGraph (VLDB 2020)
    if(EXISTS "${BASELINES_ROOT}/livegraph/build_lib/liblivegraph.a")
        message(STATUS "Enabling baseline: LiveGraph (VLDB'20)")
        target_compile_definitions(unified_bench PRIVATE HELIX_ENABLE_LIVEGRAPH)
        target_include_directories(unified_bench PRIVATE "${BASELINES_ROOT}/livegraph")
        target_link_libraries(unified_bench PRIVATE "${BASELINES_ROOT}/livegraph/build_lib/liblivegraph.a" tbb)
    endif()

    # 2. Teseo (VLDB 2021)
    if(EXISTS "${BASELINES_ROOT}/teseo/build/libteseo.a")
        message(STATUS "Enabling baseline: Teseo (VLDB'21)")
        target_compile_definitions(unified_bench PRIVATE HELIX_ENABLE_TESEO)
        target_include_directories(unified_bench PRIVATE "${BASELINES_ROOT}/teseo/include" "${BASELINES_ROOT}/teseo/build/include")
        target_link_libraries(unified_bench PRIVATE "${BASELINES_ROOT}/teseo/build/libteseo.a" numa event event_pthreads)
    endif()

    # 3. GTX (SIGMOD 2025)
    if(EXISTS "${BASELINES_ROOT}/gtx/build_lib/libgtx.a")
        message(STATUS "Enabling baseline: GTX (SIGMOD'25)")
        target_compile_definitions(unified_bench PRIVATE HELIX_ENABLE_GTX)
        target_include_directories(unified_bench PRIVATE "${BASELINES_ROOT}/gtx" "${BASELINES_ROOT}/gtx/Libraries")
        target_link_libraries(unified_bench PRIVATE "${BASELINES_ROOT}/gtx/build_lib/libgtx.a" gomp tbb)
    endif()

    # 4. RadixGraph (SIGMOD 2026)
    if(EXISTS "${BASELINES_ROOT}/radixgraph/build/libRG.a")
        message(STATUS "Enabling baseline: RadixGraph (SIGMOD'26)")
        target_compile_definitions(unified_bench PRIVATE HELIX_ENABLE_RADIXGRAPH)
        target_include_directories(unified_bench PRIVATE "${BASELINES_ROOT}/radixgraph")
        target_link_libraries(unified_bench PRIVATE "${BASELINES_ROOT}/radixgraph/build/libRG.a" gomp)
    endif()
endif()
