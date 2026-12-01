#include <inttypes.h>
#include "thirdparty/dieq.h"

typedef enum: byte_t {
  OP_CODE_HALT, OP_CODE_RET,
  OP_CODE_PUSH, OP_CODE_POP,
  OP_CODE_DUP,
  OP_CODE_ADD, OP_CODE_SUB,
  // OP_CODE_MULT, OP_CODE_DIV,
  OP_CODE_JMP, OP_CODE_JNZ, OP_CODE_JZ,
  OP_CODE_MEM_ALLOC, OP_CODE_MEM_FREE,
  OP_CODE_MEM_LOAD, OP_CODE_MEM_SAVE,
  // OP_CODE_SYSCALL,
  OP_CODE_PU16, OP_CODE_PS16, OP_CODE_PCHAR,
} Op_Code_Kind;

typedef struct {
  Op_Code_Kind kind;
  union {
    struct { si16 exit_code; } halt;
    struct { si16 value; } push;
    struct { ui16 addr; } pop;
    struct { ui16 addr; } jmp;
    // struct { ui8 cmd; ui16 args[4]; } syscall;
  } data;
} Op_Code;

typedef struct {
  Op_Code *items;
  uisz len, cap;
} Ops;

#ifndef MACHINE_STACK_MEMORY_CAPACITY
#    define MACHINE_STACK_MEMORY_CAPACITY (1024*4)
#endif// MACHINE_STACK_MEMORY_CAPACITY
#define MACHINE_FRAM_MEMORY_CAPACITY (65536)
#define MACHINE_MEMORY_CAPACITY (MACHINE_FRAM_MEMORY_CAPACITY + MACHINE_STACK_MEMORY_CAPACITY)

struct VM_Stack {
  ui8 *start;
  uisz size;
  ui8 *offset;
};

// struct VM_Memory {
//   ui8 *start;
//   uisz size;
//   ui8 *offset;
// };

typedef struct {
  // uisz pc;

  // struct VM_Stack stack;
  // struct VM_Memory memory;
  Dieq_Arena stack;
  Dieq_Memory memory;

  ui8 buffer[MACHINE_MEMORY_CAPACITY];
} VMachine;

void vm_setup(VMachine *vm) {
  ui8 *stack_start = &vm->buffer[MACHINE_FRAM_MEMORY_CAPACITY];
  *vm = (VMachine) {
    // .stack = {
    //   .start = stack_start,
    //   .size = MACHINE_STACK_MEMORY_CAPACITY,
    //   .offset = stack_start,
    // },
    .memory = {
      .start = vm->buffer,
      .end = vm->buffer + MACHINE_FRAM_MEMORY_CAPACITY,
      .head = NULL,
    },
    // .memory = {
    //   .size = MACHINE_MEMORY_CAPACITY - stack_size,
    //   .offset = start,
    // },
  };
  dieq_arena_init_from_buffer(&vm->stack, stack_start, MACHINE_STACK_MEMORY_CAPACITY);
}

VMachine *vm_new() {
  VMachine *vm = (VMachine*)malloc(sizeof(*vm));
  if (!vm) return NULL;
  vm_setup(vm);
  return vm;
}

static uisz vm_stack_count(VMachine *vm) {
  ui16 *buf = (ui16*)vm->stack.buf;
  uintptr_t item = (uintptr_t)&vm->stack.buf[vm->stack.idx];
  for (size_t i = 0; ; ++i) {
    uintptr_t p = (uintptr_t)&buf[i];
    if (p == item) return i;
    if (p > item) abort();
  }
  // Invalid stack memory so I wipe it clean cause IDK dawg this is unreachable code
  dieq_arena_restore_point(&vm->stack, 0);
  return 0;
}

bool vm_stack_is_empty(VMachine *vm) {
  return vm->stack.idx == 0;
}
uisz vm_stack_capacity(VMachine *vm) {
  return vm->stack.cap;
}

