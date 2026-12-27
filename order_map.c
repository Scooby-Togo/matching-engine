#include <stdlib.h>
#include "order_map.h"

/* Fibonacci hashing: 掛け算で bit を撹拌し、上位側を使う。capacity は2のべき乗。 */
static size_t hash_index(const OrderMap *map, uint64_t key) {
    uint64_t h = key * 11400714819323198485ULL;
    return (size_t)((h >> 32) & (map->capacity - 1));
}

OrderMap *order_map_create(size_t initial_capacity) {
    OrderMap *map = malloc(sizeof(OrderMap));
    if (!map) return NULL;

    /* 2のべき乗に切り上げ (16以上) */
    size_t cap = 16;
    while (cap < initial_capacity) cap <<= 1;

    map->entries = calloc(cap, sizeof(OrderMapEntry)); /* state=0 -> SLOT_EMPTY */
    if (!map->entries) { free(map); return NULL; }

    map->capacity = cap;
    map->size = 0;
    map->tombstones = 0;
    return map;
}

void order_map_destroy(OrderMap *map) {
    if (!map) return;
    free(map->entries);
    free(map);
}

/* 新しい配列に全件入れ直す。tombstone はここで消える。 */
static int order_map_resize(OrderMap *map, size_t new_capacity) {
    OrderMapEntry *old = map->entries;
    size_t old_cap = map->capacity;

    OrderMapEntry *fresh = calloc(new_capacity, sizeof(OrderMapEntry));
    if (!fresh) return -1;

    map->entries = fresh;
    map->capacity = new_capacity;
    map->size = 0;
    map->tombstones = 0;

    for (size_t i = 0; i < old_cap; i++) {
        if (old[i].state != SLOT_OCCUPIED) continue;
        size_t idx = hash_index(map, old[i].key);
        while (fresh[idx].state == SLOT_OCCUPIED) idx = (idx + 1) & (new_capacity - 1);
        fresh[idx] = old[i];
        map->size++;
    }
    free(old);
    return 0;
}

void order_map_put(OrderMap *map, uint64_t key, Order *value) {
    /* 使用率(有効 + tombstone)が 70% を超えるなら先に広げる */
    if ((map->size + map->tombstones + 1) * 10 > map->capacity * 7) {
        /* 有効エントリ自体が多い(40%超)なら倍に広げる。
         * tombstone が原因で混んでいるだけなら、同じ大きさで作り直して掃除する。 */
        size_t new_cap = (map->size + 1) * 10 > map->capacity * 4
                             ? map->capacity * 2
                             : map->capacity;
        if (order_map_resize(map, new_cap) != 0) return; /* OOM */
    }

    size_t mask = map->capacity - 1;
    size_t idx = hash_index(map, key);
    size_t first_deleted = (size_t)-1;

    for (;;) {
        OrderMapEntry *e = &map->entries[idx];
        if (e->state == SLOT_EMPTY) {
            /* 見つからなかった -> 新規。途中に tombstone があればそこを再利用 */
            if (first_deleted != (size_t)-1) {
                e = &map->entries[first_deleted];
                map->tombstones--;
            }
            e->key = key;
            e->value = value;
            e->state = SLOT_OCCUPIED;
            map->size++;
            return;
        }
        if (e->state == SLOT_DELETED) {
            if (first_deleted == (size_t)-1) first_deleted = idx;
        } else if (e->key == key) {
            e->value = value; /* 上書き */
            return;
        }
        idx = (idx + 1) & mask;
    }
}

Order *order_map_get(OrderMap *map, uint64_t key) {
    size_t mask = map->capacity - 1;
    size_t idx = hash_index(map, key);

    /* tombstone は「探索を止めない」。EMPTY に当たったら存在しない。 */
    while (map->entries[idx].state != SLOT_EMPTY) {
        OrderMapEntry *e = &map->entries[idx];
        if (e->state == SLOT_OCCUPIED && e->key == key) return e->value;
        idx = (idx + 1) & mask;
    }
    return NULL;
}

/* 削除は tombstone 方式: SLOT_EMPTY に戻すと、この後ろに入っている別キーの
 * 探索が途中で止まってしまう(連鎖が切れる)ので、「削除済み」の印を残す。 */
void order_map_remove(OrderMap *map, uint64_t key) {
    size_t mask = map->capacity - 1;
    size_t idx = hash_index(map, key);

    while (map->entries[idx].state != SLOT_EMPTY) {
        OrderMapEntry *e = &map->entries[idx];
        if (e->state == SLOT_OCCUPIED && e->key == key) {
            e->state = SLOT_DELETED;
            e->value = NULL;
            map->size--;
            map->tombstones++;
            return;
        }
        idx = (idx + 1) & mask;
    }
}
