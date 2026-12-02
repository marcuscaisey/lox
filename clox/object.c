#include "object.h"

#include <stddef.h>
#include <string.h>
#ifdef DEBUG_TRACE_GC
#include <stdlib.h>
#endif

#include "bytecode.h"
#include "dynamic_array.h"
#include "hash.h"
#include "strings.h"
#include "value.h"
#include "value_map.h"
#include "vm.h"
#include "vm_internal.h"

const char *object_type_string(enum object_type type)
{
    switch (type) {
    case OBJECT_STRING:
        return "string";
    case OBJECT_FUNCTION:
        return "function";
    case OBJECT_CLOSURE:
        return "closure";
    case OBJECT_UPVALUE:
        return "upvalue";
    case OBJECT_NATIVE_FUNCTION:
        return "native function";
    }
}

void object_free(vm *vm, struct object *object)
{
#ifdef DEBUG_TRACE_GC
    char *string = object_string(vm, object);
    GC_LOG("freeing %s '%s' (%p)", object_type_string(object->type), string, (void *)object);
    free(string);
#endif
    switch (object->type) {
    case OBJECT_STRING: {
        struct object_string *string = (struct object_string *)object;
        vm_free(vm, string->data, string->len + 1);
        vm_free(vm, string, sizeof(struct object_string));
        break;
    }
    case OBJECT_FUNCTION: {
        struct object_function *function = (struct object_function *)object;
        vm_free(vm, function->name, strlen(function->name) + 1);
        bytecode_chunk_deinit(vm, &function->body);
        vm_free(vm, function, sizeof(struct object_function));
        break;
    }
    case OBJECT_CLOSURE: {
        struct object_closure *closure = (struct object_closure *)object;
        vm_free(vm, closure->upvalues,
                DYNAMIC_ARRAY_SIZE(closure->upvalues, closure->upvalues_cap));
        vm_free(vm, closure, sizeof(struct object_closure));
        break;
    }
    case OBJECT_UPVALUE: {
        struct object_upvalue *upvalue = (struct object_upvalue *)object;
        if (upvalue->final_local_name != NULL)
            vm_free(vm, upvalue->final_local_name, strlen(upvalue->final_local_name) + 1);
        vm_free(vm, upvalue, sizeof(struct object_upvalue));
        break;
    }
    case OBJECT_NATIVE_FUNCTION: {
        struct object_native_function *function = (struct object_native_function *)object;
        vm_free(vm, function->name, strlen(function->name) + 1);
        vm_free(vm, function, sizeof(struct object_native_function));
        break;
    }
    }
}

enum value_type object_value_type(const struct object *object)
{
    // All object_type members are equal to their equivalent value_type
    return (enum value_type)object->type;
}

// Allocates space for the struct with `name` corresponding to the `enum _object_type` `type` and
// initialises its object field.
#define OBJECT_NEW(vm, name, type) (struct name *)object_new(vm, sizeof(struct name), (type))

// Allocates `size` bytes of memory and initialises it with an object of the given `type`.
// Use the `OBJECT_NEW()` macro instead.
static struct object *object_new(vm *vm, size_t size, enum object_type type)
{
    struct object *object = vm_xmalloc(vm, size);
    object->copy = NULL;
    object->type = type;
    return object;
}

#ifdef DEBUG_TRACE_GC
#define LOG_OBJECT_ALLOCATION(obj)                                                          \
    do {                                                                                    \
        char *obj_string = object_string(vm, (struct object *)obj);                         \
        GC_LOG("allocated %s '%s' | addr=%p size=%zuB",                                     \
               object_type_string(((struct object *)obj)->type), obj_string, (void *)(obj), \
               vm_allocation_size(sizeof(*obj)));                                           \
        free(obj_string);                                                                   \
    } while (false)
#else
#define LOG_OBJECT_ALLOCATION(obj)
#endif

#define LOG_OBJECT_STRING_FIELD_ALLOCATION(obj_type, field, value, size)                           \
    GC_LOG("allocated %s %s '%s' | addr=%p size=%zuB", object_type_string(obj_type), field, value, \
           (void *)(value), vm_allocation_size(size))

