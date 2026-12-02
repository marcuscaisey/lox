#include "bytecode.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "dynamic_array.h"
#include "line_number.h"
#include "memory.h"
#include "value.h"
#include "vm_internal.h"

const char *instruction_name(enum opcode opcode)
{
    switch (opcode) {
    case OP_CONSTANT:
        return "CONSTANT";
    case OP_NIL:
        return "NIL";
    case OP_TRUE:
        return "TRUE";
    case OP_FALSE:
        return "FALSE";
    case OP_POP:
        return "POP";
    case OP_POP_N:
        return "POP_N";
    case OP_DUP:
        return "DUP";
    case OP_DEFINE_GLOBAL:
        return "DEFINE_GLOBAL";
    case OP_DEFINE_GLOBAL_FINAL:
        return "DEFINE_GLOBAL_FINAL";
    case OP_GET_GLOBAL:
        return "GET_GLOBAL";
    case OP_SET_GLOBAL:
        return "SET_GLOBAL";
    case OP_GET_UPVALUE:
        return "GET_UPVALUE";
    case OP_SET_UPVALUE:
        return "SET_UPVALUE";
    case OP_DEFINE_LOCAL:
        return "DEFINE_LOCAL";
    case OP_DEFINE_LOCAL_FINAL:
        return "DEFINE_LOCAL_FINAL";
    case OP_GET_LOCAL:
        return "GET_LOCAL";
    case OP_SET_LOCAL:
        return "SET_LOCAL";
    case OP_EQUAL:
        return "EQUAL";
    case OP_NOT_EQUAL:
        return "NOT_EQUAL";
    case OP_LESS:
        return "LESS";
    case OP_LESS_EQUAL:
        return "LESS_EQUAL";
    case OP_GREATER:
        return "GREATER";
    case OP_GREATER_EQUAL:
        return "GREATER_EQUAL";
    case OP_ADD:
        return "ADD";
    case OP_SUBTRACT:
        return "SUBTRACT";
    case OP_MULTIPLY:
        return "MULTIPLY";
    case OP_DIVIDE:
        return "DIVIDE";
    case OP_MODULO:
        return "MODULO";
    case OP_NOT:
        return "NOT";
    case OP_NEGATE:
        return "NEGATE";
    case OP_PRINT:
        return "PRINT";
    case OP_JUMP:
        return "JUMP";
    case OP_JUMP_BACK:
        return "JUMP_BACK";
    case OP_JUMP_IF_TRUE:
        return "JUMP_IF_TRUE";
    case OP_JUMP_IF_FALSE:
        return "JUMP_IF_FALSE";
    case OP_CALL:
        return "CALL";
    case OP_CLOSURE:
        return "CLOSURE";
    case OP_CLOSE_UPVALUE:
        return "CLOSE_UPVALUE";
    case OP_CLOSE_UPVALUE_N:
        return "CLOSE_UPVALUE_N";
    case OP_RETURN:
        return "RETURN";
    }
}

void bytecode_chunk_init(struct bytecode_chunk *chunk, bool vm_managed)
{
    chunk->instructions = NULL;
    chunk->instructions_len = 0;
    chunk->instructions_cap = 0;
    chunk->offset_lines = NULL;
    chunk->offset_lines_len = 0;
    chunk->offset_lines_cap = 0;
    chunk->constants = NULL;
    chunk->constants_len = 0;
    chunk->constants_cap = 0;
    chunk->final_local_names = NULL;
    chunk->final_local_names_len = 0;
    chunk->final_local_names_cap = 0;
    chunk->max_stack_depth = 0;
    chunk->is_vm_managed = vm_managed;
}

void bytecode_chunk_deinit(vm *vm, struct bytecode_chunk *chunk)
{
    for (size_t i = 0; i < chunk->final_local_names_len; i++) {
        char *name = chunk->final_local_names[i];
        if (chunk->is_vm_managed)
            vm_free(vm, name, strlen(name) + 1);
        else
            free(name);
    }
    if (chunk->is_vm_managed) {
        vm_free(vm, chunk->final_local_names,
                DYNAMIC_ARRAY_SIZE(chunk->final_local_names, chunk->final_local_names_cap));
        vm_free(vm, chunk->instructions,
                DYNAMIC_ARRAY_SIZE(chunk->instructions, chunk->instructions_cap));
        vm_free(vm, chunk->offset_lines,
                DYNAMIC_ARRAY_SIZE(chunk->offset_lines, chunk->offset_lines_cap));
        vm_free(vm, chunk->constants, DYNAMIC_ARRAY_SIZE(chunk->constants, chunk->constants_cap));
    } else {
        free(chunk->final_local_names);
        free(chunk->instructions);
        free(chunk->offset_lines);
        free(chunk->constants);
    }
    bytecode_chunk_init(chunk, chunk->is_vm_managed);
}

