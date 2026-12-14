// TODO: document module
#include "vm_memory.h"

#include <sanitizer/asan_interface.h>
#include <stdbool.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bytecode.h"
#include "dynamic_array.h"
#include "memory.h"
#include "object.h"
#include "value.h"
#include "value_map.h"
#include "vm.h"
#include "vm_internal.h"

// Alignment of all allocations handed out.
#define ALLOCATION_ALIGNMENT _Alignof(max_align_t)

// Returns `n` rounded up (if required) to the nearest multiple of `m`.
static size_t round_up(size_t n, size_t m)
{
    return (n - 1) + (m - (n - 1) % m);
}

// Returns the actual number of bytes which will be allocated for a request of `size` bytes.
size_t vm_allocation_size(size_t size)
{
    // The allocation size is chosen so that if an allocation is suitably aligned for any data type,
    // then the address following it will be as well.
    return round_up(size, ALLOCATION_ALIGNMENT);
}

// Allocates `size` bytes of memory in the to-space and returns a pointer to the allocated memory.
// It's assumed that there's enough room in the to-space.
void *vm_malloc_unchecked(vm *vm, size_t size)
{
    size_t actual_size = vm_allocation_size(size);
    void *p = vm->_free_space_start;
    ASAN_UNPOISON_MEMORY_REGION(p, size);
    vm->_free_space_start += actual_size;
    return p;
}

// Allocates `n` bytes of memory in the to-space, copies `n` bytes from `src` into it, and returns a
// pointer to the allocated memory.
// It's assumed that there's enough room in the to-space.
static void *vm_memdup_unchecked(vm *vm, void *src, size_t n)
{
    void *copy = vm_malloc_unchecked(vm, n);
    memcpy(copy, src, n);
    return copy;
}

// Reports whether `p` is in the to-space.
static bool vm_in_to_space(const vm *vm, const void *p)
{
    return (unsigned char *)p >= vm->_to_space_start && (unsigned char *)p < vm->_free_space_start;
}

// Copies the data owned by `chunk` to the to-space and updates `chunk's` references to it.
// `chunk_desc` is a string describing the chunk (i.e. "function body") used for logging.
static void vm_copy_chunk_owned_data(vm *vm, struct bytecode_chunk *chunk, const char *chunk_desc)
{
    (void)chunk_desc;
#define COPY_ARRAY(field, value, cap)                                                        \
    do {                                                                                     \
        if (value != NULL && !vm_in_to_space(vm, value)) {                                   \
            void *src = value;                                                               \
            size_t size = DYNAMIC_ARRAY_SIZE(value, cap);                                    \
            value = vm_memdup_unchecked(vm, src, size);                                      \
            GC_LOG("copied %s %s array to the to-space | addr=%p->%p size=%zuB", chunk_desc, \
                   field, src, (void *)value, vm_allocation_size(size));                     \
        }                                                                                    \
    } while (false)

    COPY_ARRAY("instructions", chunk->instructions, chunk->instructions_cap);
    COPY_ARRAY("offset lines", chunk->offset_lines, chunk->offset_lines_cap);
    COPY_ARRAY("constants", chunk->constants, chunk->constants_cap);
    COPY_ARRAY("final local names", chunk->final_local_names, chunk->final_local_names_cap);
#undef COPY_ARRAY

    for (size_t i = 0; i < chunk->final_local_names_len; i++) {
        char *name = chunk->final_local_names[i];
        if (vm_in_to_space(vm, name))
            continue;
        size_t name_size = strlen(name) + 1;
        chunk->final_local_names[i] = vm_memdup_unchecked(vm, name, name_size);
        GC_LOG("copied %s final local name '%s' to the to-space | addr=%p->%p size=%zuB",
               chunk_desc, name, (void *)name, (void *)chunk->final_local_names[i],
               vm_allocation_size(name_size));
    }
}

