#ifndef ORDER_H
#define ORDER_H

#include <stddef.h>
#include <stdint.h>

typedef enum { SIDE_BUY = 0, SIDE_SELL = 1 } Side;
typedef enum { ORDER_LIMIT = 0, ORDER_MARKET = 1 } OrderType;

struct PriceLevel;

/* 1件の注文。prev/next は同じ価格レベル内のFIFOキュー(イントルーシブ連結リスト)。
 * level は「自分がどの価格レベルにいるか」。これがあるので取消が O(1) になる。 */
typedef struct Order {
    uint64_t order_id;
    uint64_t client_id;
    Side side;
    OrderType type;
    int64_t price;
    uint32_t quantity;      /* 発注時の数量 */
    uint32_t remaining_qty; /* 未約定の残り数量 */
    uint64_t seq;           /* 到着順(時間優先度) */
    struct Order *prev;
    struct Order *next;
    struct PriceLevel *level;
} Order;

Order *order_create(uint64_t order_id, uint64_t client_id, Side side,
                    OrderType type, int64_t price, uint32_t quantity, uint64_t seq);
void order_destroy(Order *order);

#endif
