#include <stdlib.h>
#include "price_level.h"

PriceLevel *price_level_create(int64_t price) {
    PriceLevel *level = malloc(sizeof(PriceLevel));
    if (!level) return NULL;

    level->price = price;
    level->total_quantity = 0;
    level->order_count = 0;
    level->head = NULL;
    level->tail = NULL;
    level->next_level = NULL;
    level->prev_level = NULL;
    level->left = NULL;
    level->right = NULL;
    level->parent = NULL;
    level->color = 0;

    return level;
}

void price_level_destroy(PriceLevel *level) {
    /* 中の Order は呼び出し側(order_book.c)が先に片付ける。ここでは level だけ解放。 */
    free(level);
}

/* 末尾に追加。O(1)。Order 自身が prev/next を持つので malloc は不要。 */
void price_level_push_back(PriceLevel *level, Order *order) {
    order->prev = level->tail;
    order->next = NULL;
    if (level->tail) {
        level->tail->next = order;
    } else {
        level->head = order;
    }
    level->tail = order;
    order->level = level;

    level->order_count++;
    level->total_quantity += order->remaining_qty;
}

/* 任意の位置から削除。O(1)。prev/next を繋ぎ変えるだけ。 */
void price_level_remove(PriceLevel *level, Order *order) {
    if (order->prev) {
        order->prev->next = order->next;
    } else {
        level->head = order->next; /* 先頭だった */
    }
    if (order->next) {
        order->next->prev = order->prev;
    } else {
        level->tail = order->prev; /* 末尾だった */
    }
    order->prev = NULL;
    order->next = NULL;
    order->level = NULL;

    level->order_count--;
    level->total_quantity -= order->remaining_qty;
}

Order *price_level_front(PriceLevel *level) {
    if (!level || level->order_count == 0) return NULL;
    return level->head;
}

int price_level_is_empty(const PriceLevel *level) {
    return level == NULL || level->order_count == 0;
}
