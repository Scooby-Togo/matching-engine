#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../order_book.h"

static int tests_run = 0;
#define CHECK(cond) do { tests_run++; if (!(cond)) { \
    fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); exit(1); } } while (0)

/* ---------- 単体テスト ---------- */

static void test_no_cross_rests_on_book(void) {
    OrderBook *b = order_book_create();
    MatchResult r = order_book_add_limit_order(b, SIDE_BUY, 100, 10, 1);
    CHECK(r.trade_count == 0 && r.rested_qty == 10 && r.order_id == 1);
    match_result_destroy(&r);
    r = order_book_add_limit_order(b, SIDE_SELL, 105, 5, 2);
    CHECK(r.trade_count == 0);
    match_result_destroy(&r);

    int64_t p; uint32_t q;
    CHECK(order_book_best_bid(b, &p, &q) == 1 && p == 100 && q == 10);
    CHECK(order_book_best_ask(b, &p, &q) == 1 && p == 105 && q == 5);
    order_book_destroy(b);
}

static void test_empty_book_best(void) {
    OrderBook *b = order_book_create();
    int64_t p; uint32_t q;
    CHECK(order_book_best_bid(b, &p, &q) == 0);
    CHECK(order_book_best_ask(b, &p, &q) == 0);
    order_book_destroy(b);
}

static void test_price_priority_and_trade_price(void) {
    OrderBook *b = order_book_create();
    MatchResult r;
    r = order_book_add_limit_order(b, SIDE_SELL, 102, 10, 1); match_result_destroy(&r); /* id1 */
    r = order_book_add_limit_order(b, SIDE_SELL, 101, 10, 2); match_result_destroy(&r); /* id2 */
    r = order_book_add_limit_order(b, SIDE_SELL, 103, 10, 3); match_result_destroy(&r); /* id3 */

    /* 買い 102 x 15: 安い順に 101 (10), 102 (5)。約定価格は板側(resting)の価格 */
    r = order_book_add_limit_order(b, SIDE_BUY, 102, 15, 9);
    CHECK(r.trade_count == 2);
    CHECK(r.trades[0].price == 101 && r.trades[0].quantity == 10 && r.trades[0].resting_order_id == 2);
    CHECK(r.trades[1].price == 102 && r.trades[1].quantity == 5 && r.trades[1].resting_order_id == 1);
    CHECK(r.rested_qty == 0);
    match_result_destroy(&r);

    int64_t p; uint32_t q;
    CHECK(order_book_best_ask(b, &p, &q) == 1 && p == 102 && q == 5); /* 部分約定で残り5 */
    order_book_destroy(b);
}

static void test_fifo_within_level(void) {
    OrderBook *b = order_book_create();
    MatchResult r;
    r = order_book_add_limit_order(b, SIDE_SELL, 100, 5, 1); match_result_destroy(&r); /* id1 */
    r = order_book_add_limit_order(b, SIDE_SELL, 100, 5, 2); match_result_destroy(&r); /* id2 */
    r = order_book_add_limit_order(b, SIDE_SELL, 100, 5, 3); match_result_destroy(&r); /* id3 */

    r = order_book_add_limit_order(b, SIDE_BUY, 100, 12, 9);
    CHECK(r.trade_count == 3);
    CHECK(r.trades[0].resting_order_id == 1 && r.trades[0].quantity == 5);
    CHECK(r.trades[1].resting_order_id == 2 && r.trades[1].quantity == 5);
    CHECK(r.trades[2].resting_order_id == 3 && r.trades[2].quantity == 2);
    match_result_destroy(&r);
    order_book_destroy(b);
}

static void test_partial_fill_rests_remainder(void) {
    OrderBook *b = order_book_create();
    MatchResult r;
    r = order_book_add_limit_order(b, SIDE_SELL, 100, 4, 1); match_result_destroy(&r);
    r = order_book_add_limit_order(b, SIDE_BUY, 101, 10, 2);
    CHECK(r.trade_count == 1 && r.trades[0].quantity == 4 && r.trades[0].price == 100);
    CHECK(r.rested_qty == 6);
    match_result_destroy(&r);

    int64_t p; uint32_t q;
    CHECK(order_book_best_bid(b, &p, &q) == 1 && p == 101 && q == 6);
    CHECK(order_book_best_ask(b, &p, &q) == 0);
    order_book_destroy(b);
}

