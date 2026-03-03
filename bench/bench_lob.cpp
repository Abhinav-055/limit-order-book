#include "../src/MatchingEngine.hpp"
#include "../src/MemoryPool.hpp"
#include "../src/Order.hpp"

#include <cstdio>
#include <cstdint>
#include <chrono>
#include <random>
#include <vector>
#include <algorithm>
#include <numeric>
#include <cstring>
#include <cmath>


#if defined(__x86_64__) || defined(_M_X64) || defined(__i386__) || defined(_M_IX86)
#define HAS_RDTSC 1
#ifdef _MSC_VER
#include <intrin.h>
static inline uint64_t rdtsc() { return __rdtsc(); }
#else
static inline uint64_t rdtsc() {
    uint32_t lo, hi;
    __asm__ __volatile__("rdtsc" : "=a"(lo), "=d"(hi));
    return (static_cast<uint64_t>(hi) << 32) | lo;
}
#endif
#else
#define HAS_RDTSC 0
static inline uint64_t rdtsc() { return 0; }
#endif


static uint64_t now_ns() {
    using clock = std::chrono::high_resolution_clock;
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(
            clock::now().time_since_epoch()).count());
}

struct BenchResult {
    std::string name;
    size_t      ops;
    double      total_sec;
    uint64_t    p50_ns, p95_ns, p99_ns, p999_ns;
    double      avg_ns;
    uint64_t    p50_cycles, p95_cycles, p99_cycles, p999_cycles;
    double      avg_cycles;
};

static void print_result(const BenchResult& r) {
    std::printf("\n-------------------------------------------------------\n");
    std::printf("  BENCHMARK: %s  (%zu ops)\n", r.name.c_str(), r.ops);
    std::printf("-------------------------------------------------------\n");
    std::printf("  Throughput:    %.0f ops/sec\n",
                static_cast<double>(r.ops) / r.total_sec);
    std::printf("  Avg latency:   %.1f ns\n", r.avg_ns);
    std::printf("  p50:           %lu ns\n", static_cast<unsigned long>(r.p50_ns));
    std::printf("  p95:           %lu ns\n", static_cast<unsigned long>(r.p95_ns));
    std::printf("  p99:           %lu ns\n", static_cast<unsigned long>(r.p99_ns));
    std::printf("  p99.9:         %lu ns\n", static_cast<unsigned long>(r.p999_ns));
#if HAS_RDTSC
    std::printf("  Avg cycles:    %.1f\n", r.avg_cycles);
    std::printf("  p50 cycles:    %lu\n", static_cast<unsigned long>(r.p50_cycles));
    std::printf("  p99 cycles:    %lu\n", static_cast<unsigned long>(r.p99_cycles));
#endif
    std::printf("-------------------------------------------------------\n");
}

template<typename Vec>
static uint64_t percentile(Vec& sorted_data, double pct) {
    size_t idx = static_cast<size_t>(pct / 100.0 * static_cast<double>(sorted_data.size()));
    if (idx >= sorted_data.size()) idx = sorted_data.size() - 1;
    return sorted_data[idx];
}


