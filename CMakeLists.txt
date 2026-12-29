cmake_minimum_required(VERSION 3.20)
project(Zecap VERSION 0.0.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# The optimization level comes from the build type (Release: -O3, Debug: -O0),
# so debug and sanitizer builds stay unoptimized and debuggable.
if(CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_compile_options(
        -Wall
        -Wextra
        -Wpedantic
        -Werror
        $<$<CONFIG:Release>:-march=native>
    )
endif()

# LTO only in Release, through CMake, so that both compile and link get the flag.
set(CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE ON)

# Header-only and dependency-free: consumers get only the include path.
add_library(zecap INTERFACE)
target_include_directories(zecap INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/include)

# Tests and benchmarks are on by default only when zecap is the top-level project:
# a consumer using add_subdirectory or FetchContent does not need GTest, Benchmark or RapidJSON.
# (PROJECT_IS_TOP_LEVEL needs CMake 3.21; the minimum here is 3.20.)
if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    set(ZECAP_IS_TOP_LEVEL ON)
else()
    set(ZECAP_IS_TOP_LEVEL OFF)
endif()
option(ZECAP_BUILD_TESTS "Build zecap tests and benchmarks" ${ZECAP_IS_TOP_LEVEL})

if(ZECAP_BUILD_TESTS)
    enable_testing()
    find_package(GTest REQUIRED)
    find_package(benchmark REQUIRED)
    find_package(RapidJSON REQUIRED)

    # Replaces the global operator new to count allocations: see tests/support/allocation_counter.hpp.
    # An OBJECT library, so its operator new is always linked in, never skipped like an unused
    # member of a static archive.
    add_library(zecap_allocation_counter OBJECT tests/support/allocation_counter.cpp)
    target_include_directories(zecap_allocation_counter PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/tests)

    add_executable(zecap_tests
        tests/test_string_literal.cpp
        tests/test_string.cpp
        tests/test_string_arg.cpp
        tests/test_allocations.cpp
        tests/test_string_list_arg.cpp
    )

    target_link_libraries(zecap_tests PRIVATE
        zecap
        zecap_allocation_counter
        GTest::gtest_main
        rapidjson
    )

    include(GoogleTest)
    gtest_discover_tests(zecap_tests)

    # Compile-fail tests: code that must NOT compile, such as a local array passed as a literal.
    # static_assert with SFINAE cannot check these: a failed consteval call is a hard error,
    # not a substitution failure. Each file is its own EXCLUDE_FROM_ALL target; its CTest test
    # builds that target and passes only if the output matches the file's
    # "// expected-error: <regex>" line, so a typo or an unrelated error does not count as a pass.
    # A file with "// only-compiler: <CMAKE_CXX_COMPILER_ID>" (e.g. Clang, for lifetimebound) runs
    # only on that compiler; elsewhere its test is DISABLED, so ctest lists it as not run.
    set(ZECAP_COMPILE_FAIL_SOURCES
        tests/compile_fail/string_literal_from_local_array.cpp
        tests/compile_fail/string_literal_not_null_terminated.cpp
        tests/compile_fail/string_from_local_array.cpp
        tests/compile_fail/string_arg_from_local_array.cpp
        tests/compile_fail/string_arg_from_array_parameter.cpp
        tests/compile_fail/lifetimebound_view_of_temporary.cpp
        tests/compile_fail/lifetimebound_c_str_of_temporary.cpp
        tests/compile_fail/lifetimebound_local_arg_of_temporary_string.cpp
        tests/compile_fail/lifetimebound_return_view_of_local_string.cpp
        tests/compile_fail/lifetimebound_return_view_of_local_buffer.cpp
    )

    foreach(source IN LISTS ZECAP_COMPILE_FAIL_SOURCES)
        get_filename_component(name ${source} NAME_WE)
        file(STRINGS ${source} expected_error REGEX "^// expected-error: " LIMIT_COUNT 1)
        if(NOT expected_error)
            message(FATAL_ERROR "${source}: missing a '// expected-error: <regex>' line")
        endif()
        string(REGEX REPLACE "^// expected-error: " "" expected_error "${expected_error}")

        file(STRINGS ${source} only_compiler REGEX "^// only-compiler: " LIMIT_COUNT 1)
        string(REGEX REPLACE "^// only-compiler: " "" only_compiler "${only_compiler}")

        add_library(compile_fail_${name} OBJECT EXCLUDE_FROM_ALL ${source})
        target_link_libraries(compile_fail_${name} PRIVATE zecap)

        add_test(NAME compile_fail.${name}
            COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR}
                    --target compile_fail_${name} --config $<CONFIG>)
        # PASS_REGULAR_EXPRESSION alone decides the result, the exit code is ignored.
        # RESOURCE_LOCK: with ctest -j, two builds in one build tree must not run at once.
        set_tests_properties(compile_fail.${name} PROPERTIES
            PASS_REGULAR_EXPRESSION "${expected_error}"
            RESOURCE_LOCK zecap_build_tree
        )
        if(only_compiler AND NOT CMAKE_CXX_COMPILER_ID STREQUAL only_compiler)
            set_tests_properties(compile_fail.${name} PROPERTIES DISABLED TRUE)
        endif()
    endforeach()

    # Benchmarks: a separate binary at bin/zecap_benchmarks (see scripts/build/run_benchmarks.sh
    # and benchmarks/README.md).
    set(ZECAP_BENCHMARK_SOURCES
        benchmarks/cold.cpp
        benchmarks/sinks.cpp
        benchmarks/bench_keep.cpp
        benchmarks/bench_read.cpp
        benchmarks/bench_layers.cpp
        benchmarks/bench_long.cpp
        benchmarks/list_sinks.cpp
        benchmarks/bench_lists.cpp
        benchmarks/multi_sinks.cpp
        benchmarks/bench_multi.cpp
        benchmarks/maybe_sinks.cpp
        benchmarks/bench_maybe.cpp
        benchmarks/list_erasure_sinks.cpp
        benchmarks/bench_list_any.cpp
        benchmarks/field_read_sinks.cpp
        benchmarks/bench_field_read.cpp
    )

    if(ZECAP_BENCHMARK_SOURCES)
        add_executable(zecap_benchmarks ${ZECAP_BENCHMARK_SOURCES})
        target_link_libraries(zecap_benchmarks PRIVATE
            zecap
            zecap_allocation_counter
            benchmark::benchmark_main
        )
        # The reference implementation of std::ranges::any_view (P3411), Beman any_view 1.1.0,
        # for bench_list_any.cpp only. It is not part of this repository: CMake downloads the
        # archive of that commit at configure time and checks its hash. Its license is Apache 2.0
        # with LLVM exceptions. Only its headers are used: SOURCE_SUBDIR names a folder that has no
        # CMakeLists.txt, so that the project's own CMake files are not run.
        include(FetchContent)
        if(POLICY CMP0135)
            cmake_policy(SET CMP0135 NEW) # extracted files get the time of extraction
        endif()
        FetchContent_Declare(beman_any_view
            URL https://github.com/bemanproject/any_view/archive/beed5a3e46c1f331851e5c50b9369c96a3ea0988.tar.gz
            URL_HASH SHA256=b24a615e6be792b04ee1027bfc1fbd349217d7a9da549f8940c2f2974bfd3d29
            SOURCE_SUBDIR headers_only
        )
        FetchContent_MakeAvailable(beman_any_view)
        # SYSTEM: the warnings this project turns into errors are not applied to its headers.
        target_include_directories(zecap_benchmarks SYSTEM PRIVATE
            ${beman_any_view_SOURCE_DIR}/include
        )
        # No LTO: the functions under test live in sinks.cpp, and every call to them must stay
        # a real call across a .cpp boundary. With LTO the linker would inline them into the
        # benchmarks and specialise them for the callers' constants.
        # The _RELEASE property is the one to clear: it is set from
        # CMAKE_INTERPROCEDURAL_OPTIMIZATION_RELEASE above and wins over the plain one.
        set_target_properties(zecap_benchmarks zecap_allocation_counter PROPERTIES
            INTERPROCEDURAL_OPTIMIZATION OFF
            INTERPROCEDURAL_OPTIMIZATION_RELEASE OFF
        )
        set_target_properties(zecap_benchmarks PROPERTIES
            RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin
        )
    endif()
endif()
