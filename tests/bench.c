#define _POSIX_C_SOURCE 199309L
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
#include "../order_book.h"

/* ベンチマーク: 事前に注文列を生成してから、処理だけを計測する。
 * 構成: 指値 70% / 成行 10% / 取消 20%。価格は 10000 を中心に ±50 ティック。
 * シングルスレッド、乱数は固定シード (再現可能)。 */

typedef struct { int kind; Side side; int64_t price; uint32_t qty; uint64_t cancel_id; } Op;

static uint64_t rng_state = 88172645463325252ULL;
static uint64_t rng(void) {
    rng_state ^= rng_state << 13; rng_state ^= rng_state >> 7; rng_state ^= rng_state << 17;
    return rng_state;
}

static double now_sec(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

int main(int argc, char **argv) {
    size_t n = argc > 1 ? (size_t)atol(argv[1]) : 1000000;
    /* deep: 買いは9900-10000、売りは10001-10100 に置く(ほぼ交差しない)。板が深くなり、
     * 取消は直近のIDを狙うので成功しやすい。mixed(デフォルト)は価格が重なり約定が多い。 */
    int deep = argc > 2 && argv[2][0] == 'd';
    Op *ops = malloc(n * sizeof(Op));
    uint64_t next_id = 1;

    for (size_t i = 0; i < n; i++) {
        uint64_t d = rng() % 100;
        ops[i].side = (rng() & 1) ? SIDE_BUY : SIDE_SELL;
        if (d < 70) {
            ops[i].kind = 0;
            if (deep) {
                int64_t off = (int64_t)(rng() % 100);
                int cross = rng() % 100 < 3; /* 3%だけ反対側に踏み込む */
                if (ops[i].side == SIDE_BUY) ops[i].price = cross ? 10001 + off : 10000 - off;
                else ops[i].price = cross ? 10000 - off : 10001 + off;
            } else {
                ops[i].price = 10000 + (int64_t)(rng() % 101) - 50;
            }
            ops[i].qty = 1 + (uint32_t)(rng() % 100);
            next_id++;
        } else if (d < 80) {
            ops[i].kind = 1;
            ops[i].qty = 1 + (uint32_t)(rng() % 100);
            next_id++;
        } else {
            ops[i].kind = 2;
            uint64_t window = deep && next_id > 20000 ? 20000 : next_id;
            ops[i].cancel_id = next_id - (rng() % window); /* 直近のID(既に約定済みの場合もある) */
        }
    }

    OrderBook *book = order_book_create();
    size_t trades = 0, cancels_ok = 0;

    double t0 = now_sec();
    for (size_t i = 0; i < n; i++) {
        if (ops[i].kind == 0) {
            MatchResult r = order_book_add_limit_order(book, ops[i].side, ops[i].price, ops[i].qty, 1);
            trades += r.trade_count;
            match_result_destroy(&r);
        } else if (ops[i].kind == 1) {
            MatchResult r = order_book_add_market_order(book, ops[i].side, ops[i].qty, 1);
            trades += r.trade_count;
            match_result_destroy(&r);
        } else {
            if (order_book_cancel_order(book, ops[i].cancel_id) == 0) cancels_ok++;
        }
    }
    double dt = now_sec() - t0;

    size_t resting = 0, levels = 0;
    for (PriceLevel *l = book->bids; l; l = l->next_level) { resting += l->order_count; levels++; }
    for (PriceLevel *l = book->asks; l; l = l->next_level) { resting += l->order_count; levels++; }
    printf("mode: %s\n", deep ? "deep" : "mixed");
    printf("orders (incl. cancels): %zu\n", n);
    printf("resting orders at end: %zu in %zu price levels\n", resting, levels);
    printf("trades: %zu, successful cancels: %zu\n", trades, cancels_ok);
    printf("time: %.3f s\n", dt);
    printf("throughput: %.0f orders/sec\n", (double)n / dt);

    order_book_destroy(book);
    free(ops);
    return 0;
}