void bytecode_chunk_write(vm *vm, struct bytecode_chunk *chunk, uint8_t byte, line_number line)
{
    size_t target_instructions_len = chunk->instructions_len + 1;
    size_t target_offset_lines_len = chunk->offset_lines_len + 1;
    if (chunk->is_vm_managed) {
        // GC can run between the allocations, when the buffers have different capacities.
        if (target_instructions_len > chunk->instructions_cap) {
            VM_DYNAMIC_ARRAY_GROW(vm, chunk->instructions, chunk->instructions_cap,
                                  target_instructions_len);
            GC_LOG("allocated bytecode chunk instructions array | addr=%p size=%zuB",
                   (void *)chunk->instructions,
                   vm_allocation_size(
                       DYNAMIC_ARRAY_SIZE(chunk->instructions, chunk->instructions_cap)));
        }
        if (target_offset_lines_len > chunk->offset_lines_cap) {
            VM_DYNAMIC_ARRAY_GROW(vm, chunk->offset_lines, chunk->offset_lines_cap,
                                  target_offset_lines_len);
            GC_LOG("allocated bytecode chunk offset lines array | addr=%p size=%zuB",
                   (void *)chunk->offset_lines,
                   vm_allocation_size(
                       DYNAMIC_ARRAY_SIZE(chunk->offset_lines, chunk->offset_lines_cap)));
        }
    } else {
        DYNAMIC_ARRAY_GROW(chunk->instructions, chunk->instructions_cap, target_instructions_len);
        DYNAMIC_ARRAY_GROW(chunk->offset_lines, chunk->offset_lines_cap, target_offset_lines_len);
    }
    chunk->instructions[chunk->instructions_len++] = byte;
    chunk->offset_lines[chunk->offset_lines_len++] = line;
}

size_t bytecode_chunk_add_constant(vm *vm, struct bytecode_chunk *chunk, value value)
{
    size_t index = chunk->constants_len;
    size_t target_len = chunk->constants_len + 1;
    if (chunk->is_vm_managed) {
        if (target_len > chunk->constants_cap) {
            if (value_is_object(value)) {
                vm_push_root_object(vm, value_as_object(value));
                VM_DYNAMIC_ARRAY_GROW(vm, chunk->constants, chunk->constants_cap, target_len);
                value = object_value(vm_pop_root_object(vm));
            } else {
                VM_DYNAMIC_ARRAY_GROW(vm, chunk->constants, chunk->constants_cap, target_len);
            }
            GC_LOG("allocated bytecode chunk constants array | addr=%p size=%zuB",
                   (void *)chunk->constants,
                   vm_allocation_size(DYNAMIC_ARRAY_SIZE(chunk->constants, chunk->constants_cap)));
        }
    } else {
        DYNAMIC_ARRAY_GROW(chunk->constants, chunk->constants_cap, target_len);
    }
    chunk->constants[chunk->constants_len++] = value;
    return index;
}

size_t bytecode_chunk_add_final_local_name(vm *vm, struct bytecode_chunk *chunk, const char *name,
                                           size_t len)
{
    size_t index = chunk->final_local_names_len;
    size_t target_len = chunk->final_local_names_len + 1;
    char *name_copy;
    size_t name_size = len + 1;
    if (chunk->is_vm_managed) {
        if (target_len > chunk->final_local_names_cap) {
            VM_DYNAMIC_ARRAY_GROW(vm, chunk->final_local_names, chunk->final_local_names_cap,
                                  target_len);
            GC_LOG("allocated bytecode chunk final local names array | addr=%p size=%zuB",
                   (void *)chunk->final_local_names,
                   vm_allocation_size(
                       DYNAMIC_ARRAY_SIZE(chunk->final_local_names, chunk->final_local_names_cap)));
        }
        name_copy = vm_xmalloc(vm, name_size);
    } else {
        DYNAMIC_ARRAY_GROW(chunk->final_local_names, chunk->final_local_names_cap, target_len);
        name_copy = xmalloc(name_size);
    }
    memcpy(name_copy, name, len);
    name_copy[len] = '\0';
    if (chunk->is_vm_managed)
        GC_LOG("allocated bytecode chunk final local name '%s' | addr=%p size=%zuB", name_copy,
               (void *)name_copy, vm_allocation_size(name_size));
    chunk->final_local_names[chunk->final_local_names_len++] = name_copy;
    return index;
}
