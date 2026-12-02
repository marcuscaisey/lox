#include "vm_internal.h"

#include <stdlib.h>
#include <string.h>

#include "dynamic_array.h"
#include "strings.h"
#include "value.h"
#include "vm.h"

void global_init(struct _global *global, const char *name, size_t len)
{
    global->name = xstrndup(name, len);
    global->name_len = len;
    global->value = none_value;
    global->is_final = false;
}

void global_deinit(struct _global *global)
{
    free(global->name);
}

size_t vm_add_global(vm *vm, const char *name, size_t len)
{
    for (size_t i = 0; i < vm->_globals_len; i++) {
        struct _global global = vm->_globals[i];
        if (len == global.name_len && strncmp(name, global.name, len) == 0)
            return i;
    }
    DYNAMIC_ARRAY_GROW(vm->_globals, vm->_globals_cap, vm->_globals_len + 1);
    size_t index = vm->_globals_len;
    struct _global *global = &vm->_globals[vm->_globals_len++];
    global_init(global, name, len);
    return index;
}

char *vm_xstrdup(vm *vm, const char *s)
{
    size_t len = strlen(s);
    char *copy = vm_xmalloc(vm, len + 1);
    memcpy(copy, s, len);
    copy[len] = '\0';
    return copy;
}

void vm_push_root_string(vm *vm, const char *data, size_t len)
{
    DYNAMIC_ARRAY_GROW(vm->_root_strings, vm->_root_strings_cap, vm->_root_strings_len + 1);
    vm->_root_strings[vm->_root_strings_len++] =
        (struct _root_string){ .data = (char *)data, .len = len };
}

char *vm_pop_root_string(vm *vm)
{
    return vm->_root_strings[--vm->_root_strings_len].data;
}

void vm_pop_all_root_strings(vm *vm)
{
    vm->_root_strings_len = 0;
}

void vm_push_root_object(vm *vm, struct object *object)
{
    DYNAMIC_ARRAY_GROW(vm->_root_objects, vm->_root_objects_cap, vm->_root_objects_len + 1);
    vm->_root_objects[vm->_root_objects_len++] = object;
}

struct object *vm_pop_root_object(vm *vm)
{
    return vm->_root_objects[--vm->_root_objects_len];
}

void vm_pop_all_root_objects(vm *vm)
{
    vm->_root_objects_len = 0;
}

void vm_push_root_chunk(vm *vm, struct bytecode_chunk *chunk)
{
    DYNAMIC_ARRAY_GROW(vm->_root_chunks, vm->_root_chunks_cap, vm->_root_chunks_len + 1);
    vm->_root_chunks[vm->_root_chunks_len++] = chunk;
}

void vm_pop_root_chunk(vm *vm)
{
    vm->_root_chunks_len--;
}
