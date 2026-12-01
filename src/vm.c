#include <inttypes.h>

typedef enum: byte_t {
  OP_CODE_HALT, OP_CODE_RET,
  OP_CODE_PUSH, OP_CODE_POP,
  OP_CODE_DUP,
  OP_CODE_ADD, OP_CODE_SUB,
  // OP_CODE_MULT, OP_CODE_DIV,
  OP_CODE_LOAD, OP_CODE_SAVE,
  OP_CODE_JMP, OP_CODE_JNZ, OP_CODE_JZ,
  OP_CODE_MEM_ALLOC,
  // OP_CODE_MEM_FREE,
  // OP_CODE_SYSCALL,
  OP_CODE_PU16, OP_CODE_PS16, OP_CODE_PCHAR,
} Op_Code_Kind;

typedef struct {
  Op_Code_Kind kind;
  union {
    struct { si16 exit_code; } halt;
    struct { si16 value; } push;
    struct { ui16 addr; } pop;
    struct { ui16 addr; } load;
    struct { ui16 addr; } jmp;
    struct { ui16 addr; si16 value; } save;
    struct { ui16 count; } mem_alloc;
    // struct { ui8 cmd; ui16 args[4]; } syscall;
  } data;
} Op_Code;

typedef struct {
  Op_Code *items;
  uisz len, cap;
} Ops;

#ifndef MACHINE_MEMORY_CAPACITY
#    define MACHINE_MEMORY_CAPACITY (1024*4)
#endif// MACHINE_MEMORY_CAPACITY

struct VM_Stack {
  ui8 *start;
  uisz size;
  ui8 *offset;
};

struct VM_Memory {
  ui8 *start;
  uisz size;
  ui8 *offset;
};

typedef struct {
  // uisz pc;

  struct VM_Stack stack;
  struct VM_Memory memory;

  ui8 buffer[MACHINE_MEMORY_CAPACITY];
} VMachine;

void vm_setup(VMachine *vm) {
  uisz stack_size = MACHINE_MEMORY_CAPACITY/4;
  ui8 *start = &vm->buffer[stack_size];
  *vm = (VMachine) {
    .stack = {
      .start = start,
      .size = stack_size,
      .offset = start,
    },
    .memory = {
      .start = start,
      .size = MACHINE_MEMORY_CAPACITY - stack_size,
      .offset = start,
    },
  };
}

VMachine *vm_new() {
  VMachine *vm = (VMachine*)malloc(sizeof(*vm));
  if (!vm) return NULL;
  vm_setup(vm);
  return vm;
}

static inline uisz vm_stack_count(VMachine *vm) {
  return vm->stack.start - vm->stack.offset;
}

uisz vm_stack_capacity(VMachine *vm) {
  return vm->stack.start - (vm->buffer + sizeof(si16));
}

bool vm_stack_is_empty(VMachine *vm) {
  if (vm_stack_count(vm) > 0) return false;
  return true;
}

ui16 vm_stack_pop_ui16(VMachine *vm) {
  if (vm_stack_is_empty(vm)) return *(((ui16*)vm->stack.offset) - 1); // Return garbage if empty
  ui16 value = *(ui16*)vm->stack.offset;
  vm->stack.offset += sizeof(ui16);
  return value;
}

si16 vm_stack_pop_si16(VMachine *vm) {
  if (vm_stack_is_empty(vm)) return *(((si16*)vm->stack.offset) - 1); // Return garbage if empty
  si16 value = *(si16*)vm->stack.offset;
  vm->stack.offset += sizeof(si16);
  return value;
}

bool vm_push(VMachine *vm, si16 value) {
  if ((vm_stack_capacity(vm) - vm_stack_count(vm)) == 0) return false;
  vm->stack.offset -= sizeof(value);
  memcpy(vm->stack.offset, &value, sizeof(value));
  return true;
}

bool vm_pop(VMachine *vm, ui16 addr) {
  if (vm_stack_count(vm) == 0) return false;
  if (addr == 0) return false;
  if (addr >= (uisz)(vm->memory.offset - vm->buffer) || addr < (uisz)(vm->stack.offset - vm->buffer)) return false;
  si16 *ptr = (si16*)&vm->buffer[addr];
  *ptr = vm_stack_pop_si16(vm);
  return true;
}

bool vm_add(VMachine *vm) {
  if (vm_stack_count(vm) < 2) return false;
  si16 a = vm_stack_pop_si16(vm);
  si16 b = vm_stack_pop_si16(vm);
  return vm_push(vm, a + b);
}

bool vm_sub(VMachine *vm) {
  if (vm_stack_count(vm) < 2) return false;
  si16 a = vm_stack_pop_si16(vm);
  si16 b = vm_stack_pop_si16(vm);
  return vm_push(vm, a - b);
}

bool vm_load(VMachine *vm, ui16 addr) {
  if (addr == 0) return false;
  if (addr >= (uisz)(vm->memory.offset - vm->buffer) || addr < (uisz)(vm->stack.offset - vm->buffer)) return false;
  si16 value = *(si16*)&vm->buffer[addr];
  return vm_push(vm, value);
}

bool vm_save(VMachine *vm, ui16 addr, si16 value) {
  if (addr == 0) return false;
  if (addr >= (uisz)(vm->memory.offset - vm->buffer) || addr < (uisz)(vm->stack.offset - vm->buffer)) return false;
  si16 *ptr = (si16*)&vm->buffer[addr];
  *ptr = value;
  return true;
}

bool vm_mem_alloc(VMachine *vm, ui16 count) {
  uisz addr = (uisz)(vm->memory.offset - vm->memory.start);
  if (addr >= vm->memory.size) return vm_push(vm, 0);
  if (addr < sizeof(ui16)) return false;
  vm->memory.offset += count;
  return vm_push(vm, addr);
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
      goto defer;

    case OP_CODE_RET:
      if (vm_stack_is_empty(vm)) {
        fprintf(stderr, "Unable to do return, the stack is empty. Missing return address\n");
        return false;
      }
      result = vm_stack_pop_ui16(vm);
      goto defer;

    case OP_CODE_PUSH:
      if (!vm_push(vm, inst.data.push.value)) {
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
      si16 value = *(si16*)vm->stack.offset;
      if (!vm_push(vm, value)) {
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

    case OP_CODE_LOAD:
      if (!vm_load(vm, inst.data.load.addr)) {
        fprintf(stderr, "Failed to load value in addr(%u) to stack\n", inst.data.load.addr);
        result = 139;
        goto defer;
      }
      break;

    case OP_CODE_SAVE:
      if (!vm_save(vm, inst.data.save.addr, inst.data.save.value)) {
        fprintf(stderr, "Failed to save value(%u) into addr(%u)\n", inst.data.save.value, inst.data.save.addr);
        result = 139;
        goto defer;
      }
      break;

    case OP_CODE_JMP:
      pc = inst.data.jmp.addr;
      break;

    case OP_CODE_JNZ: {
      ui16 val = vm_stack_pop_ui16(vm);
      if (val != 0) pc = inst.data.jmp.addr;
    } break;

    case OP_CODE_JZ: {
      ui16 val = vm_stack_pop_ui16(vm);
      if (val == 0) pc = inst.data.jmp.addr;
    } break;

    case OP_CODE_MEM_ALLOC:
      if (!vm_mem_alloc(vm, inst.data.mem_alloc.count)) {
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

  if (!vm_stack_is_empty(vm)) result = *(si16*)vm->stack.offset;
  else result = 0;

defer:
  return result;
}