// Makes a copy of `*object` in the to-space if one hasn't been made, adds the copy to the grey
// stack if one was made, and returns a pointer to the copy.
struct object *vm_copy_object(vm *vm, struct object *object)
{
    // TODO: Would be nice to remove this as this function is really expecting that it's copying an
    // object from outside the to-space. If the object is already in the to-space, that seems like
    // an "error" of the caller.
    if (vm_in_to_space(vm, object))
        return object;
    if (object->copy != NULL)
        return object->copy;

#ifdef DEBUG_TRACE_GC
#define LOG_OBJECT_COPY(src, dst)                                                          \
    do {                                                                                   \
        char *obj_string = object_string(vm, object);                                      \
        GC_LOG("copied %s '%s' to the to-space | addr=%p->%p size=%zuB",                   \
               object_type_string(object->type), obj_string, (void *)(src), (void *)(dst), \
               vm_allocation_size(sizeof(*src)));                                          \
        free(obj_string);                                                                  \
    } while (false)
#else
#define LOG_OBJECT_COPY(src, dst)
#endif

#define LOG_OBJECT_STRING_FIELD_COPY(field, src, dst, size)                            \
    GC_LOG("copied %s %s '%s' to the to-space | addr=%p->%p size=%zuB",                \
           object_type_string(object->type), field, src, (void *)(src), (void *)(dst), \
           vm_allocation_size(size))

    struct object *copy;
    switch (object->type) {
    case OBJECT_STRING: {
        struct object_string *string = (struct object_string *)object;
        struct object_string *string_copy = vm_malloc_unchecked(vm, sizeof(*string_copy));
        *string_copy = *string;
        LOG_OBJECT_COPY(string, string_copy);
        copy = (struct object *)string_copy;
        size_t data_size = string->len + 1;
        string_copy->data = vm_memdup_unchecked(vm, string->data, data_size);
        LOG_OBJECT_STRING_FIELD_COPY("data", string->data, string_copy->data, data_size);
        break;
    }

    case OBJECT_FUNCTION: {
        struct object_function *function = (struct object_function *)object;
        struct object_function *function_copy = vm_malloc_unchecked(vm, sizeof(*function_copy));
        *function_copy = *function;
        LOG_OBJECT_COPY(function, function_copy);
        copy = (struct object *)function_copy;
        size_t name_size = strlen(function->name) + 1;
        function_copy->name = vm_memdup_unchecked(vm, function->name, name_size);
        LOG_OBJECT_STRING_FIELD_COPY("name", function->name, function_copy->name, name_size);
        vm_copy_chunk_owned_data(vm, &function_copy->body, "function body");
        break;
    }

    case OBJECT_CLOSURE: {
        struct object_closure *closure = (struct object_closure *)object;
        struct object_closure *closure_copy = vm_malloc_unchecked(vm, sizeof(*closure_copy));
        *closure_copy = *closure;
        LOG_OBJECT_COPY(closure, closure_copy);
        copy = (struct object *)closure_copy;
        if (closure->upvalues != NULL) {
            size_t upvalues_size = closure->upvalues_cap * sizeof(*closure->upvalues);
            closure_copy->upvalues = vm_memdup_unchecked(vm, closure->upvalues, upvalues_size);
            GC_LOG("copied %s upvalues array to the to-space | addr=%p->%p size=%zuB",
                   object_type_string(object->type), (void *)closure->upvalues,
                   (void *)closure_copy->upvalues, vm_allocation_size(upvalues_size));
        }
        break;
    }

    case OBJECT_UPVALUE: {
        struct object_upvalue *upvalue = (struct object_upvalue *)object;
        struct object_upvalue *upvalue_copy = vm_malloc_unchecked(vm, sizeof(*upvalue_copy));
        *upvalue_copy = *upvalue;
        LOG_OBJECT_COPY(upvalue, upvalue_copy);
        copy = (struct object *)upvalue_copy;
        if (upvalue->final_local_name != NULL) {
            char *name = upvalue->final_local_name;
            size_t name_size = strlen(name) + 1;
            upvalue_copy->final_local_name = vm_memdup_unchecked(vm, name, name_size);
            LOG_OBJECT_STRING_FIELD_COPY("final local name", name, upvalue_copy->final_local_name,
                                         name_size);
        }
        break;
    }

    case OBJECT_NATIVE_FUNCTION: {
        // TODO: allocate these in a separate region so we don't have to keep them in the to-space?
        struct object_native_function *function = (struct object_native_function *)object;
        struct object_native_function *function_copy =
            vm_malloc_unchecked(vm, sizeof(*function_copy));
        *function_copy = *function;
        LOG_OBJECT_COPY(function, function_copy);
        copy = (struct object *)function_copy;
        size_t name_size = strlen(function->name) + 1;
        function_copy->name = vm_memdup_unchecked(vm, function->name, name_size);
        LOG_OBJECT_STRING_FIELD_COPY("name", function->name, function_copy->name, name_size);
        break;
    }
    }

#undef LOG_OBJECT_COPY
#undef LOG_OBJECT_STRING_FIELD_COPY