// Allocates a new string, initialises it, and interns it in the VM.
// If `data` is `NULL`, then the string is popped from the VM's root string stack.
static struct object_string *object_string_new(vm *vm, char *data, size_t len, hash hash)
{
    struct object_string *string = OBJECT_NEW(vm, object_string, OBJECT_STRING);
    string->data = data != NULL ? data : vm_pop_root_string(vm);
    string->len = len;
    string->hash = hash;
    value_map_set(vm, &vm->_strings, string_value(string), nil_value);
    LOG_OBJECT_ALLOCATION(string);
    return string;
}

struct object_string *object_string_take(vm *vm, char *data, size_t len)
{
    hash hash = hash_string(data, len);
    struct object_string *interned_string =
        value_map_get_string_key(&vm->_strings, data, len, hash);
    if (interned_string != NULL) {
        vm_free(vm, data, len);
        return interned_string;
    }
    vm_push_root_string(vm, data, len);
    return object_string_new(vm, NULL, len, hash);
}

struct object_string *object_string_copy(vm *vm, const char *data, size_t len)
{
    hash hash = hash_string(data, len);
    struct object_string *interned_string =
        value_map_get_string_key(&vm->_strings, data, len, hash);
    if (interned_string != NULL)
        return interned_string;
    size_t data_size = len + 1;
    char *data_copy = vm_xmalloc(vm, data_size);
    memcpy(data_copy, data, len);
    data_copy[len] = '\0';
    LOG_OBJECT_STRING_FIELD_ALLOCATION(OBJECT_STRING, "data", data_copy, data_size);
    vm_push_root_string(vm, data_copy, len);
    return object_string_new(vm, NULL, len, hash);
}

value string_value(struct object_string *string)
{
    return object_value((struct object *)string);
}

struct object_string *value_as_string(value value)
{
    return (struct object_string *)value_as_object(value);
}

struct object_function *object_function_new(vm *vm, const char *name, size_t name_len,
                                            argument_count arity, struct bytecode_chunk body)
{
    vm_push_root_chunk(vm, &body);
    size_t name_size = name_len + 1;
    char *name_copy = vm_xmalloc(vm, name_size);
    memcpy(name_copy, name, name_len);
    name_copy[name_len] = '\0';
    LOG_OBJECT_STRING_FIELD_ALLOCATION(OBJECT_FUNCTION, "name", name_copy, name_size);
    vm_push_root_string(vm, name_copy, name_len);
    struct object_function *function = OBJECT_NEW(vm, object_function, OBJECT_FUNCTION);
    vm_pop_root_chunk(vm);
    function->name = vm_pop_root_string(vm);
    function->arity = arity;
    function->body = body;
    LOG_OBJECT_ALLOCATION(function);
    return function;
}

value function_value(struct object_function *function)
{
    return object_value((struct object *)function);
}

struct object_function *value_as_function(value value)
{
    return (struct object_function *)value_as_object(value);
}

struct object_closure *object_closure_new(vm *vm, struct object_function *function,
                                          upvalue_count upvalues_cap)
{
    vm_push_root_object(vm, (struct object *)function);
    struct object_closure *closure = OBJECT_NEW(vm, object_closure, OBJECT_CLOSURE);
    closure->function = (struct object_function *)vm_pop_root_object(vm);
    closure->upvalues = NULL;
    closure->upvalues_len = 0;
    closure->upvalues_cap = 0;
    LOG_OBJECT_ALLOCATION(closure);
    vm_push_root_object(vm, (struct object *)closure);
    struct object_upvalue **upvalues;
    size_t upvalues_size = DYNAMIC_ARRAY_SIZE(upvalues, upvalues_cap);
    upvalues = vm_xmalloc(vm, upvalues_size);
    GC_LOG("allocated %s upvalues array | addr=%p size=%zuB", object_type_string(OBJECT_CLOSURE),
           (void *)upvalues, vm_allocation_size(upvalues_size));
    closure = (struct object_closure *)vm_pop_root_object(vm);
    closure->upvalues = upvalues;
    closure->upvalues_cap = upvalues_cap;
    return closure;
}