static void test_market_order(void) {
    OrderBook *b = order_book_create();
    MatchResult r;
    r = order_book_add_limit_order(b, SIDE_SELL, 100, 5, 1); match_result_destroy(&r);
    r = order_book_add_limit_order(b, SIDE_SELL, 110, 5, 2); match_result_destroy(&r);

    r = order_book_add_market_order(b, SIDE_BUY, 8, 9); /* 価格を問わず食う */
    CHECK(r.trade_count == 2);
    CHECK(r.trades[0].price == 100 && r.trades[0].quantity == 5);
    CHECK(r.trades[1].price == 110 && r.trades[1].quantity == 3);
    match_result_destroy(&r);

    /* 板に足りない分は破棄され、板には載らない */
    r = order_book_add_market_order(b, SIDE_BUY, 100, 9);
    CHECK(r.trade_count == 1 && r.trades[0].quantity == 2 && r.rested_qty == 0);
    match_result_destroy(&r);
    int64_t p; uint32_t q;
    CHECK(order_book_best_bid(b, &p, &q) == 0);
    CHECK(order_book_best_ask(b, &p, &q) == 0);
    order_book_destroy(b);
}

static void test_cancel(void) {
    OrderBook *b = order_book_create();
    MatchResult r;
    r = order_book_add_limit_order(b, SIDE_BUY, 100, 5, 1); match_result_destroy(&r); /* id1 */
    r = order_book_add_limit_order(b, SIDE_BUY, 100, 7, 2); match_result_destroy(&r); /* id2 */
    r = order_book_add_limit_order(b, SIDE_BUY, 99, 3, 3);  match_result_destroy(&r); /* id3 */

    CHECK(order_book_cancel_order(b, 999) == -1);       /* 存在しない */
    CHECK(order_book_cancel_order(b, 1) == 0);
    CHECK(order_book_cancel_order(b, 1) == -1);         /* 二重取消 */

    int64_t p; uint32_t q;
    CHECK(order_book_best_bid(b, &p, &q) == 1 && p == 100 && q == 7);

    CHECK(order_book_cancel_order(b, 2) == 0);          /* レベルごと消える */
    CHECK(order_book_best_bid(b, &p, &q) == 1 && p == 99 && q == 3);

    /* 取消済みの注文には約定しない */
    r = order_book_add_limit_order(b, SIDE_SELL, 100, 5, 9);
    CHECK(r.trade_count == 0 && r.rested_qty == 5);
    match_result_destroy(&r);
    order_book_destroy(b);
}

static void test_cancel_after_full_fill_is_not_found(void) {
    OrderBook *b = order_book_create();
    MatchResult r;
    r = order_book_add_limit_order(b, SIDE_SELL, 100, 5, 1); match_result_destroy(&r); /* id1 */
    r = order_book_add_limit_order(b, SIDE_BUY, 100, 5, 2);  match_result_destroy(&r);
    CHECK(order_book_cancel_order(b, 1) == -1);
    order_book_destroy(b);
}

static void test_modify_quantity(void) {
    OrderBook *b = order_book_create();
    MatchResult r;
    r = order_book_add_limit_order(b, SIDE_SELL, 100, 10, 1); match_result_destroy(&r); /* id1 */
    r = order_book_add_limit_order(b, SIDE_SELL, 100, 10, 2); match_result_destroy(&r); /* id2 */

    /* 減少: id1 は先頭のまま */
    CHECK(order_book_modify_quantity(b, 1, 4) == 0);
    r = order_book_add_limit_order(b, SIDE_BUY, 100, 5, 9);
    CHECK(r.trade_count == 2);
    CHECK(r.trades[0].resting_order_id == 1 && r.trades[0].quantity == 4);
    CHECK(r.trades[1].resting_order_id == 2 && r.trades[1].quantity == 1);
    match_result_destroy(&r);
    order_book_destroy(b);

    /* 増加: 最後尾に並び直し */
    b = order_book_create();
    r = order_book_add_limit_order(b, SIDE_SELL, 100, 5, 1); match_result_destroy(&r); /* id1 */
    r = order_book_add_limit_order(b, SIDE_SELL, 100, 5, 2); match_result_destroy(&r); /* id2 */
    CHECK(order_book_modify_quantity(b, 1, 8) == 0);
    r = order_book_add_limit_order(b, SIDE_BUY, 100, 5, 9);
    CHECK(r.trade_count == 1 && r.trades[0].resting_order_id == 2);
    match_result_destroy(&r);

    CHECK(order_book_modify_quantity(b, 12345, 1) == -1);
    CHECK(order_book_modify_quantity(b, 1, 0) == 0); /* 0 は取消 */
    CHECK(order_book_cancel_order(b, 1) == -1);
    order_book_destroy(b);
}

