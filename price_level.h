#ifndef PRICE_LEVEL_H
#define PRICE_LEVEL_H

#include "order.h"

/* 同じ価格の注文を到着順に並べたFIFOキュー。
 * next_level / prev_level で、価格順に並んだ「レベルの連結リスト」にもなる。
 * (left/right/parent/color は将来 赤黒木にする場合の予約。今は未使用) */
typedef struct PriceLevel {
    int64_t price;
    uint64_t total_quantity;
    size_t order_count;
    Order *head; /* 先頭 = 最も古い注文 = 最初に約定する */
    Order *tail;
    struct PriceLevel *next_level;
    struct PriceLevel *prev_level;
    struct PriceLevel *left;
    struct PriceLevel *right;
    struct PriceLevel *parent;
    int color;
} PriceLevel;

PriceLevel *price_level_create(int64_t price);
void price_level_destroy(PriceLevel *level);
void price_level_push_back(PriceLevel *level, Order *order);
void price_level_remove(PriceLevel *level, Order *order);
Order *price_level_front(PriceLevel *level);
int price_level_is_empty(const PriceLevel *level);

#endif