value closure_value(struct object_closure *closure)
{
    return object_value((struct object *)closure);
}

struct object_closure *value_as_closure(value value)
{
    return (struct object_closure *)value_as_object(value);
}

struct object_upvalue *object_upvalue_new_open(vm *vm, size_t vm_stack_index,
                                               const char *final_local_name)
{
    struct object_upvalue *upvalue = OBJECT_NEW(vm, object_upvalue, OBJECT_UPVALUE);
    upvalue->next = NULL;
    upvalue->vm_stack_index = vm_stack_index;
    upvalue->is_open = true;
    upvalue->value = none_value;
    upvalue->final_local_name = NULL;
    LOG_OBJECT_ALLOCATION(upvalue);
    if (final_local_name != NULL) {
        vm_push_root_object(vm, (struct object *)upvalue);
        char *final_local_name_copy = vm_xstrdup(vm, final_local_name);
        GC_LOG("allocated %s final local name | addr=%p size=%zuB",
               object_type_string(OBJECT_UPVALUE), (void *)final_local_name_copy,
               vm_allocation_size(strlen(final_local_name) + 1));
        upvalue = (struct object_upvalue *)vm_pop_root_object(vm);
        upvalue->final_local_name = final_local_name_copy;
    }
    return upvalue;
}

void object_upvalue_close(const vm *vm, struct object_upvalue *upvalue)
{
    upvalue->is_open = false;
    upvalue->value = vm->_stack[upvalue->vm_stack_index];
}

value object_upvalue_read(const vm *vm, struct object_upvalue *upvalue)
{
    if (upvalue->is_open)
        return vm->_stack[upvalue->vm_stack_index];
    else
        return upvalue->value;
}

void object_upvalue_write(vm *vm, struct object_upvalue *upvalue, value value)
{
    if (upvalue->is_open)
        vm->_stack[upvalue->vm_stack_index] = value;
    else
        upvalue->value = value;
}

struct object_native_function *object_native_function_new(vm *vm, const char *name, size_t name_len,
                                                          argument_count arity,
                                                          native_function_body body)
{
    size_t name_size = name_len + 1;
    char *name_copy = vm_xmalloc(vm, name_size);
    memcpy(name_copy, name, name_len);
    name_copy[name_len] = '\0';
    LOG_OBJECT_STRING_FIELD_ALLOCATION(OBJECT_NATIVE_FUNCTION, "name", name_copy, name_size);
    vm_push_root_string(vm, name_copy, name_len);
    struct object_native_function *function =
        OBJECT_NEW(vm, object_native_function, OBJECT_NATIVE_FUNCTION);
    function->name = vm_pop_root_string(vm);
    function->arity = arity;
    function->body = body;
    LOG_OBJECT_ALLOCATION(function);
    return function;
}

value native_function_value(struct object_native_function *function)
{
    return object_value((struct object *)function);
}

struct object_native_function *value_as_native_function(value value)
{
    return (struct object_native_function *)value_as_object(value);
}

char *object_string(const struct vm *vm, struct object *object)
{
    switch (object->type) {
    case OBJECT_STRING: {
        struct object_string *string = (struct object_string *)object;
        return xstrdup(string->data);
    }
    case OBJECT_FUNCTION: {
        struct object_function *function = (struct object_function *)object;
        char *out;
        xasprintf(&out, "[function %s]", function->name);
        return out;
    }
    case OBJECT_CLOSURE: {
        struct object_closure *closure = (struct object_closure *)object;
        return object_string(vm, (struct object *)(closure->function));
    }
    case OBJECT_UPVALUE: {
        struct object_upvalue *upvalue = (struct object_upvalue *)object;
        value value = object_upvalue_read(vm, upvalue);
        return value_string(value);
    }
    case OBJECT_NATIVE_FUNCTION: {
        struct object_native_function *function = (struct object_native_function *)object;
        char *out;
        xasprintf(&out, "[built-in function %s]", function->name);
        return out;
    }
    }
}
