#include <stdlib.h>
#include "order_book.h"

OrderBook *order_book_create(void) {
    OrderBook *book = malloc(sizeof(OrderBook));
    if (!book) return NULL;

    book->bids = NULL;
    book->asks = NULL;
    book->order_index = order_map_create(1024);
    if (!book->order_index) { free(book); return NULL; }
    book->next_order_id = 1;
    book->seq_counter = 0;

    return book;
}

static void free_side(PriceLevel *level) {
    while (level) {
        PriceLevel *next_level = level->next_level;
        Order *o = level->head;
        while (o) {
            Order *next = o->next;
            order_destroy(o);
            o = next;
        }
        price_level_destroy(level);
        level = next_level;
    }
}

void order_book_destroy(OrderBook *book) {
    if (!book) return;
    free_side(book->bids);
    free_side(book->asks);
    order_map_destroy(book->order_index);
    free(book);
}

/* --- MatchResult ヘルパー (可変長配列への push) --- */

static void match_result_init(MatchResult *result) {
    result->trades = NULL;
    result->trade_count = 0;
    result->trade_capacity = 0;
    result->order_id = 0;
    result->rested_qty = 0;
}

static void match_result_push(MatchResult *result, Trade trade) {
    if (result->trade_count == result->trade_capacity) {
        size_t new_capacity = result->trade_capacity == 0 ? 8 : result->trade_capacity * 2;
        Trade *grown = realloc(result->trades, new_capacity * sizeof(Trade));
        if (!grown) return; /* OOM */
        result->trades = grown;
        result->trade_capacity = new_capacity;
    }
    result->trades[result->trade_count++] = trade;
}

void match_result_destroy(MatchResult *result) {
    free(result->trades);
    result->trades = NULL;
    result->trade_count = 0;
    result->trade_capacity = 0;
}

/* --- 板(レベルの連結リスト)の操作 --- */

/* side 側の板の先頭ポインタへのポインタ */
static PriceLevel **side_head(OrderBook *book, Side side) {
    return side == SIDE_BUY ? &book->bids : &book->asks;
}

/* level をリストから外す (free はしない) */
static void unlink_level(PriceLevel **head, PriceLevel *level) {
    if (level->prev_level) {
        level->prev_level->next_level = level->next_level;
    } else {
        *head = level->next_level;
    }
    if (level->next_level) level->next_level->prev_level = level->prev_level;
    level->prev_level = NULL;
    level->next_level = NULL;
}

/* price の PriceLevel を返す。無ければソート位置に新規作成して挿入する。
 * 買い板は高い順、売り板は安い順。 */
static PriceLevel *find_or_create_level(OrderBook *book, Side side, int64_t price) {
    PriceLevel **head = side_head(book, side);
    PriceLevel *prev = NULL;
    PriceLevel *cur = *head;

    while (cur && (side == SIDE_BUY ? cur->price > price : cur->price < price)) {
        prev = cur;
        cur = cur->next_level;
    }
    if (cur && cur->price == price) return cur;

    PriceLevel *level = price_level_create(price);
    if (!level) return NULL;

    level->prev_level = prev;
    level->next_level = cur;
    if (prev) prev->next_level = level; else *head = level;
    if (cur) cur->prev_level = level;
    return level;
}

/* --- マッチング本体 (指値・成行で共通) ---
 *
 * 反対側の板を best price から順に見て、FIFOで約定させる。
 * is_limit のときだけ「価格が合わなくなったら止める」。
 * 戻り値は約定しきれずに残った数量。 */
