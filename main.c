#include <stdio.h>
#include <string.h>
#include "order_book.h"

/* 簡易CLIテストハーネス。
 * 標準入力から以下の形式のコマンドを読み、板を操作して結果を表示する。
 *
 *   ADD BUY|SELL LIMIT <price> <qty> <client_id>
 *   ADD BUY|SELL MARKET <qty> <client_id>
 *   CANCEL <order_id>
 *   BEST
 *   QUIT
 *
 * 例:
 *   ADD BUY LIMIT 10050 100 1
 *   ADD SELL LIMIT 10040 50 2
 *   BEST
 *   QUIT
 */

static void print_result(const MatchResult *result) {
    printf("  ORDER id=%llu\n", (unsigned long long)result->order_id);
    for (size_t i = 0; i < result->trade_count; i++) {
        const Trade *t = &result->trades[i];
        printf("  TRADE price=%lld qty=%u resting=%llu incoming=%llu\n",
               (long long)t->price, t->quantity,
               (unsigned long long)t->resting_order_id,
               (unsigned long long)t->incoming_order_id);
    }
    if (result->rested_qty > 0) printf("  RESTING qty=%u\n", result->rested_qty);
}

int main(void) {
    OrderBook *book = order_book_create();
    if (!book) {
        fprintf(stderr, "failed to create order book\n");
        return 1;
    }

    char line[256];
    printf("matching-engine CLI. Commands: ADD / CANCEL / BEST / QUIT\n");

    while (fgets(line, sizeof(line), stdin)) {
        char cmd[16] = {0};
        if (sscanf(line, "%15s", cmd) != 1) continue;

        if (strcmp(cmd, "QUIT") == 0) {
            break;
        } else if (strcmp(cmd, "ADD") == 0) {
            char side_str[8] = {0};
            char type_str[8] = {0};
            if (sscanf(line, "%*s %7s %7s", side_str, type_str) != 2) {
                printf("  usage: ADD BUY|SELL LIMIT <price> <qty> <client_id>\n");
                continue;
            }
            Side side = (strcmp(side_str, "BUY") == 0) ? SIDE_BUY : SIDE_SELL;

            MatchResult result;
            if (strcmp(type_str, "LIMIT") == 0) {
                long long price;
                unsigned qty;
                unsigned long long client_id;
                if (sscanf(line, "%*s %*s %*s %lld %u %llu", &price, &qty, &client_id) != 3) {
                    printf("  usage: ADD BUY|SELL LIMIT <price> <qty> <client_id>\n");
                    continue;
                }
                result = order_book_add_limit_order(book, side, price, qty, client_id);
            } else {
                unsigned qty;
                unsigned long long client_id;
                if (sscanf(line, "%*s %*s %*s %u %llu", &qty, &client_id) != 2) {
                    printf("  usage: ADD BUY|SELL MARKET <qty> <client_id>\n");
                    continue;
                }
                result = order_book_add_market_order(book, side, qty, client_id);
            }
            print_result(&result);
            match_result_destroy(&result);
        } else if (strcmp(cmd, "CANCEL") == 0) {
            unsigned long long order_id;
            if (sscanf(line, "%*s %llu", &order_id) != 1) {
                printf("  usage: CANCEL <order_id>\n");
                continue;
            }
            int rc = order_book_cancel_order(book, order_id);
            printf("  %s\n", rc == 0 ? "OK" : "NOT_FOUND");
        } else if (strcmp(cmd, "BEST") == 0) {
            int64_t bid_price, ask_price;
            uint32_t bid_qty, ask_qty;
            int has_bid = order_book_best_bid(book, &bid_price, &bid_qty);
            int has_ask = order_book_best_ask(book, &ask_price, &ask_qty);
            if (has_bid) printf("  bid: %lld x %u", (long long)bid_price, bid_qty);
            else printf("  bid: none");
            if (has_ask) printf("   ask: %lld x %u\n", (long long)ask_price, ask_qty);
            else printf("   ask: none\n");
        } else {
            printf("  unknown command: %s\n", cmd);
        }
    }

    order_book_destroy(book);
    return 0;
}