    object->copy = copy;

    switch (object->type) {
    // Some object types don't reference any other object types, so there's no need to add them to
    // the grey stack
    case OBJECT_STRING:
    case OBJECT_NATIVE_FUNCTION:
        break;
    default:
        DYNAMIC_ARRAY_GROW(vm->_grey_objects, vm->_grey_objects_cap, vm->_grey_objects_len + 1);
        vm->_grey_objects[vm->_grey_objects_len++] = copy;
        break;
    }

    return copy;
}

// Copies (see `vm_copy_object()`) the objects referenced by `chunk's` constants and updates the
// constants' references to them.
static void vm_copy_chunk_constants(vm *vm, struct bytecode_chunk *chunk)
{
    for (size_t i = 0; i < chunk->constants_len; i++)
        if (value_is_object(chunk->constants[i]))
            chunk->constants[i] =
                object_value(vm_copy_object(vm, value_as_object(chunk->constants[i])));
}

// Copies (see `vm_copy_object()`) the objects referenced by `object` to the to-space and updates
// `object's` references to them.
static void vm_copy_references(vm *vm, struct object *object)
{
#ifdef DEBUG_TRACE_GC
    char *string = object_string(vm, object);
    GC_LOG("copying references of %s '%s' to the to-space | addr=%p",
           object_type_string(object->type), string, (void *)object);
    free(string);
#endif

    switch (object->type) {
    case OBJECT_FUNCTION: {
        struct object_function *function = (struct object_function *)object;
        vm_copy_chunk_constants(vm, &function->body);
        break;
    }
    case OBJECT_CLOSURE: {
        struct object_closure *closure = (struct object_closure *)object;
        closure->function =
            (struct object_function *)vm_copy_object(vm, (struct object *)closure->function);
        for (upvalue_count i = 0; i < closure->upvalues_len; i++)
            closure->upvalues[i] =
                (struct object_upvalue *)vm_copy_object(vm, (struct object *)closure->upvalues[i]);
        break;
    }
    case OBJECT_UPVALUE: {
        struct object_upvalue *upvalue = (struct object_upvalue *)object;
        if (upvalue->next != NULL)
            upvalue->next =
                (struct object_upvalue *)vm_copy_object(vm, (struct object *)upvalue->next);
        if (!upvalue->is_open && value_is_object(upvalue->value))
            upvalue->value = object_value(vm_copy_object(vm, value_as_object(upvalue->value)));
        break;
    }
    case OBJECT_STRING:
    case OBJECT_NATIVE_FUNCTION:
        break;
    }
}

