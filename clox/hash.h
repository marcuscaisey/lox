#ifndef CLOX_HASH_H
#define CLOX_HASH_H

#include <stddef.h>
#include <stdint.h>

#include "value.h"

// Represents the result of a hash function.
typedef uint32_t hash;

// Returns the hash of `value`.
hash hash_double(double n);

// Returns the hash of the `len` length string pointed to by `s`.
hash hash_string(const char *s, size_t len);

// Returns the hash of `v`.
hash hash_value(value v);

#endif