static BenchResult bench_add_order(size_t n) {
    MemoryPool pool(n + 1000);
    MatchingEngine engine(pool);

    std::mt19937_64 rng(12345);
    std::uniform_real_distribution<double> bid_price(90.0, 99.0);
    std::uniform_real_distribution<double> ask_price(101.0, 110.0);
    std::uniform_int_distribution<uint32_t> qty_dist(1, 500);
    std::uniform_int_distribution<int> side_dist(0, 1);

    std::vector<Order*> orders(n);
    for (size_t i = 0; i < n; ++i) {
        orders[i] = pool.pool_alloc();
        orders[i]->order_id = i + 1;
        orders[i]->timestamp = now_ns();
        int s = side_dist(rng);
        orders[i]->side = s == 0 ? OrderSide::BID : OrderSide::ASK;
        orders[i]->price = (s == 0) ?
            std::round(bid_price(rng) * 100.0) / 100.0 :
            std::round(ask_price(rng) * 100.0) / 100.0;
        orders[i]->quantity = qty_dist(rng);
        orders[i]->remaining_qty = orders[i]->quantity;
        orders[i]->type = OrderType::LIMIT;
        orders[i]->status = OrderStatus::OPEN;
        orders[i]->set_symbol("AAPL");
    }

    std::vector<uint64_t> latencies_ns(n);
    std::vector<uint64_t> latencies_cyc(n);

    auto wall_start = std::chrono::high_resolution_clock::now();

    for (size_t i = 0; i < n; ++i) {
        uint64_t c0 = rdtsc();
        auto t0 = std::chrono::high_resolution_clock::now();

        engine.process_order(orders[i]);

        auto t1 = std::chrono::high_resolution_clock::now();
        uint64_t c1 = rdtsc();

        latencies_ns[i] = static_cast<uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count());
        latencies_cyc[i] = c1 - c0;
    }

    auto wall_end = std::chrono::high_resolution_clock::now();
    double wall_sec = std::chrono::duration<double>(wall_end - wall_start).count();

    std::sort(latencies_ns.begin(), latencies_ns.end());
    std::sort(latencies_cyc.begin(), latencies_cyc.end());

    double avg_ns = static_cast<double>(
        std::accumulate(latencies_ns.begin(), latencies_ns.end(), uint64_t(0))) /
        static_cast<double>(n);
    double avg_cyc = static_cast<double>(
        std::accumulate(latencies_cyc.begin(), latencies_cyc.end(), uint64_t(0))) /
        static_cast<double>(n);

    return {
        "add_order (no match)", n, wall_sec,
        percentile(latencies_ns, 50), percentile(latencies_ns, 95),
        percentile(latencies_ns, 99), percentile(latencies_ns, 99.9),
        avg_ns,
        percentile(latencies_cyc, 50), percentile(latencies_cyc, 95),
        percentile(latencies_cyc, 99), percentile(latencies_cyc, 99.9),
        avg_cyc
    };
}


static BenchResult bench_cancel_order(size_t n) {
    MemoryPool pool(n + 1000);
    MatchingEngine engine(pool);

    std::mt19937_64 rng(54321);
    std::uniform_real_distribution<double> bid_price(90.0, 99.0);
    std::uniform_real_distribution<double> ask_price(101.0, 110.0);
    std::uniform_int_distribution<uint32_t> qty_dist(1, 500);
    std::uniform_int_distribution<int> side_dist(0, 1);

    for (size_t i = 0; i < n; ++i) {
        Order* o = pool.pool_alloc();
        o->order_id = i + 1;
        o->timestamp = now_ns();
        int s = side_dist(rng);
        o->side = s == 0 ? OrderSide::BID : OrderSide::ASK;
        o->price = (s == 0) ?
            std::round(bid_price(rng) * 100.0) / 100.0 :
            std::round(ask_price(rng) * 100.0) / 100.0;
        o->quantity = qty_dist(rng);
        o->remaining_qty = o->quantity;
        o->type = OrderType::LIMIT;
        o->status = OrderStatus::OPEN;
        o->set_symbol("AAPL");
        engine.process_order(o);
    }

    std::vector<uint64_t> cancel_ids(n);
    std::iota(cancel_ids.begin(), cancel_ids.end(), 1);
    std::shuffle(cancel_ids.begin(), cancel_ids.end(), rng);

    std::vector<uint64_t> latencies_ns(n);
    std::vector<uint64_t> latencies_cyc(n);

    auto wall_start = std::chrono::high_resolution_clock::now();

    for (size_t i = 0; i < n; ++i) {
        uint64_t c0 = rdtsc();
        auto t0 = std::chrono::high_resolution_clock::now();

        engine.cancel_order(cancel_ids[i]);

        auto t1 = std::chrono::high_resolution_clock::now();
        uint64_t c1 = rdtsc();

        latencies_ns[i] = static_cast<uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count());
        latencies_cyc[i] = c1 - c0;
    }

    auto wall_end = std::chrono::high_resolution_clock::now();
    double wall_sec = std::chrono::duration<double>(wall_end - wall_start).count();

    std::sort(latencies_ns.begin(), latencies_ns.end());
    std::sort(latencies_cyc.begin(), latencies_cyc.end());

    double avg_ns = static_cast<double>(
        std::accumulate(latencies_ns.begin(), latencies_ns.end(), uint64_t(0))) /
        static_cast<double>(n);
    double avg_cyc = static_cast<double>(
        std::accumulate(latencies_cyc.begin(), latencies_cyc.end(), uint64_t(0))) /
        static_cast<double>(n);

    return {
        "cancel_order", n, wall_sec,
        percentile(latencies_ns, 50), percentile(latencies_ns, 95),
        percentile(latencies_ns, 99), percentile(latencies_ns, 99.9),
        avg_ns,
        percentile(latencies_cyc, 50), percentile(latencies_cyc, 95),
        percentile(latencies_cyc, 99), percentile(latencies_cyc, 99.9),
        avg_cyc
    };
}