ui16 vm_stack_pop_ui16(VMachine *vm) {
  if (vm_stack_is_empty(vm)) return *(((ui16*)vm->stack.buf) - 1); // Return garbage if empty
  vm->stack.idx -= sizeof(ui16);
  ui16 value = *(ui16*)&vm->stack.buf[vm->stack.idx];
  return value;
}

si16 vm_stack_pop_si16(VMachine *vm) {
  if (vm_stack_is_empty(vm)) return *(((ui16*)vm->stack.buf) - 1); // Return garbage if empty
  vm->stack.idx -= sizeof(si16);
  si16 value = *(si16*)&vm->stack.buf[vm->stack.idx];
  return value;
}

bool vm_stack_push(VMachine *vm, si16 value) {
  if (vm->stack.cap <= vm->stack.idx) return false;
  si16 *ptr = dieq_arena_alloc(&vm->stack, sizeof(value));
  if (!ptr) return false;
  memcpy(ptr, &value, sizeof(value));
  return true;
}

bool vm_pop(VMachine *vm, ui16 addr) {
  (void)vm;
  (void)addr;
  return false;
  // if (vm_stack_count(vm) == 0) return false;
  // if (addr == 0) return false;
  // if (addr >= (uisz)(vm->memory.offset - vm->buffer) || addr < (uisz)(vm->stack.offset - vm->buffer)) return false;
  // si16 *ptr = (si16*)&vm->buffer[addr];
  // *ptr = vm_stack_pop_si16(vm);
  // return true;
}

bool vm_add(VMachine *vm) {
  if (vm_stack_count(vm) < 2) return false;
  si16 a = vm_stack_pop_si16(vm);
  si16 b = vm_stack_pop_si16(vm);
  return vm_stack_push(vm, a + b);
}

bool vm_sub(VMachine *vm) {
  if (vm_stack_count(vm) < 2) return false;
  si16 a = vm_stack_pop_si16(vm);
  si16 b = vm_stack_pop_si16(vm);
  return vm_stack_push(vm, a - b);
}

bool vm_mem_load(VMachine *vm) {
  if (vm_stack_is_empty(vm)) return false; // TODO: Error reporting
  ui16 addr = vm_stack_pop_ui16(vm);
  si16 value = *(si16*)((ui8*)vm->memory.start + (addr - 1));
  return vm_stack_push(vm, value);
}

bool vm_mem_save(VMachine *vm) {
  if (vm_stack_count(vm) < 2) return false; // TODO: Error reporting
  si16 value = vm_stack_pop_si16(vm);
  ui16 addr = vm_stack_pop_ui16(vm);
  if (addr == 0) return false;
  addr -= 1;
  ui8 *start = (ui8*)vm->memory.start;
  si16 *ptr = (si16*)&start[addr];
  *ptr = value;
  return true;
}

bool vm_mem_alloc(VMachine *vm) {
  if (vm_stack_is_empty(vm)) return false; // TODO: Print error
  ui16 count = vm_stack_pop_ui16(vm);
  count += count % sizeof(ui16);
  void *ptr = dieq_mem_alloc(&vm->memory, count);
  if (ptr == NULL) return false;
  ui16 addr = (ui16)(ptr - vm->memory.start)+1;
  return vm_stack_push(vm, addr);
}

bool vm_mem_free(VMachine *vm) {
  if (vm_stack_is_empty(vm)) return false; // TODO: Print error
  ui16 addr = vm_stack_pop_ui16(vm);
  if (addr == 0) return true;
  void *ptr = ((ui8*)vm->memory.start + (addr - 1));
  dieq_mem_free(&vm->memory, ptr);
  return true;
}

#define vm_arr_shift(arr, n) ((n)--, *(arr)++)

