add_executable(ingestion_runner
	ingestion_runner.cpp
	graph_loader.cpp
)

add_executable(query_runner
	query_runner.cpp
	graph_loader.cpp
)

add_executable(visibility_runner
	visibility_runner.cpp
	graph_loader.cpp
)

add_executable(memory_time_runner
	memory_time_runner.cpp
	graph_loader.cpp
)

add_executable(complex_query_runner
	complex_query_runner.cpp
	graph_loader.cpp
)

foreach(target ingestion_runner query_runner visibility_runner memory_time_runner complex_query_runner)
	target_include_directories(${target}
		PRIVATE
			${CMAKE_CURRENT_SOURCE_DIR}
			${CMAKE_SOURCE_DIR}
	)

	set_target_properties(${target}
		PROPERTIES
			RUNTIME_OUTPUT_DIRECTORY ${PROJECT_BINARY_DIR}/benchmarks
	)

	target_link_libraries(${target} PRIVATE helix_csr_runtime)

	target_compile_features(${target} PRIVATE cxx_std_17)

	target_compile_options(${target}
		PRIVATE
			-Wall
			-Wextra
			-pthread
	)
endforeach()