static BenchResult bench_match_single(size_t n) {
    MemoryPool pool(n * 2 + 1000);
    MatchingEngine engine(pool);

    std::mt19937_64 rng(99999);
    std::uniform_int_distribution<uint32_t> qty_dist(100, 100);

    for (size_t i = 0; i < n; ++i) {
        Order* o = pool.pool_alloc();
        o->order_id = i + 1;
        o->timestamp = now_ns();
        o->side = OrderSide::ASK;
        o->price = 100.00;
        o->quantity = 100;
        o->remaining_qty = 100;
        o->type = OrderType::LIMIT;
        o->status = OrderStatus::OPEN;
        o->set_symbol("AAPL");
        engine.process_order(o);
    }

    std::vector<uint64_t> latencies_ns(n);
    std::vector<uint64_t> latencies_cyc(n);

    auto wall_start = std::chrono::high_resolution_clock::now();

    for (size_t i = 0; i < n; ++i) {
        Order* o = pool.pool_alloc();
        o->order_id = n + i + 1;
        o->timestamp = now_ns();
        o->side = OrderSide::BID;
        o->price = 100.00;
        o->quantity = 100;
        o->remaining_qty = 100;
        o->type = OrderType::LIMIT;
        o->status = OrderStatus::OPEN;
        o->set_symbol("AAPL");

        uint64_t c0 = rdtsc();
        auto t0 = std::chrono::high_resolution_clock::now();

        engine.process_order(o);

        auto t1 = std::chrono::high_resolution_clock::now();
        uint64_t c1 = rdtsc();

        latencies_ns[i] = static_cast<uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count());
        latencies_cyc[i] = c1 - c0;
    }

    auto wall_end = std::chrono::high_resolution_clock::now();
    double wall_sec = std::chrono::duration<double>(wall_end - wall_start).count();

    std::sort(latencies_ns.begin(), latencies_ns.end());
    std::sort(latencies_cyc.begin(), latencies_cyc.end());

    double avg_ns = static_cast<double>(
        std::accumulate(latencies_ns.begin(), latencies_ns.end(), uint64_t(0))) /
        static_cast<double>(n);
    double avg_cyc = static_cast<double>(
        std::accumulate(latencies_cyc.begin(), latencies_cyc.end(), uint64_t(0))) /
        static_cast<double>(n);

    return {
        "match (1 fill)", n, wall_sec,
        percentile(latencies_ns, 50), percentile(latencies_ns, 95),
        percentile(latencies_ns, 99), percentile(latencies_ns, 99.9),
        avg_ns,
        percentile(latencies_cyc, 50), percentile(latencies_cyc, 95),
        percentile(latencies_cyc, 99), percentile(latencies_cyc, 99.9),
        avg_cyc
    };
}