static uint32_t match_incoming(OrderBook *book, Side side, int is_limit, int64_t limit_price,
                               uint32_t qty, uint64_t incoming_id, MatchResult *result) {
    PriceLevel **opposite = side_head(book, side == SIDE_BUY ? SIDE_SELL : SIDE_BUY);

    while (qty > 0 && *opposite) {
        PriceLevel *level = *opposite;

        if (is_limit) {
            if (side == SIDE_BUY ? limit_price < level->price : limit_price > level->price) break;
        }

        while (qty > 0 && level->head) {
            Order *resting = level->head;
            uint32_t fill = qty < resting->remaining_qty ? qty : resting->remaining_qty;

            Trade t = { level->price, fill, resting->order_id, incoming_id };
            match_result_push(result, t);

            qty -= fill;
            resting->remaining_qty -= fill;
            level->total_quantity -= fill;

            if (resting->remaining_qty == 0) {
                price_level_remove(level, resting); /* remaining=0 なので total は変わらない */
                order_map_remove(book->order_index, resting->order_id);
                order_destroy(resting);
            }
        }

        if (price_level_is_empty(level)) {
            unlink_level(opposite, level);
            price_level_destroy(level);
        }
    }
    return qty;
}

MatchResult order_book_add_limit_order(OrderBook *book, Side side, int64_t price,
                                       uint32_t quantity, uint64_t client_id) {
    MatchResult result;
    match_result_init(&result);

    uint64_t id = book->next_order_id++;
    result.order_id = id;

    uint32_t remaining = match_incoming(book, side, 1, price, quantity, id, &result);

    if (remaining > 0) {
        /* 残りを自分の板に載せる */
        PriceLevel *level = find_or_create_level(book, side, price);
        Order *order = order_create(id, client_id, side, ORDER_LIMIT, price, quantity,
                                    book->seq_counter++);
        if (!level || !order) { /* OOM: 何も載せずに終了 */
            if (order) order_destroy(order);
            return result;
        }
        order->remaining_qty = remaining; /* 約定済み分を引いた数量で載せる */
        price_level_push_back(level, order);
        order_map_put(book->order_index, id, order);
        result.rested_qty = remaining;
    }
    return result;
}

MatchResult order_book_add_market_order(OrderBook *book, Side side, uint32_t quantity,
                                        uint64_t client_id) {
    (void)client_id;
    MatchResult result;
    match_result_init(&result);

    uint64_t id = book->next_order_id++;
    result.order_id = id;

    /* 指値チェックを外しただけ。残りは板に載せず破棄 (IOC) */
    (void)match_incoming(book, side, 0, 0, quantity, id, &result);
    return result;
}

int order_book_cancel_order(OrderBook *book, uint64_t order_id) {
    Order *order = order_map_get(book->order_index, order_id);
    if (!order) return -1;

    PriceLevel *level = order->level; /* Order が自分のレベルを知っているので O(1) */
    Side side = order->side;

    price_level_remove(level, order);
    if (price_level_is_empty(level)) {
        unlink_level(side_head(book, side), level);
        price_level_destroy(level);
    }
    order_map_remove(book->order_index, order_id);
    order_destroy(order);
    return 0;
}

int order_book_modify_quantity(OrderBook *book, uint64_t order_id, uint32_t new_quantity) {
    Order *order = order_map_get(book->order_index, order_id);
    if (!order) return -1;

    if (new_quantity == 0) return order_book_cancel_order(book, order_id);

    PriceLevel *level = order->level;
    if (new_quantity <= order->remaining_qty) {
        /* 減少: 位置はそのまま (時間優先度を維持) */
        level->total_quantity -= (order->remaining_qty - new_quantity);
        order->remaining_qty = new_quantity;
    } else {
        /* 増加: 一度外して最後尾に並び直す (時間優先度を失う) */
        price_level_remove(level, order);
        order->remaining_qty = new_quantity;
        order->seq = book->seq_counter++;
        price_level_push_back(level, order);
    }
    order->quantity = new_quantity;
    return 0;
}

int order_book_best_bid(const OrderBook *book, int64_t *price_out, uint32_t *qty_out) {
    if (!book->bids) return 0;
    *price_out = book->bids->price;
    *qty_out = (uint32_t)book->bids->total_quantity;
    return 1;
}

int order_book_best_ask(const OrderBook *book, int64_t *price_out, uint32_t *qty_out) {
    if (!book->asks) return 0;
    *price_out = book->asks->price;
    *qty_out = (uint32_t)book->asks->total_quantity;
    return 1;
}
