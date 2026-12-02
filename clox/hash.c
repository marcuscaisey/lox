#include "hash.h"

#include <stdint.h>
#include <string.h>

#include "object.h"
#include "value.h"

// Fixed hash values chosen so that they're distinct
static const hash hash_none = 0;
static const hash hash_zero = 1;
static const hash hash_true = 2;
static const hash hash_false = 3;
static const hash hash_nil = 4;

hash hash_double(double n)
{
    // Ensure that -0 and 0 have the same hash
    if (n == 0)
        return hash_zero;
    // algorithm fnv-1a is
    //     hash := FNV_offset_basis
    //     for each byte_of_data to be hashed do
    //         hash := hash XOR byte_of_data
    //         hash := hash × FNV_prime
    //     return hash
    hash hash = 2166136261u;
    uint64_t bits;
    memcpy(&bits, &n, sizeof(bits));
    for (int i = 7; i >= 0; i--) {
        unsigned char byte = (bits >> (i * 8)) & 0xFF;
        hash ^= byte;
        hash *= 16777619;
    }
    return hash;
}

hash hash_string(const char *s, size_t len)
{
    // algorithm fnv-1a is
    //     hash := FNV_offset_basis
    //     for each byte_of_data to be hashed do
    //         hash := hash XOR byte_of_data
    //         hash := hash × FNV_prime
    //     return hash
    hash hash = 2166136261u;
    for (const char *p = s; p < s + len; p++) {
        hash ^= (unsigned char)*p;
        hash *= 16777619;
    }
    return hash;
}

static hash hash_pointer(void *p)
{
    // algorithm fnv-1a is
    //     hash := FNV_offset_basis
    //     for each byte_of_data to be hashed do
    //         hash := hash XOR byte_of_data
    //         hash := hash × FNV_prime
    //     return hash
    hash hash = 2166136261u;
    uint64_t bits;
    memcpy(&bits, &p, sizeof(p));
    for (int i = sizeof(p) - 1; i >= 0; i--) {
        unsigned char byte = (bits >> (i * 8)) & 0xFF;
        hash ^= byte;
        hash *= 16777619;
    }
    return hash;
}

hash hash_value(value v)
{
    switch (value_type(v)) {
    case VALUE_NONE:
        return hash_none;
    case VALUE_NUMBER:
        return hash_double(value_as_number(v));
    case VALUE_BOOL:
        return value_as_bool(v) ? hash_true : hash_false;
    case VALUE_NIL:
        return hash_nil;
    case VALUE_STRING: {
        struct object_string *string = value_as_string(v);
        return string->hash;
    }
    default:
        return hash_pointer(value_as_object(v));
    }
}