ui16 vm_exec(VMachine *vm, const Op_Code *ops, uisz ops_count) {
  ui16 result = 0;
  uisz pc = 0;

  while (pc < ops_count) {
    const Op_Code inst = ops[pc++];

    switch (inst.kind) {
    case OP_CODE_HALT:
      result = inst.data.halt.exit_code;
      printf("[DBG] Stack count: %zu\n", vm_stack_count(vm));
      goto defer;

    case OP_CODE_RET:
      if (vm_stack_is_empty(vm)) {
        fprintf(stderr, "Unable to do return, the stack is empty. Missing return address\n");
        return false;
      }
      result = vm_stack_pop_ui16(vm);
      goto defer;

    case OP_CODE_PUSH:
      if (!vm_stack_push(vm, inst.data.push.value)) {
        fprintf(stderr, "Failed to push to stack: %u\n", inst.data.push.value);
        result = 139;
        goto defer;
      }
      break;

    case OP_CODE_POP:
      if (!vm_pop(vm, inst.data.pop.addr)) {
        fprintf(stderr, "Failed to pop from stack onto address: mem[%u]\n", inst.data.pop.addr);
        result = 139;
        goto defer;
      }
      break;

    case OP_CODE_ADD:
      if (!vm_add(vm)) {
        fprintf(stderr, "Failed to add elements from stack\n");
        result = 139;
        goto defer;
      }
      break;

    case OP_CODE_DUP: {
      si16 value;
      if (vm->stack.idx == 0) value = *(ui16*)vm->stack.buf;
      else value = *(si16*)&vm->stack.buf[(vm->stack.idx - sizeof(ui16))];
      if (!vm_stack_push(vm, value)) {
        fprintf(stderr, "Failed to push duplicate to stack: %u\n", value);
        result = 139;
        goto defer;
      }
    } break;

    case OP_CODE_SUB:
      if (!vm_sub(vm)) {
        fprintf(stderr, "Failed to subtract elements from stack\n");
        result = 139;
        goto defer;
      }
      break;

    case OP_CODE_MEM_LOAD:
      if (!vm_mem_load(vm)) {
        result = 139;
        goto defer;
      }
      break;

    case OP_CODE_MEM_SAVE:
      if (!vm_mem_save(vm)) {
        // fprintf(stderr, "Failed to save value\n", inst.data.save.value, inst.data.save.addr);
        result = 139;
        goto defer;
      }
      break;

    case OP_CODE_JMP:
      pc = inst.data.jmp.addr;
      break;

    case OP_CODE_JNZ: {
      si16 val = vm_stack_pop_si16(vm);
      if (val != 0) pc = inst.data.jmp.addr;
    } break;

    case OP_CODE_JZ: {
      si16 val = vm_stack_pop_si16(vm);
      if (val == 0) pc = inst.data.jmp.addr;
    } break;

    case OP_CODE_MEM_ALLOC:
      if (!vm_mem_alloc(vm)) {
        result = 139;
        goto defer;
      }
      break;

    case OP_CODE_MEM_FREE:
      if (!vm_mem_free(vm)) {
        result = 139;
        goto defer;
      }
      break;

    // case OP_CODE_SYSCALL:
    //   break;

    case OP_CODE_PU16: {
      ui16 val = vm_stack_pop_ui16(vm);
      printf("%"PRIu16, val);
      fflush(stdout);
    } break;

    case OP_CODE_PS16: {
      ui16 val = vm_stack_pop_ui16(vm);
      printf("%"PRIi16, val);
      fflush(stdout);
    } break;

    case OP_CODE_PCHAR: {
      si16 val = vm_stack_pop_si16(vm);
      char ch = (char)val;
      fputc(ch, stdout);
      fflush(stdout);
    } break;

    }
  }

  if (!vm_stack_is_empty(vm)) result = *(si16*)&vm->stack.buf[(vm->stack.idx == 0 ? 0 : (vm->stack.idx - 1))];
  else result = 0;

defer:
  return result;
}
