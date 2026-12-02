#ifndef CLOX_VM_MEMORY_H
#define CLOX_VM_MEMORY_H

#include <stddef.h>

#include "vm_fwd.h"

// Works like `xmalloc()`, except it allocates VM managed memory.
//
// If there's not enough space in the VM's heap for the allocation, a garbage collection cycle will
// run, causing the addresses of previously allocated live data to move. Pointers to live data read
// before a call are therefore not valid after the call.
void *vm_xmalloc(vm *vm, size_t size);

// Frees the allocation of `size` bytes of VM managed memory pointed to by `p`.
void vm_free(vm *vm, void *p, size_t size);

// Returns the actual number of bytes which will be allocated for a request of `size` bytes.
size_t vm_allocation_size(size_t size);

#endif
