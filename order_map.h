#ifndef ORDER_MAP_H
#define ORDER_MAP_H

#include "order.h"

/* order_id -> Order* のハッシュマップ(オープンアドレス法・線形探索)。 */

enum { SLOT_EMPTY = 0, SLOT_OCCUPIED = 1, SLOT_DELETED = 2 /* tombstone */ };

typedef struct {
    uint64_t key;
    Order *value;
    int state;
} OrderMapEntry;

typedef struct {
    OrderMapEntry *entries;
    size_t capacity;   /* 常に2のべき乗 */
    size_t size;       /* 有効なエントリ数 */
    size_t tombstones; /* 削除済みマーカーの数 */
} OrderMap;

OrderMap *order_map_create(size_t initial_capacity);
void order_map_destroy(OrderMap *map);
void order_map_put(OrderMap *map, uint64_t key, Order *value);
Order *order_map_get(OrderMap *map, uint64_t key);
void order_map_remove(OrderMap *map, uint64_t key);

#endif
