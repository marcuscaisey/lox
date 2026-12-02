#ifndef CLOX_VALUE_MAP_H
#define CLOX_VALUE_MAP_H

#include <stdbool.h>
#include <stddef.h>

#include "hash.h"
#include "value.h"
#include "vm_fwd.h"

// Map from `value` keys to `value` values.
// Must be initialised with `value_map_init()` before use and deinitialised with
// `value_map_deinit()` after use.
typedef struct {
    // Internal fields below, do not use.
    // `value_map` is implemented as an open addressing hash table.
    // See https://en.wikipedia.org/wiki/Hash_table#Open_addressing
    // An entry can be in one of three states:
    //   1. Populated -- its `value` is the value associated with its key
    //   2. Empty slot -- there's no entry stored at this slot
    //   3. Tombstone -- the `value` previously associated with `key` was deleted
    struct value_map_entry *_entries;
    size_t _count; // Number of values and tombstones in the map
    size_t _cap; // Number of elements that space has been allocated for in `_entries`
    // Internal field, do not use.
    // Whether the VM manages dynamic memory allocation for this map.
    bool _is_vm_managed;
} value_map;

// Initialises `map` for use.
// `is_vm_managed` determines whether the VM manages dynamic memory allocation for `map`. If a map
// is not VM managed, then `NULL` can be passed for the `vm *` parameter to all `map_*()` functions.
void value_map_init(value_map *map, bool is_vm_managed);

// Frees the memory associated with `map`.
void value_map_deinit(vm *vm, value_map *map);

// Associates `value` with `key` and reports whether this was a new key.
bool value_map_set(vm *vm, value_map *map, value key, value value);

// Looks up the value associated with `key` and sets `out` to it if it's found.
// Reports whether the value was found.
// If `out == NULL` then it's ignored.
bool value_map_get(value_map *map, value key, value *out);

// Returns the string key with the provided fields or `NULL` if no key is found.
struct object_string *value_map_get_string_key(value_map *map, const char *data, size_t len,
                                               hash hash);

// Deletes the value associated with `key` if it's found.
// Reports whether the value was found.
bool value_map_delete(value_map *map, value key);

// Expands to a loop over pointers to the entries of the map pointed to by the result of the
// expression `map_ptr`. The loop body is provided as the third argument to the macro. The entry is
// referenced in the loop body using `entry_var_name`.
// It's not safe to call `value_map_set()` in the loop body.
//
// For example:
//     VALUE_MAP_FOR_EACH_KEY(&vm->_strings, key, {
//         struct object *key_object = value_as_object(key);
//         if (!key_object->is_reachable)
//             value_map_delete(&vm->_strings, key);
//     });
#define VALUE_MAP_FOR_EACH_ENTRY(map_ptr, entry_var_name, ...)       \
    do {                                                             \
        for (size_t i = 0; i < (map_ptr)->_cap; i++) {               \
            struct value_map_entry *entry = &(map_ptr)->_entries[i]; \
            if (!_value_map_slot_is_populated(*entry))               \
                continue;                                            \
            __VA_ARGS__                                              \
        }                                                            \
    } while (false)

// Represents a key value pair in the map.
struct value_map_entry {
    value key;
    value value;
};

// Reports whether the slot containing `entry` is populated.
// Internal function, do not use.
bool _value_map_slot_is_populated(struct value_map_entry entry);

#endif
