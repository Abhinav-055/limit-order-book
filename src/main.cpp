#include "MatchingEngine.hpp"
#include "MemoryPool.hpp"
#include "Order.hpp"

#include <cstdio>
#include <cstdint>
#include <chrono>
#include <random>
#include <vector>
#include <algorithm>
#include <numeric>


static uint64_t now_ns() {
    using clock = std::chrono::high_resolution_clock;
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(
            clock::now().time_since_epoch()).count());
}

static Order* make_limit_order(MemoryPool& pool, uint64_t id,
                                OrderSide side, double price, uint32_t qty,
                                const char* symbol = "AAPL") {
    Order* o = pool.pool_alloc();
    o->order_id = id;
    o->timestamp = now_ns();
    o->price = price;
    o->quantity = qty;
    o->remaining_qty = qty;
    o->side = side;
    o->type = OrderType::LIMIT;
    o->status = OrderStatus::OPEN;
    o->set_symbol(symbol);
    return o;
}

static Order* make_market_order(MemoryPool& pool, uint64_t id,
                                 OrderSide side, uint32_t qty,
                                 const char* symbol = "AAPL") {
    Order* o = pool.pool_alloc();
    o->order_id = id;
    o->timestamp = now_ns();
    o->price = 0.0;
    o->quantity = qty;
    o->remaining_qty = qty;
    o->side = side;
    o->type = OrderType::MARKET;
    o->status = OrderStatus::OPEN;
    o->set_symbol(symbol);
    return o;
}

static void print_trades(const std::vector<Trade>& trades) {
    if (trades.empty()) {
        std::printf("  (no trades)\n");
        return;
    }
    std::printf("  %-10s %-10s %-10s %12s %10s\n",
                "TRADE_ID", "MAKER_ID", "TAKER_ID", "PRICE", "QTY");
    std::printf("  ------------------------------------------------------\n");
    for (const auto& t : trades) {
        std::printf("  %-10lu %-10lu %-10lu %12.2f %10u\n",
                    static_cast<unsigned long>(t.trade_id),
                    static_cast<unsigned long>(t.maker_id),
                    static_cast<unsigned long>(t.taker_id),
                    t.price, t.quantity);
    }
}