// Copies the live data in the from-space to the to-space.
static void vm_copy_live_data(vm *vm)
{
    vm->_free_space_start = vm->_to_space_start;

    // 1. Copy objects reachable from the VM's roots to the to-space and move them to the grey set
    for (size_t i = 0; i < vm->_root_strings_len; i++) {
        struct _root_string *string = &vm->_root_strings[i];
        size_t data_size = string->len + 1;
        char *data = string->data;
        string->data = vm_memdup_unchecked(vm, data, data_size);
        GC_LOG("copied root string '%s' to the to-space | addr=%p->%p size=%zuB", string->data,
               (void *)data, (void *)string->data, vm_allocation_size(data_size));
    }

    for (size_t i = 0; i < vm->_root_objects_len; i++)
        vm->_root_objects[i] = vm_copy_object(vm, vm->_root_objects[i]);

    for (size_t i = 0; i < vm->_root_chunks_len; i++) {
        if (vm->_root_chunks[i]->is_vm_managed)
            vm_copy_chunk_owned_data(vm, vm->_root_chunks[i], "root chunk");
        vm_copy_chunk_constants(vm, vm->_root_chunks[i]);
    }

    for (size_t i = 0; i < vm->_frames_len; i++) {
        struct frame *frame = &vm->_frames[i];
        if (frame->function != NULL) {
            bytecode_offset offset = frame->_ip - frame->_chunk->instructions;
            frame->function =
                (struct object_function *)vm_copy_object(vm, (struct object *)frame->function);
            frame->_chunk = &frame->function->body;
            frame->_ip = frame->_chunk->instructions + offset;
        } else {
            if (frame->_chunk->is_vm_managed) {
                bytecode_offset offset = frame->_ip - frame->_chunk->instructions;
                vm_copy_chunk_owned_data(vm, frame->_chunk, "VM frame chunk");
                frame->_ip = frame->_chunk->instructions + offset;
            }
            vm_copy_chunk_constants(vm, frame->_chunk);
        }
        if (frame->_closure != NULL)
            frame->_closure =
                (struct object_closure *)vm_copy_object(vm, (struct object *)frame->_closure);
    }

    for (value *value = vm->_stack; value < vm->_stack_top; value++)
        if (value_is_object(*value))
            *value = object_value(vm_copy_object(vm, value_as_object(*value)));

    for (size_t i = 0; i < vm->_globals_len; i++) {
        struct _global *global = &vm->_globals[i];
        if (value_is_object(global->value))
            global->value = object_value(vm_copy_object(vm, value_as_object(global->value)));
    }

    if (vm->_open_upvalues != NULL)
        vm->_open_upvalues =
            (struct object_upvalue *)vm_copy_object(vm, (struct object *)vm->_open_upvalues);

    // 2. Copy the references of the grey objects to the to-space and move them to the black set
    // (objects are implicitly in the black set if they're in the to-space and not in the grey set)
    while (vm->_grey_objects_len > 0) {
        struct object *object = vm->_grey_objects[--vm->_grey_objects_len];
        vm_copy_references(vm, object);
    }

    // 3. Remove interned strings from the map which haven't been copied to the to-space and replace
    // the ones which have with their copies
    VALUE_MAP_FOR_EACH_ENTRY(&vm->_strings, entry, {
        struct object *key_object = value_as_object(entry->key);
        if (key_object->copy == NULL)
            value_map_delete(&vm->_strings, entry->key);
        else
            entry->key = object_value(key_object->copy);
    });
}

// Swaps around the from-space and to-space, then copies the live data from the from-space to the
// to-space.
static void vm_collect_garbage(vm *vm)
{
    GC_LOG("%s", "starting cycle");
#ifdef DEBUG_TRACE_GC
    size_t prev_allocated_bytes = vm->_free_space_start - vm->_to_space_start;
#endif

    // Swap around the from-space and to-space
    if (vm->_from_space_start < vm->_to_space_start) {
        // Current arrangement of the pointers
        // |----------------------------------|-------------|----------------------|
        // heap_start                         to_start                             heap_end
        // from_start                                       free_start             to_end
        vm->_from_space_start = vm->_to_space_start;
        vm->_to_space_end = vm->_to_space_start;
        vm->_to_space_start = vm->_heap_start;
    } else {
        // Current arrangment of the pointers
        // |-------------|--------------------|------------------------------------|
        // heap_start                         from_start                           heap_end
        // to_start      free_start           to_end
        vm->_to_space_start = vm->_from_space_start;
        vm->_from_space_start = vm->_heap_start;
        vm->_to_space_end = vm->_heap_end;
    }
#ifdef DEBUG_TRACE_GC
    if (vm->_from_space_start != NULL)
        GC_LOG("swapped the from-space and to-space | from-space=%p to-space=%p",
               vm->_from_space_start, vm->_to_space_start);
#endif
    // Initially nothing is addressable
    ASAN_POISON_MEMORY_REGION(vm->_heap_start, vm->_heap_end - vm->_heap_start);

    // vm_copy_objects needs to read from the from-space so it needs to be addressable
    ASAN_UNPOISON_MEMORY_REGION(vm->_from_space_start, (vm->_heap_end - vm->_heap_start) / 2);
    vm_copy_live_data(vm);
    ASAN_POISON_MEMORY_REGION(vm->_from_space_start, (vm->_heap_end - vm->_heap_start) / 2);

#if defined(DEBUG_TRACE_GC) || defined(DEBUG_PRINT_GC_STATS)
    size_t allocated_bytes = vm->_free_space_start - vm->_to_space_start;
#endif
#ifdef DEBUG_TRACE_GC
    size_t collected_bytes = prev_allocated_bytes - allocated_bytes;
    fprintf(stderr, "GC: finished cycle, ");
    fprintf(stderr, "collected %zu bytes", collected_bytes);
    if (collected_bytes > 0)
        fprintf(stderr, " (from %zu to %zu)", prev_allocated_bytes, allocated_bytes);
    fprintf(stderr, "\n");
#endif
#ifdef DEBUG_PRINT_GC_STATS
    vm->_gc_copied_bytes += allocated_bytes;
    vm->_gc_cycles++;
#endif
}

