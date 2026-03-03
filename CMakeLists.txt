
cmake_minimum_required(VERSION 3.16)
project(LimitOrderBook LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(LOB_SOURCES
    src/OrderBook.cpp
    src/MatchingEngine.cpp
)

set(LOB_HEADERS
    src/Order.hpp
    src/MemoryPool.hpp
    src/PriceLevel.hpp
    src/FlatOrderMap.hpp
    src/OrderBook.hpp
    src/MatchingEngine.hpp
)

if(MSVC)
    set(LOB_RELEASE_FLAGS /O2 /Ob3 /GL /DNDEBUG)
    set(LOB_DEBUG_FLAGS /Od /Zi)
    set(LOB_COMMON_FLAGS /W4 /permissive-)

    if(CMAKE_BUILD_TYPE STREQUAL "Debug")
        list(APPEND LOB_DEBUG_FLAGS /fsanitize=address)
    endif()
else()
    set(LOB_RELEASE_FLAGS -O3 -march=native -DNDEBUG -flto)
    set(LOB_DEBUG_FLAGS -O0 -g -fno-omit-frame-pointer)
    set(LOB_COMMON_FLAGS -Wall -Wextra -Wpedantic -Wconversion -Wshadow)

    if(CMAKE_BUILD_TYPE STREQUAL "Debug")
        list(APPEND LOB_DEBUG_FLAGS -fsanitize=address -fsanitize=undefined)
    endif()
endif()

function(apply_lob_flags target)
    target_compile_options(${target} PRIVATE
        ${LOB_COMMON_FLAGS}
        $<$<CONFIG:Release>:${LOB_RELEASE_FLAGS}>
        $<$<CONFIG:Debug>:${LOB_DEBUG_FLAGS}>
    )
    if(NOT MSVC)
        target_link_options(${target} PRIVATE
            $<$<CONFIG:Release>:-flto>
            $<$<CONFIG:Debug>:-fsanitize=address -fsanitize=undefined>
        )
    elseif(CMAKE_BUILD_TYPE STREQUAL "Debug")
    endif()
endfunction()

add_executable(lob_main
    src/main.cpp
    ${LOB_SOURCES}
)
target_include_directories(lob_main PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
apply_lob_flags(lob_main)

add_executable(lob_test
    tests/test_lob.cpp
    ${LOB_SOURCES}
)
target_include_directories(lob_test PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
apply_lob_flags(lob_test)

enable_testing()
add_test(NAME lob_unit_tests COMMAND lob_test)

add_executable(lob_bench
    bench/bench_lob.cpp
    ${LOB_SOURCES}
)
target_include_directories(lob_bench PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
apply_lob_flags(lob_bench)

message(STATUS "")
message(STATUS "╔══════════════════════════════════════════════════╗")
message(STATUS "║      Limit Order Book — Build Configuration     ║")
message(STATUS "╠══════════════════════════════════════════════════╣")
message(STATUS "║  C++ Standard:    C++${CMAKE_CXX_STANDARD}")
message(STATUS "║  Build Type:      ${CMAKE_BUILD_TYPE}")
message(STATUS "║  Compiler:        ${CMAKE_CXX_COMPILER_ID} ${CMAKE_CXX_COMPILER_VERSION}")
message(STATUS "║  Targets:         lob_main, lob_test, lob_bench")
message(STATUS "╚══════════════════════════════════════════════════╝")
message(STATUS "")