static BenchResult bench_throughput(size_t n) {
    MemoryPool pool(n + 1000);
    MatchingEngine engine(pool);

    std::mt19937_64 rng(77777);
    std::uniform_real_distribution<double> price_dist(99.0, 101.0);
    std::uniform_int_distribution<uint32_t> qty_dist(1, 200);
    std::uniform_int_distribution<int> side_dist(0, 1);

    std::vector<uint64_t> latencies_ns(n);
    std::vector<uint64_t> latencies_cyc(n);

    auto wall_start = std::chrono::high_resolution_clock::now();

    for (size_t i = 0; i < n; ++i) {
        Order* o = pool.pool_alloc();
        o->order_id = i + 1;
        o->timestamp = now_ns();
        o->side = side_dist(rng) == 0 ? OrderSide::BID : OrderSide::ASK;
        o->price = std::round(price_dist(rng) * 100.0) / 100.0;
        o->quantity = qty_dist(rng);
        o->remaining_qty = o->quantity;
        o->type = OrderType::LIMIT;
        o->status = OrderStatus::OPEN;
        o->set_symbol("AAPL");

        uint64_t c0 = rdtsc();
        auto t0 = std::chrono::high_resolution_clock::now();

        engine.process_order(o);

        auto t1 = std::chrono::high_resolution_clock::now();
        uint64_t c1 = rdtsc();

        latencies_ns[i] = static_cast<uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count());
        latencies_cyc[i] = c1 - c0;
    }

    auto wall_end = std::chrono::high_resolution_clock::now();
    double wall_sec = std::chrono::duration<double>(wall_end - wall_start).count();

    std::sort(latencies_ns.begin(), latencies_ns.end());
    std::sort(latencies_cyc.begin(), latencies_cyc.end());

    double avg_ns = static_cast<double>(
        std::accumulate(latencies_ns.begin(), latencies_ns.end(), uint64_t(0))) /
        static_cast<double>(n);
    double avg_cyc = static_cast<double>(
        std::accumulate(latencies_cyc.begin(), latencies_cyc.end(), uint64_t(0))) /
        static_cast<double>(n);

    return {
        "throughput (mixed)", n, wall_sec,
        percentile(latencies_ns, 50), percentile(latencies_ns, 95),
        percentile(latencies_ns, 99), percentile(latencies_ns, 99.9),
        avg_ns,
        percentile(latencies_cyc, 50), percentile(latencies_cyc, 95),
        percentile(latencies_cyc, 99), percentile(latencies_cyc, 99.9),
        avg_cyc
    };
}


int main() {
    std::printf("\n=======================================================\n");
    std::printf("  LOB Microbenchmarks\n");
    std::printf("=======================================================\n");
    std::printf("  sizeof(Order):      %zu bytes\n", sizeof(Order));
    std::printf("  alignof(Order):     %zu bytes\n", alignof(Order));
    std::printf("  sizeof(PriceLevel): %zu bytes\n", sizeof(PriceLevel));
    std::printf("  sizeof(Trade):      %zu bytes\n", sizeof(Trade));
#if HAS_RDTSC
    std::printf("  rdtsc:              AVAILABLE\n");
#else
    std::printf("  rdtsc:              NOT AVAILABLE\n");
#endif

    constexpr size_t N = 500'000;

    auto r1 = bench_add_order(N);
    print_result(r1);

    auto r2 = bench_cancel_order(N);
    print_result(r2);

    auto r3 = bench_match_single(N);
    print_result(r3);

    auto r4 = bench_throughput(1'000'000);
    print_result(r4);

    std::printf("\n=======================================================\n");
    std::printf("  SUMMARY\n");
    std::printf("=======================================================\n");
    std::printf("  add_order:    avg %.0f ns\n", r1.avg_ns);
    std::printf("  cancel_order: avg %.0f ns\n", r2.avg_ns);
    std::printf("  match(1):     avg %.0f ns\n", r3.avg_ns);
    std::printf("  throughput:   %.0f ops/sec\n",
                static_cast<double>(r4.ops) / r4.total_sec);
    std::printf("=======================================================\n");

    return 0;
}
