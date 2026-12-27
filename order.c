#include <stdlib.h>
#include "order.h"

Order *order_create(uint64_t order_id, uint64_t client_id, Side side,
                    OrderType type, int64_t price, uint32_t quantity, uint64_t seq) {
    Order *order = malloc(sizeof(Order));
    if (!order) return NULL;

    order->order_id = order_id;
    order->client_id = client_id;
    order->side = side;
    order->type = type;
    order->price = price;
    order->quantity = quantity;
    order->remaining_qty = quantity;
    order->seq = seq;
    order->prev = NULL;
    order->next = NULL;
    order->level = NULL;

    return order;
}

void order_destroy(Order *order) {
    free(order);
}