/* ---------- ハッシュマップ: 削除(tombstone)とリサイズ ---------- */

static void test_order_map_tombstone_and_resize(void) {
    OrderMap *m = order_map_create(16);
    enum { N = 5000 };
    static Order orders[N];

    for (int i = 0; i < N; i++) order_map_put(m, (uint64_t)i * 16, &orders[i]); /* 衝突しやすいキー */
    for (int i = 0; i < N; i++) CHECK(order_map_get(m, (uint64_t)i * 16) == &orders[i]);

    for (int i = 0; i < N; i += 2) order_map_remove(m, (uint64_t)i * 16); /* 偶数番を削除 */
    for (int i = 0; i < N; i++) {
        Order *got = order_map_get(m, (uint64_t)i * 16);
        CHECK(i % 2 == 0 ? got == NULL : got == &orders[i]); /* 連鎖が切れていないこと */
    }

    for (int i = 0; i < N; i += 2) order_map_put(m, (uint64_t)i * 16, &orders[i]); /* 再挿入 */
    for (int i = 0; i < N; i++) CHECK(order_map_get(m, (uint64_t)i * 16) == &orders[i]);
    CHECK(m->size == N);

    Order other;
    order_map_put(m, 16, &other); /* 上書き */
    CHECK(order_map_get(m, 16) == &other && m->size == N);
    order_map_destroy(m);
}

/* ---------- ランダム比較テスト ----------
 * 単純だが明らかに正しい「配列を毎回全探索する板」(reference) と
 * 本物の実装に同じ注文列を流し、約定が完全に一致することを確認する。 */

typedef struct { uint64_t id; Side side; int64_t price; uint32_t rem; uint64_t seq; int alive; } RefOrder;
typedef struct { int64_t price; uint32_t qty; uint64_t resting, incoming; } RefTrade;

#define REF_MAX 200000
static RefOrder ref[REF_MAX];
static size_t ref_n;
static RefTrade ref_trades[REF_MAX];
static size_t ref_trade_n;

static uint64_t rng_state = 88172645463325252ULL;
static uint64_t rng(void) {
    rng_state ^= rng_state << 13; rng_state ^= rng_state >> 7; rng_state ^= rng_state << 17;
    return rng_state;
}

static void ref_match(Side side, int is_limit, int64_t limit, uint32_t qty, uint64_t incoming_id,
                      uint64_t *seq, int rest) {
    while (qty > 0) {
        int best = -1;
        for (size_t i = 0; i < ref_n; i++) {
            RefOrder *o = &ref[i];
            if (!o->alive || o->side == side) continue;
            if (is_limit && (side == SIDE_BUY ? o->price > limit : o->price < limit)) continue;
            if (best < 0) { best = (int)i; continue; }
            RefOrder *b = &ref[best];
            int better = side == SIDE_BUY ? o->price < b->price : o->price > b->price;
            if (better || (o->price == b->price && o->seq < b->seq)) best = (int)i;
        }
        if (best < 0) break;
        RefOrder *o = &ref[best];
        uint32_t fill = qty < o->rem ? qty : o->rem;
        ref_trades[ref_trade_n++] = (RefTrade){ o->price, fill, o->id, incoming_id };
        qty -= fill; o->rem -= fill;
        if (o->rem == 0) o->alive = 0;
    }
    if (qty > 0 && rest) {
        ref[ref_n++] = (RefOrder){ incoming_id, side, limit, qty, (*seq)++, 1 };
    }
}

