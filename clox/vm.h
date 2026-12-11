#ifndef VM_H
#define VM_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "bytecode.h"
#include "line_number.h"
#include "value.h"
#include "value_map.h"
#include "vm_fwd.h" // IWYU pragma: export

// Runtime representation of a frame as defined in bytecode.h.
struct frame {
    // Function called if this frame was created for a function call, otherwise `NULL`
    struct object_function *function;
    // Internal fields below, do not use.

    // Bytecode chunk being executed.
    // If this frame was created for a function call, then this points to the function's body.
    struct bytecode_chunk *_chunk;
    uint8_t *_ip; // Pointer to the next byte to be read from the instructions (instruction pointer)
    size_t _stack_offset; // Index in the VM's value stack where this frame's value stack begins
    // Closure called if this frame was created for a closure call, otherwise `NULL`
    struct object_closure *_closure;
};

// Returns the line associated with the last instruction read in this frame.
line_number frame_last_instruction_line(const struct frame *frame);

// A virtual machine which interprets Lox code.
// Must be initialised with `vm_init()` before use and deinitialised with `vm_deinit()` after use.
struct vm {
    // Internal fields below, do not use.
    unsigned char *_heap_start; // Pointer to the start of the heap
    unsigned char *_heap_end; // Pointer to the address just after the end of the heap
    unsigned char *_from_space_start; // Pointer to the start of the from-space
    unsigned char *_to_space_start; // Pointer to the start of the to-space
    unsigned char *_to_space_end; // Pointer to the address just after the end of the to-space
    unsigned char *_free_space_start; // Location in the to-space where the next allocation will start
    // Stack of objects in the to-space which haven't had their references copied over
    struct object **_grey_objects;
    size_t _grey_objects_len; // Number of grey objects
    size_t _grey_objects_cap; // Number of grey objects space has been allocated for
    struct _root_string *_root_strings; // Stack of strings that can't be garbage collected
    size_t _root_strings_len; // Number of root strings
    size_t _root_strings_cap; // Number of root strings space has been allocated for
    struct object **_root_objects; // Stack of objects that can't be garbage collected
    size_t _root_objects_len; // Number of root objects
    size_t _root_objects_cap; // Number of root objects space has been allocated for
    // Stack of chunks whose owned data and constant objects can't be garbage collected
    struct bytecode_chunk **_root_chunks;
    size_t _root_chunks_len; // Number of root chunks
    size_t _root_chunks_cap; // Number of root chunks space has been allocated for
#ifdef DEBUG_PRINT_GC_STATS
    int64_t _gc_allocations; // Total number of allocations made via `vm_xmalloc()`
    int64_t _gc_allocated_bytes; // Total number of bytes that have been allocated via `vm_xmalloc()`
    // Total number of bytes that have been copied from the from-space to the to-space
    int64_t _gc_copied_bytes;
    int64_t _gc_cycles; // Total number of GC cycles that have run
#endif
    struct frame *_frames; // Stack of frames for active bytecode executions
    size_t _frames_len; // Number of active frames
    size_t _frames_cap; // Number of actives frames space has been allocated for
    // Value stack shared by all active frames.
    // Each frame uses a contiguous region of the stack, starting at the index recorded in its
    // `stack_offset` field.
    value *_stack;
    size_t _stack_cap; // Number of elements space has been allocated for in the value stack
    value *_stack_top; // Points to where the next element will be pushed on the value stack
    value_map _strings; // Interned strings
    // Array of global variables.
    // Must only be appended to via `vm_add_global()`.
    struct _global *_globals;
    size_t _globals_len; // Number of global variables
    size_t _globals_cap; // Number of global variables space has been allocated for
    // Head of the linked list of open upvalues.
    // The list is sorted in descending VM stack index order.
    struct object_upvalue *_open_upvalues;
    // Array where each element stores whether the local variable (if any) at the same index in the
    // value stack is a final variable. If it is, then the element is the index of the variable
    // name in the current frame's chunk. Otherwise, the element is `-1`.
    // The size of this array mirrors the value stack.
    final_local_name_index *_final_local_name_indexes;
};

// Initialises `vm` for use.
void vm_init(vm *vm);

// Frees the memory associated with `vm`.
void vm_deinit(vm *vm);

// Interprets the given Lox `source` and reports whether interpretation was successful.
// This function can be called multiple times with different sources and the state will be
// maintained between calls.
bool vm_interpret(vm *vm, const char *source);

#endif
