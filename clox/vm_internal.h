#ifndef CLOX_VM_INTERNAL_H
#define CLOX_VM_INTERNAL_H

#include <stdbool.h>
#ifdef DEBUG_TRACE_GC
#include <stdio.h>
#endif

#include "value.h"
#include "vm_fwd.h" // IWYU pragma: export
#include "vm_memory.h" // IWYU pragma: export

struct object;
struct bytecode_chunk;

// Represents a global variable.
// Must be created with `vm_add_global()` and deinitialised with `global_deinit()` after use.
// Internal type, do not use.
struct _global {
    char *name;
    size_t name_len;
    value value; // `none_value` if the variable has not been declared yet
    bool is_final;
};

// Initialises `global` as an undeclared global variable by making a copy of the first `len` bytes
// of `name`.
void global_init(struct _global *global, const char *name, size_t len);

// Frees the memory associated with `global`.
void global_deinit(struct _global *global);

// Adds a global variable to `vm's` set if it doesn't exist and returns its index.
// The first `len` bytes of `name` are copied if a global is added.
size_t vm_add_global(vm *vm, const char *name, size_t len);

// Works like `xstrdup()`, except it allocates VM managed memory.
char *vm_xstrdup(vm *vm, const char *s);

// Prints a GC log to stderr if GC tracing is enabled
#ifdef DEBUG_TRACE_GC
#define GC_LOG(format, ...) fprintf(stderr, "GC: " format "\n", __VA_ARGS__)
#else
#define GC_LOG(format, ...)
#endif

// Represents a root string.
// Internal type, do not use.
struct _root_string {
    char *data; // Borrowed string data
    size_t len;
};

// Pushes a string onto the VM's stack of root strings.
// These strings can't be garbage collected while they're on the stack.
// A root string shouldn't be accessed through the address passed to this function if a garbage
// collection cycle could have run since it was pushed as its address may have changed.
// `vm_pop_root_string()` should be used to access the string again at a possibly new address.
void vm_push_root_string(vm *vm, const char *string, size_t len);

// Pops a string from the VM's stack of root strings.
char *vm_pop_root_string(vm *vm);

// Pushes an object onto the VM's stack of root objects.
// Works like `vm_push_root_string()`.
void vm_push_root_object(vm *vm, struct object *object);

// Pops an object from the VM's stack of root objects.
struct object *vm_pop_root_object(vm *vm);

// Pushes a chunk onto the VM's stack of root chunks.
// These chunks' owned data and the objects referenced by their constants can't be garbage collected
// while they're on the stack.
// This owned data and these objects should only be accessed via the passed in chunk if a garbage
// collection cycle could have run since it was pushed as their addresses may have changed.
void vm_push_root_chunk(vm *vm, struct bytecode_chunk *chunk);

// Pops a chunk from the VM's stack of root chunks.
void vm_pop_root_chunk(vm *vm);

#endif