static void test_random_against_reference(void) {
    OrderBook *b = order_book_create();
    uint64_t seq = 0, next_id = 1;
    ref_n = 0;
    long cancels = 0, trades_total = 0;

    for (int step = 0; step < 20000; step++) {
        uint64_t dice = rng() % 100;
        if (dice < 55) {            /* 指値 */
            Side side = (rng() & 1) ? SIDE_BUY : SIDE_SELL;
            int64_t price = 1000 + (int64_t)(rng() % 21);
            uint32_t qty = 1 + (uint32_t)(rng() % 20);
            ref_trade_n = 0;
            uint64_t id = next_id++;
            ref_match(side, 1, price, qty, id, &seq, 1);
            MatchResult r = order_book_add_limit_order(b, side, price, qty, 1);
            CHECK(r.order_id == id);
            CHECK(r.trade_count == ref_trade_n);
            for (size_t i = 0; i < r.trade_count; i++) {
                CHECK(r.trades[i].price == ref_trades[i].price);
                CHECK(r.trades[i].quantity == ref_trades[i].qty);
                CHECK(r.trades[i].resting_order_id == ref_trades[i].resting);
                CHECK(r.trades[i].incoming_order_id == ref_trades[i].incoming);
            }
            trades_total += (long)r.trade_count;
            match_result_destroy(&r);
        } else if (dice < 70) {     /* 成行 */
            Side side = (rng() & 1) ? SIDE_BUY : SIDE_SELL;
            uint32_t qty = 1 + (uint32_t)(rng() % 30);
            ref_trade_n = 0;
            uint64_t id = next_id++;
            ref_match(side, 0, 0, qty, id, &seq, 0);
            MatchResult r = order_book_add_market_order(b, side, qty, 1);
            CHECK(r.order_id == id);
            CHECK(r.trade_count == ref_trade_n);
            for (size_t i = 0; i < r.trade_count; i++) {
                CHECK(r.trades[i].price == ref_trades[i].price);
                CHECK(r.trades[i].quantity == ref_trades[i].qty);
                CHECK(r.trades[i].resting_order_id == ref_trades[i].resting);
            }
            trades_total += (long)r.trade_count;
            match_result_destroy(&r);
        } else {                    /* 取消 (既に消えたIDや存在しないIDも混ぜる) */
            uint64_t id = 1 + rng() % (next_id + 5);
            if (rng() % 10 < 8) { /* 8割は「今生きている注文」を狙う */
                size_t alive_n = 0, pick;
                for (size_t i = 0; i < ref_n; i++) alive_n += ref[i].alive;
                if (alive_n > 0) {
                    pick = rng() % alive_n;
                    for (size_t i = 0; i < ref_n; i++)
                        if (ref[i].alive && pick-- == 0) { id = ref[i].id; break; }
                }
            }
            int expect = -1;
            for (size_t i = 0; i < ref_n; i++)
                if (ref[i].id == id && ref[i].alive) { ref[i].alive = 0; expect = 0; break; }
            CHECK(order_book_cancel_order(b, id) == expect);
            if (expect == 0) cancels++;
        }

        /* 板が交差していないこと: best bid < best ask */
        int64_t bp, ap; uint32_t bq, aq;
        if (order_book_best_bid(b, &bp, &bq) && order_book_best_ask(b, &ap, &aq)) CHECK(bp < ap);

        if (ref_n > REF_MAX - 100) break;
    }
    printf("  trades=%ld cancels=%ld\n", trades_total, cancels); CHECK(trades_total > 1000 && cancels > 100);
    printf("  random test: %ld trades, %ld cancels matched reference\n", trades_total, cancels);
    order_book_destroy(b);
}

int main(void) {
    test_empty_book_best();
    test_no_cross_rests_on_book();
    test_price_priority_and_trade_price();
    test_fifo_within_level();
    test_partial_fill_rests_remainder();
    test_market_order();
    test_cancel();
    test_cancel_after_full_fill_is_not_found();
    test_modify_quantity();
    test_order_map_tombstone_and_resize();
    test_random_against_reference();
    printf("ALL TESTS PASSED (%d checks)\n", tests_run);
    return 0;
}
