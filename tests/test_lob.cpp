#include "../src/MatchingEngine.hpp"
#include "../src/MemoryPool.hpp"
#include "../src/Order.hpp"

#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <cstring>
#include <vector>
#include <string>
#include <functional>
#include <chrono>
#include <stdexcept>

static int g_tests_run = 0;
static int g_tests_passed = 0;
static int g_tests_failed = 0;
static std::vector<std::string> g_failures;

#define TEST_CASE(name)                                                     \
    static void test_##name();                                              \
    struct TestReg_##name {                                                  \
        TestReg_##name() { g_test_registry().push_back({#name, test_##name}); } \
    };                                                                      \
    static TestReg_##name g_reg_##name;                                     \
    static void test_##name()

#define REQUIRE(expr)                                                       \
    do {                                                                     \
        if (!(expr)) {                                                       \
            char buf[512];                                                   \
            std::snprintf(buf, sizeof(buf),                                  \
                "  FAIL: %s:%d: %s", __FILE__, __LINE__, #expr);            \
            throw std::runtime_error(buf);                                   \
        }                                                                    \
    } while(0)

#define REQUIRE_NEAR(a, b, eps)                                             \
    do {                                                                     \
        if (std::fabs((a) - (b)) > (eps)) {                                 \
            char buf[512];                                                   \
            std::snprintf(buf, sizeof(buf),                                  \
                "  FAIL: %s:%d: |%f - %f| > %f", __FILE__, __LINE__,       \
                (double)(a), (double)(b), (double)(eps));                    \
            throw std::runtime_error(buf);                                   \
        }                                                                    \
    } while(0)

struct TestEntry {
    std::string name;
    std::function<void()> fn;
};

static std::vector<TestEntry>& g_test_registry() {
    static std::vector<TestEntry> reg;
    return reg;
}


static uint64_t g_next_id = 1;

static uint64_t now_ns() {
    using clock = std::chrono::high_resolution_clock;
    return static_cast<uint64_t>(
        std::chrono::duration_cast<std::chrono::nanoseconds>(
            clock::now().time_since_epoch()).count());
}

static Order* make_limit(MemoryPool& pool, OrderSide side, double price,
                          uint32_t qty, const char* sym = "TEST") {
    Order* o = pool.pool_alloc();
    o->order_id = g_next_id++;
    o->timestamp = now_ns();
    o->price = price;
    o->quantity = qty;
    o->remaining_qty = qty;
    o->side = side;
    o->type = OrderType::LIMIT;
    o->status = OrderStatus::OPEN;
    o->set_symbol(sym);
    return o;
}

static Order* make_market(MemoryPool& pool, OrderSide side, uint32_t qty,
                           const char* sym = "TEST") {
    Order* o = pool.pool_alloc();
    o->order_id = g_next_id++;
    o->timestamp = now_ns();
    o->price = 0.0;
    o->quantity = qty;
    o->remaining_qty = qty;
    o->side = side;
    o->type = OrderType::MARKET;
    o->status = OrderStatus::OPEN;
    o->set_symbol(sym);
    return o;
}


TEST_CASE(best_bid_ask) {
    MemoryPool pool(1000);
    MatchingEngine engine(pool);

    auto* bid = make_limit(pool, OrderSide::BID, 100.00, 100);
    engine.process_order(bid);

    auto* ask = make_limit(pool, OrderSide::ASK, 101.00, 100);
    engine.process_order(ask);

    REQUIRE_NEAR(engine.book().best_bid(), 100.00, 0.001);
    REQUIRE_NEAR(engine.book().best_ask(), 101.00, 0.001);

    auto* bid2 = make_limit(pool, OrderSide::BID, 100.50, 50);
    engine.process_order(bid2);
    REQUIRE_NEAR(engine.book().best_bid(), 100.50, 0.001);

    auto* ask2 = make_limit(pool, OrderSide::ASK, 100.80, 50);
    engine.process_order(ask2);
    REQUIRE_NEAR(engine.book().best_ask(), 100.80, 0.001);
}


TEST_CASE(exact_full_fill) {
    MemoryPool pool(1000);
    MatchingEngine engine(pool);

    auto* ask = make_limit(pool, OrderSide::ASK, 100.00, 100);
    engine.process_order(ask);

    auto* bid = make_limit(pool, OrderSide::BID, 100.00, 100);
    auto trades = engine.process_order(bid);

    REQUIRE(trades.size() == 1);
    REQUIRE(trades[0].quantity == 100);
    REQUIRE_NEAR(trades[0].price, 100.00, 0.001);

    REQUIRE(engine.book().empty());
}

TEST_CASE(partial_fill_remainder_rests) {
    MemoryPool pool(1000);
    MatchingEngine engine(pool);

    auto* ask = make_limit(pool, OrderSide::ASK, 100.00, 50);
    engine.process_order(ask);

    auto* bid = make_limit(pool, OrderSide::BID, 100.00, 100);
    auto trades = engine.process_order(bid);

    REQUIRE(trades[0].quantity == 50);

    REQUIRE(engine.book().order_count() == 1);
    REQUIRE_NEAR(engine.book().best_bid(), 100.00, 0.001);
}


TEST_CASE(market_order_sweeps_levels) {
    MemoryPool pool(1000);
    MatchingEngine engine(pool);

    engine.process_order(make_limit(pool, OrderSide::ASK, 100.00, 100));
    engine.process_order(make_limit(pool, OrderSide::ASK, 100.50, 100));
    engine.process_order(make_limit(pool, OrderSide::ASK, 101.00, 100));

    auto* mkt = make_market(pool, OrderSide::BID, 250);
    auto trades = engine.process_order(mkt);

    REQUIRE(trades.size() == 3);
    REQUIRE(trades[0].quantity == 100);
    REQUIRE_NEAR(trades[0].price, 100.00, 0.001);
    REQUIRE(trades[1].quantity == 100);
    REQUIRE_NEAR(trades[1].price, 100.50, 0.001);
    REQUIRE(trades[2].quantity == 50);
    REQUIRE_NEAR(trades[2].price, 101.00, 0.001);

    REQUIRE(engine.book().order_count() == 1);
    REQUIRE_NEAR(engine.book().best_ask(), 101.00, 0.001);
}

TEST_CASE(cancel_order) {
    MemoryPool pool(1000);
    MatchingEngine engine(pool);

    auto* bid = make_limit(pool, OrderSide::BID, 100.00, 100);
    uint64_t bid_id = bid->order_id;
    engine.process_order(bid);

    REQUIRE(engine.book().order_count() == 1);

    bool cancelled = engine.cancel_order(bid_id);
    REQUIRE(cancelled);
    REQUIRE(engine.book().order_count() == 0);

    bool cancelled2 = engine.cancel_order(bid_id);
    REQUIRE(!cancelled2);
}


TEST_CASE(modify_quantity) {
    MemoryPool pool(1000);
    MatchingEngine engine(pool);

    auto* bid = make_limit(pool, OrderSide::BID, 100.00, 200);
    uint64_t bid_id = bid->order_id;
    engine.process_order(bid);

    auto depth = engine.book().get_depth(1);
    REQUIRE(depth[0].total_quantity == 200);

    bool modified = engine.modify_order(bid_id, 100);
    REQUIRE(modified);

    depth = engine.book().get_depth(1);
    REQUIRE(depth[0].total_quantity == 100);

    bool mod_up = engine.modify_order(bid_id, 300);
    REQUIRE(!mod_up);

    bool mod_zero = engine.modify_order(bid_id, 0);
    REQUIRE(mod_zero);
    REQUIRE(engine.book().empty());
}


TEST_CASE(fifo_priority) {
    MemoryPool pool(1000);
    MatchingEngine engine(pool);

    auto* ask1 = make_limit(pool, OrderSide::ASK, 100.00, 50);
    uint64_t id1 = ask1->order_id;
    engine.process_order(ask1);

    auto* ask2 = make_limit(pool, OrderSide::ASK, 100.00, 50);
    uint64_t id2 = ask2->order_id;
    engine.process_order(ask2);

    auto* ask3 = make_limit(pool, OrderSide::ASK, 100.00, 50);
    uint64_t id3 = ask3->order_id;
    engine.process_order(ask3);

    auto* bid = make_limit(pool, OrderSide::BID, 100.00, 75);
    auto trades = engine.process_order(bid);

    REQUIRE(trades.size() == 2);
    REQUIRE(trades[0].maker_id == id1);
    REQUIRE(trades[0].quantity == 50);
    REQUIRE(trades[1].maker_id == id2);
    REQUIRE(trades[1].quantity == 25);

    REQUIRE(engine.book().order_count() == 2);
}


TEST_CASE(empty_book_market_order) {
    MemoryPool pool(1000);
    MatchingEngine engine(pool);

    auto* mkt = make_market(pool, OrderSide::BID, 100);
    auto trades = engine.process_order(mkt);

    REQUIRE(trades.empty());
    REQUIRE(engine.book().empty());
}


TEST_CASE(spread_calculation) {
    MemoryPool pool(1000);
    MatchingEngine engine(pool);

    auto* bid = make_limit(pool, OrderSide::BID, 99.50, 100);
    engine.process_order(bid);

    auto* ask = make_limit(pool, OrderSide::ASK, 100.50, 100);
    engine.process_order(ask);

    REQUIRE_NEAR(engine.book().spread(), 1.00, 0.001);

    auto* ask2 = make_limit(pool, OrderSide::ASK, 100.00, 50);
    engine.process_order(ask2);

    REQUIRE_NEAR(engine.book().spread(), 0.50, 0.001);
}


TEST_CASE(depth_snapshot) {
    MemoryPool pool(1000);
    MatchingEngine engine(pool);

    engine.process_order(make_limit(pool, OrderSide::BID, 100.00, 100));
    engine.process_order(make_limit(pool, OrderSide::BID, 100.00, 50));
    engine.process_order(make_limit(pool, OrderSide::BID, 99.50, 200));
    engine.process_order(make_limit(pool, OrderSide::BID, 99.00, 300));

    engine.process_order(make_limit(pool, OrderSide::ASK, 101.00, 150));
    engine.process_order(make_limit(pool, OrderSide::ASK, 101.50, 250));

    auto depth = engine.book().get_depth(3);

    REQUIRE_NEAR(depth[0].price, 100.00, 0.001);
    REQUIRE(depth[0].total_quantity == 150);
    REQUIRE(depth[0].order_count == 2);

    REQUIRE_NEAR(depth[1].price, 99.50, 0.001);
    REQUIRE(depth[1].total_quantity == 200);
    REQUIRE(depth[1].order_count == 1);

    REQUIRE_NEAR(depth[2].price, 99.00, 0.001);
    REQUIRE(depth[2].total_quantity == 300);
    REQUIRE(depth[2].order_count == 1);

    REQUIRE_NEAR(depth[3].price, 101.00, 0.001);
    REQUIRE(depth[3].total_quantity == 150);
    REQUIRE(depth[3].order_count == 1);

    REQUIRE_NEAR(depth[4].price, 101.50, 0.001);
    REQUIRE(depth[4].total_quantity == 250);
    REQUIRE(depth[4].order_count == 1);

    REQUIRE_NEAR(depth[5].price, 0.0, 0.001);
    REQUIRE(depth[5].total_quantity == 0);
}


TEST_CASE(memory_pool) {
    MemoryPool pool(100);

    REQUIRE(pool.capacity() == 100);
    REQUIRE(pool.allocated() == 0);
    REQUIRE(pool.available() == 100);

    Order* o1 = pool.pool_alloc();
    REQUIRE(o1 != nullptr);
    REQUIRE(pool.allocated() == 1);
    REQUIRE(pool.owns(o1));

    pool.pool_free(o1);
    REQUIRE(pool.allocated() == 0);

    std::vector<Order*> all;
    for (int i = 0; i < 100; ++i) {
        Order* o = pool.pool_alloc();
        REQUIRE(o != nullptr);
        all.push_back(o);
    }
    REQUIRE(pool.available() == 0);

    Order* fallback = pool.pool_alloc();
    REQUIRE(fallback != nullptr);
    REQUIRE(!pool.owns(fallback));

    pool.pool_free(fallback);

    for (auto* o : all) pool.pool_free(o);
    REQUIRE(pool.available() == 100);
}

TEST_CASE(price_improvement) {
    MemoryPool pool(1000);
    MatchingEngine engine(pool);

    engine.process_order(make_limit(pool, OrderSide::ASK, 100.00, 100));

    auto* bid = make_limit(pool, OrderSide::BID, 101.00, 100);
    auto trades = engine.process_order(bid);

    REQUIRE(trades.size() == 1);
    REQUIRE_NEAR(trades[0].price, 100.00, 0.001);
}

TEST_CASE(multiple_partial_fills) {
    MemoryPool pool(1000);
    MatchingEngine engine(pool);

    for (int i = 0; i < 5; ++i) {
        engine.process_order(make_limit(pool, OrderSide::ASK, 100.00, 20));
    }

    auto* bid = make_limit(pool, OrderSide::BID, 100.00, 50);
    auto trades = engine.process_order(bid);

    REQUIRE(trades.size() == 3);
    REQUIRE(trades[0].quantity == 20);
    REQUIRE(trades[1].quantity == 20);
    REQUIRE(trades[2].quantity == 10);

    REQUIRE(engine.book().order_count() == 3);
}

int main() {
    std::printf("=======================================================\n");
    std::printf("  LOB Unit Tests\n");
    std::printf("=======================================================\n\n");

    for (auto& test : g_test_registry()) {
        g_tests_run++;
        g_next_id = 1;

        try {
            test.fn();
            g_tests_passed++;
            std::printf("  [PASS] %s\n", test.name.c_str());
        } catch (const std::exception& e) {
            g_tests_failed++;
            g_failures.push_back(test.name + ": " + e.what());
            std::printf("  [FAIL] %s\n", test.name.c_str());
            std::printf("         %s\n", e.what());
        }
    }

    std::printf("\n=======================================================\n");
    std::printf("  Results: %d passed, %d failed, %d total\n",
                g_tests_passed, g_tests_failed, g_tests_run);
    std::printf("=======================================================\n");

    if (!g_failures.empty()) {
        std::printf("\n  Failed tests:\n");
        for (const auto& f : g_failures) {
            std::printf("    - %s\n", f.c_str());
        }
    }

    return g_tests_failed > 0 ? 1 : 0;
}