// Number of bytes that will initially be allocated for the heap.
static const int initial_heap_size = 2 * 1024 * 1024;

// Maximum proportion of the to-space which is allowed to be taken up by copied data after a GC
// cycle. If this threshold is crossed, the heap will be grown to a size which satisfies it again.
static const double max_copied_proportion = 0.5;

static const int heap_growth_factor = 2; // The factor that the heap's size is grown by each time

// Ensures that there's enough space in the to-space for an allocation of `size` bytes.
// If there's not enough space, then a garbage collection cycle is run.
// If there's still not enough space after that, then the heap is grown and the live data is copied
// into the expanded to-space.
static void vm_ensure_space(vm *vm, size_t size)
{
    size_t remaining_space = vm->_to_space_end - vm->_free_space_start;
#ifndef DEBUG_STRESS_GC
    if (size <= remaining_space)
        return;
#endif

    if (vm->_heap_start != NULL) {
        vm_collect_garbage(vm);
        remaining_space = vm->_to_space_end - vm->_free_space_start;
        double live_size = vm->_free_space_start - vm->_to_space_start;
        double to_space_size = vm->_to_space_end - vm->_to_space_start;
        if (size <= remaining_space && live_size / to_space_size <= max_copied_proportion)
            return;
    }

    size_t live_size = vm->_free_space_start - vm->_to_space_start;
    size_t current_heap_size = vm->_heap_end - vm->_heap_start;
    size_t target_heap_size = current_heap_size > 0 ? current_heap_size : initial_heap_size;
    size_t target_to_space_size;
    while ((target_to_space_size = target_heap_size / 2) < live_size + size ||
           (double)live_size / target_to_space_size > max_copied_proportion)
        target_heap_size *= heap_growth_factor;
    // Pad so that we can divide it into two equally sized regions which are a multiple of the
    // allocation alignment
    target_heap_size = round_up(target_heap_size, 2 * ALLOCATION_ALIGNMENT);

    void *old_heap = vm->_heap_start;
    vm->_heap_start = xmalloc(target_heap_size);
    vm->_heap_end = vm->_heap_start + target_heap_size;
    // Initially nothing is addressable
    ASAN_POISON_MEMORY_REGION(vm->_heap_start, vm->_heap_end - vm->_heap_start);
    vm->_from_space_start = vm->_heap_start;
    vm->_to_space_start = vm->_heap_start + target_heap_size / 2;
    vm->_to_space_end = vm->_heap_end;

    // vm_copy_objects needs to read from the old heap so it needs to be addressable
    ASAN_UNPOISON_MEMORY_REGION(old_heap, current_heap_size);
    vm_copy_live_data(vm);
    ASAN_POISON_MEMORY_REGION(old_heap, current_heap_size);
    GC_LOG("grew heap | size=%zuB->%zuB from-space=%p to-space=%p", current_heap_size,
           target_heap_size, vm->_from_space_start, vm->_to_space_start);

    free(old_heap);
}

void *vm_xmalloc(vm *vm, size_t size)
{
    size_t actual_size = vm_allocation_size(size);
#ifdef DEBUG_PRINT_GC_STATS
    vm->_gc_allocations++;
    vm->_gc_allocated_bytes += actual_size;
#endif
    vm_ensure_space(vm, actual_size);
    return vm_malloc_unchecked(vm, size);
}
