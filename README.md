# Limit Order Book + Matching Engine

A high-performance, single-threaded Limit Order Book (LOB) with a price-time priority matching engine, written in C++20.

## Architecture

| Component | File | Description |
|-----------|------|-------------|
| **Order** | `src/Order.hpp` | 64-byte cache-line-aligned order struct with enums and Trade type |
| **PriceLevel** | `src/PriceLevel.hpp` | Intrusive doubly-linked list (FIFO) per price level |
| **FlatOrderMap** | `src/FlatOrderMap.hpp` | O(1) direct-indexed order lookup by ID |
| **MemoryPool** | `src/MemoryPool.hpp` | Slab allocator with 64-byte aligned blocks and free-list recycling |
| **OrderBook** | `src/OrderBook.hpp/cpp` | `std::map`-based bid/ask trees, lazy cancel, lazy level removal |
| **MatchingEngine** | `src/MatchingEngine.hpp/cpp` | Limit and market order matching with price-time priority |

## Performance

Benchmarked on MSVC 19.44 / x64 / Release (`/O2 /Ob3 /GL`):

| Operation | Latency |
|-----------|--------|
| add_order | ~239 ns |
| cancel_order | ~333 ns |
| match (1 fill) | ~102 ns |
| throughput | ~2.8M ops/s |

## Prerequisites

- **CMake** 3.16+
- **MSVC** (Visual Studio 2022 Build Tools) or GCC/Clang with C++20 support

## Build & Run

All commands are run from the project root directory (`lob/`).

### Configure

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
```

### Build (Release)

```powershell
cmake --build build --config Release
```

### Run Tests

```powershell
.\build\Release\lob_test.exe
```

Expected output: `13 passed, 0 failed, 13 total`

### Run Benchmarks

```powershell
.\build\Release\lob_bench.exe
```

### Run Demo

```powershell
.\build\Release\lob_main.exe
```

## Project Structure

```
lob/
├── .gitignore
├── CMakeLists.txt
├── README.md
├── src/
│   ├── Order.hpp
│   ├── PriceLevel.hpp
│   ├── FlatOrderMap.hpp
│   ├── MemoryPool.hpp
│   ├── OrderBook.hpp
│   ├── OrderBook.cpp
│   ├── MatchingEngine.hpp
│   ├── MatchingEngine.cpp
│   └── main.cpp
├── tests/
│   └── test_lob.cpp
└── bench/
    └── bench_lob.cpp
```

## Key Optimizations

- **64-byte Order struct** — fits in a single cache line, halving working set
- **Custom memory pool** — slab-allocated, 64B-aligned, free-list recycling (zero malloc in hot path)
- **FlatOrderMap** — direct-indexed array for O(1) order lookup (replaces `std::unordered_map`)
- **PriceLevel backpointer** — each Order stores its PriceLevel*, eliminating tree lookups on cancel
- **Lazy cancel** — marks orders cancelled without unlinking from the DLL; cleaned up during matching
- **Lazy level removal** — empty price levels pruned only when encountered at top-of-book
