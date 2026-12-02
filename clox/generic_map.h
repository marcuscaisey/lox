#ifndef CLOX_GENERIC_MAP_H
#define CLOX_GENERIC_MAP_H

#include <stdbool.h>
#include <stddef.h>

#include "hash.h"

// Type of function that hashes the value pointed to by `p`.
typedef hash (*map_hash_fn)(void *p);

// Type of function that returns whether the values pointed to by `a` and `b` are equal.
typedef bool (*map_equal_fn)(void *a, void *b);

// Generic hash map.
// Must be initialised with `generic_map_init()` before use and deinitialised with
// `generic_map_deinit()` after use.
typedef struct {
    // Internal fields below, do not use.
    // Map is implemented as an open addressing hash table.
    // See https://en.wikipedia.org/wiki/Hash_table#Open_addressing
    struct entry *_entries;
    size_t _count; // Number of values and tombstones in the map
    size_t _cap; // Number of elements that space has been allocated for in `_entries`
    map_hash_fn _hash_fn; // Function used to hash keys
    map_equal_fn _equal_fn; // Function used to determine whether two keys are equal
} generic_map;

// Initialises `map` for use using the given functions to hash keys and determine whether two keys
// are equal.
void generic_map_init(generic_map *map, map_hash_fn hash_fn, map_equal_fn equal_fn);

// Frees the memory associated with `map`.
void generic_map_deinit(generic_map *map);

// Associates `value` with `key` and reports whether this was a new key.
void generic_map_set(generic_map *map, void *key, void *value);

// Looks up the value associated with `key` and sets `out` to it if it's found.
// Reports whether the value was found.
bool generic_map_get(generic_map *map, void *key, void **out);

#endif
