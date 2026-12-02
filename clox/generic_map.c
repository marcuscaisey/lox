#include "generic_map.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "dynamic_array.h"
#include "errors.h"
#include "memory.h"

// Represents a key value pair in the map.
struct entry {
    void *key;
    void *value;
};

// Marks the slot containing `entry` as empty.
static void mark_empty_slot(struct entry *entry)
{
    entry->key = NULL;
    entry->value = NULL;
}

// Reports whether the slot containing `entry` is empty.
static bool slot_is_empty(struct entry entry)
{
    return entry.key == NULL;
}

void generic_map_init(generic_map *map, map_hash_fn hash_fn, map_equal_fn equal_fn)
{
    map->_entries = NULL;
    map->_count = 0;
    map->_cap = 0;
    map->_hash_fn = hash_fn;
    map->_equal_fn = equal_fn;
}

void generic_map_deinit(generic_map *map)
{
    free(map->_entries);
    generic_map_init(map, map->_hash_fn, map->_equal_fn);
}

// Returns the entry corresponding with `key`. `entries` must be non-empty.
static struct entry *find_entry(struct entry *entries, size_t cap, void *key, map_hash_fn hash_fn,
                                map_equal_fn equal_fn)
{
    size_t index = hash_fn(key) % cap;
    for (size_t i = 0; i < cap; i++) {
        struct entry *entry = &entries[index];
        if (slot_is_empty(*entry))
            return entry;
        else if (equal_fn(entry->key, key))
            return entry;
        index = (index + 1) % cap;
    }
    // We end up here if we've iterated over all of the entries and not found either the entry we're
    // looking for or an empty slot. Since we grow the array when the load factor gets above a
    // certain threshold, there should always be at least 1 slot free and we should never get here.
    exitf("clox: map: no empty slot found\n");
}

// Allocates a new array with capacity `new_cap` and transfers all of the entries from the old one
// to it.
void generic_map_grow(generic_map *map, size_t new_cap)
{
    struct entry *new_entries;
    size_t size = DYNAMIC_ARRAY_SIZE(new_entries, new_cap);
    new_entries = xmalloc(size);
    for (struct entry *entry = new_entries; entry < new_entries + new_cap; entry++)
        mark_empty_slot(entry);

    for (struct entry *entry = map->_entries; entry < map->_entries + map->_cap; entry++) {
        if (slot_is_empty(*entry))
            continue;
        struct entry *new_entry =
            find_entry(new_entries, new_cap, entry->key, map->_hash_fn, map->_equal_fn);
        new_entry->key = entry->key;
        new_entry->value = entry->value;
    }

    free(map->_entries);

    map->_entries = new_entries;
    map->_cap = new_cap;
}

// Number of entries that space will be allocated for for the first time.
#define MAP_INITIAL_CAPACITY 8

// Load factor is the ratio between the map's count and capacity. When the load factor gets above
// this number, the array needs to be grown.
// Split into numerator and denominator so that they can be used in static assertions.
#define MAP_MAX_LOAD_FACTOR_NUM 3
#define MAP_MAX_LOAD_FACTOR_DENOM 4
#define MAP_MAX_LOAD_FACTOR ((double)MAP_MAX_LOAD_FACTOR_NUM / MAP_MAX_LOAD_FACTOR_DENOM)

// The factor that the map's capacity is grown by once the max load factor is reached.
// Split into numerator and denominator so that they can be used in static assertions.
#define MAP_GROWTH_FACTOR_NUM 2
#define MAP_GROWTH_FACTOR_DENOM 1
#define MAP_GROWTH_FACTOR ((double)MAP_GROWTH_FACTOR_NUM / MAP_GROWTH_FACTOR_DENOM)

// See map.c for the derivation of these assertions
_Static_assert(MAP_MAX_LOAD_FACTOR_NUM <= MAP_MAX_LOAD_FACTOR_DENOM,
               "MAP_MAX_LOAD_FACTOR must be <= 1");
_Static_assert(MAP_INITIAL_CAPACITY *MAP_GROWTH_FACTOR_DENOM + MAP_GROWTH_FACTOR_DENOM <=
                   MAP_GROWTH_FACTOR_NUM * MAP_INITIAL_CAPACITY,
               "MAP_INITIAL_CAPACITY + 1 must be <= MAP_GROWTH_FACTOR * MAP_INITIAL_CAPACITY");
_Static_assert(
    MAP_INITIAL_CAPACITY * MAP_GROWTH_FACTOR_DENOM * MAP_MAX_LOAD_FACTOR_DENOM +
            MAP_GROWTH_FACTOR_DENOM * MAP_MAX_LOAD_FACTOR_DENOM <=
        MAP_MAX_LOAD_FACTOR_NUM * MAP_GROWTH_FACTOR_NUM * MAP_INITIAL_CAPACITY,
    "MAP_INITIAL_CAPACITY + 1 must be <= MAP_MAX_LOAD_FACTOR * MAP_GROWTH_FACTOR * MAP_INITIAL_CAPACITY");

void generic_map_set(generic_map *map, void *key, void *value)
{
    if ((map->_count + 1) > map->_cap * MAP_MAX_LOAD_FACTOR) {
        size_t new_cap = map->_cap > 0 ? map->_cap * MAP_GROWTH_FACTOR : MAP_INITIAL_CAPACITY;
        generic_map_grow(map, new_cap);
    }
    struct entry *entry = find_entry(map->_entries, map->_cap, key, map->_hash_fn, map->_equal_fn);
    bool is_new_key = slot_is_empty(*entry);
    if (is_new_key)
        map->_count++;
    entry->key = key;
    entry->value = value;
}

bool generic_map_get(generic_map *map, void *key, void **out)
{
    if (map->_cap == 0)
        return false;
    struct entry *entry = find_entry(map->_entries, map->_cap, key, map->_hash_fn, map->_equal_fn);
    bool found = !slot_is_empty(*entry);
    if (found && out != NULL)
        *out = entry->value;
    return found;
}