int main() {
    std::printf("=======================================================\n");
    std::printf("  Limit Order Book + Matching Engine Demo\n");
    std::printf("=======================================================\n\n");

    MemoryPool pool(2'000'000);
    MatchingEngine engine(pool);

    std::printf("[1] Adding 10 BID limit orders...\n");

    uint64_t oid = 1;
    for (int i = 0; i < 10; ++i) {
        double price = 100.00 + i * 0.10;
        Order* o = make_limit_order(pool, oid++, OrderSide::BID, price, 100);
        engine.process_order(o);
    }

    std::printf("[2] Adding 10 ASK limit orders...\n");

    for (int i = 0; i < 10; ++i) {
        double price = 101.00 + i * 0.10;
        Order* o = make_limit_order(pool, oid++, OrderSide::ASK, price, 100);
        engine.process_order(o);
    }

    std::printf("[3] Current book depth:\n");
    engine.book().print_depth(5);

    std::printf("[4] Submitting BID market order for 250 shares (sweeps 3 levels)...\n");

    Order* market = make_market_order(pool, oid++, OrderSide::BID, 250);
    auto trades = engine.process_order(market);

    std::printf("\n[5] Trades generated:\n");
    print_trades(trades);

    std::printf("\n[6] Cancelling orders 1, 2, 3 and modifying orders 4 (qty->50), 5 (qty->25)...\n");

    bool c1 = engine.cancel_order(1);
    bool c2 = engine.cancel_order(2);
    bool c3 = engine.cancel_order(3);
    std::printf("  Cancel order 1: %s\n", c1 ? "OK" : "NOT FOUND");
    std::printf("  Cancel order 2: %s\n", c2 ? "OK" : "NOT FOUND");
    std::printf("  Cancel order 3: %s\n", c3 ? "OK" : "NOT FOUND");

    bool m1 = engine.modify_order(4, 50);
    bool m2 = engine.modify_order(5, 25);
    std::printf("  Modify order 4 -> qty 50: %s\n", m1 ? "OK" : "FAILED");
    std::printf("  Modify order 5 -> qty 25: %s\n", m2 ? "OK" : "FAILED");

    std::printf("\n[7] Updated book depth:\n");
    engine.book().print_depth(5);

    std::printf("[8] Running 1,000,000 random order insertions...\n\n");

    constexpr int NUM_OPS = 1'000'000;
    std::mt19937_64 rng(42);
    std::uniform_real_distribution<double> price_dist(90.0, 110.0);
    std::uniform_int_distribution<uint32_t> qty_dist(1, 1000);
    std::uniform_int_distribution<int> side_dist(0, 1);

    MemoryPool perf_pool(1'500'000);
    MatchingEngine perf_engine(perf_pool);

    std::vector<uint64_t> latencies;
    latencies.reserve(NUM_OPS);

    auto wall_start = std::chrono::high_resolution_clock::now();

    for (int i = 0; i < NUM_OPS; ++i) {
        Order* o = perf_pool.pool_alloc();
        o->order_id = static_cast<uint64_t>(i + 1);
        o->timestamp = now_ns();
        o->price = std::round(price_dist(rng) * 100.0) / 100.0;
        o->quantity = qty_dist(rng);
        o->remaining_qty = o->quantity;
        o->side = side_dist(rng) == 0 ? OrderSide::BID : OrderSide::ASK;
        o->type = OrderType::LIMIT;
        o->status = OrderStatus::OPEN;
        o->set_symbol("AAPL");

        auto t0 = std::chrono::high_resolution_clock::now();
        perf_engine.process_order(o);
        auto t1 = std::chrono::high_resolution_clock::now();

        uint64_t ns = static_cast<uint64_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count());
        latencies.push_back(ns);
    }

    auto wall_end = std::chrono::high_resolution_clock::now();
    double wall_sec = std::chrono::duration<double>(wall_end - wall_start).count();


    std::sort(latencies.begin(), latencies.end());

    double avg_ns = static_cast<double>(
        std::accumulate(latencies.begin(), latencies.end(), uint64_t(0))) /
        static_cast<double>(NUM_OPS);

    auto pctl = [&](double p) -> uint64_t {
        size_t idx = static_cast<size_t>(p / 100.0 * static_cast<double>(latencies.size()));
        if (idx >= latencies.size()) idx = latencies.size() - 1;
        return latencies[idx];
    };

    std::printf("=======================================================\n");
    std::printf("  PERFORMANCE REPORT (%d operations)\n", NUM_OPS);
    std::printf("=======================================================\n");
    std::printf("  Wall time:         %.3f seconds\n", wall_sec);
    std::printf("  Throughput:        %.0f orders/sec\n",
                static_cast<double>(NUM_OPS) / wall_sec);
    std::printf("  Avg latency:       %.0f ns\n", avg_ns);
    std::printf("  p50 latency:       %lu ns\n", static_cast<unsigned long>(pctl(50)));
    std::printf("  p95 latency:       %lu ns\n", static_cast<unsigned long>(pctl(95)));
    std::printf("  p99 latency:       %lu ns\n", static_cast<unsigned long>(pctl(99)));
    std::printf("  p99.9 latency:     %lu ns\n", static_cast<unsigned long>(pctl(99.9)));
    std::printf("  Trades generated:  %lu\n",
                static_cast<unsigned long>(perf_engine.trade_count()));
    std::printf("  Orders in book:    %zu\n", perf_engine.book().order_count());
    std::printf("  Pool allocated:    %zu / %zu\n",
                perf_pool.allocated(), perf_pool.capacity());
    std::printf("=======================================================\n");

    return 0;
}
