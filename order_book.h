#ifndef ORDER_BOOK_H
#define ORDER_BOOK_H

#include "order.h"
#include "order_map.h"
#include "price_level.h"

typedef struct {
    int64_t price;
    uint32_t quantity;
    uint64_t resting_order_id;  /* 板に先にいた注文 */
    uint64_t incoming_order_id; /* 後から来て約定させた注文 */
} Trade;

typedef struct {
    Trade *trades;
    size_t trade_count;
    size_t trade_capacity;
    uint64_t order_id;      /* 今回の注文に払い出されたID (CANCELで使う) */
    uint32_t rested_qty;    /* 板に残った数量 (指値のみ。成行は残さない) */
} MatchResult;

typedef struct {
    PriceLevel *bids; /* 買い板: 高い価格が先頭 */
    PriceLevel *asks; /* 売り板: 安い価格が先頭 */
    OrderMap *order_index;
    uint64_t next_order_id;
    uint64_t seq_counter;
} OrderBook;

OrderBook *order_book_create(void);
void order_book_destroy(OrderBook *book);

MatchResult order_book_add_limit_order(OrderBook *book, Side side, int64_t price,
                                       uint32_t quantity, uint64_t client_id);
/* 成行: 約定できなかった残りは破棄する(IOC)。 */
MatchResult order_book_add_market_order(OrderBook *book, Side side, uint32_t quantity,
                                        uint64_t client_id);
void match_result_destroy(MatchResult *result);

/* 成功 0 / 注文が見つからない -1 */
int order_book_cancel_order(OrderBook *book, uint64_t order_id);
/* 数量減少: 時間優先度を維持。増加: 列の最後尾に並び直し。0 なら取消。成功 0 / 失敗 -1 */
int order_book_modify_quantity(OrderBook *book, uint64_t order_id, uint32_t new_quantity);

/* 板があれば 1、空なら 0 を返し、price_out / qty_out に最良気配を入れる。 */
int order_book_best_bid(const OrderBook *book, int64_t *price_out, uint32_t *qty_out);
int order_book_best_ask(const OrderBook *book, int64_t *price_out, uint32_t *qty_out);

#endif
