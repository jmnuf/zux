#include "nob.h"
#include <inttypes.h>
#include "thirdparty/dieq.h"

typedef enum: byte_t {
  OP_CODE_HALT, OP_CODE_RET, OP_CODE_QUIT,

  // Stack
  OP_CODE_PUSH, OP_CODE_DUP,
  OP_CODE_SWAP, OP_CODE_FORWARD_ROT,
  OP_CODE_BACKWARD_ROT,

  // Mathematics
  OP_CODE_ADD, OP_CODE_SUB,
  OP_CODE_MULT, OP_CODE_DIV,

  // Jumps
  OP_CODE_JMP, OP_CODE_JNZ, OP_CODE_JZ,
  OP_CODE_CALL,

  // Memory
  OP_CODE_MEM_ALLOC, OP_CODE_MEM_FREE,
  OP_CODE_MEM_LOAD, OP_CODE_MEM_SAVE,
  OP_CODE_MEM_COPY,

  // Printing
  OP_CODE_PU16, OP_CODE_PS16, OP_CODE_PCHAR,
  OP_CODE_PZSTR, OP_CODE_PPTR,
} Op_Code_Kind;

typedef struct {
  Op_Code_Kind kind;
  union {
    struct { si16 exit_code; } halt;
    struct { si16 value; } push;
    struct { ui16 addr; } jmp;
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
#define MACHINE_CALL_STACK_CAPACITY 256

struct VM_Stack {
  ui8 *start;
  uisz size;
  ui8 *offset;
};

typedef struct {
  // uisz pc;

  Dieq_Arena stack;
  Dieq_Memory memory;
  ui16 call_stack_count;
  ui16 call_stack[MACHINE_CALL_STACK_CAPACITY];

  ui8 buffer[MACHINE_MEMORY_CAPACITY];
} VMachine;

void vm_setup(VMachine *vm) {
  ui8 *stack_start = &vm->buffer[MACHINE_FRAM_MEMORY_CAPACITY];
  *vm = (VMachine) {
    .memory = {
      .start = vm->buffer,
      .end = vm->buffer + MACHINE_FRAM_MEMORY_CAPACITY,
      .head = NULL,
    },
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
  static size_t cached_index = 0;
  static size_t cached_count = 0;
  if (vm->stack.idx == cached_index) return cached_count;
  ui16 *buf = (ui16*)vm->stack.buf;
  uintptr_t item = (uintptr_t)&vm->stack.buf[vm->stack.idx];
  for (size_t i = 0; ; ++i) {
    uintptr_t p = (uintptr_t)&buf[i];
    if (p == item) {
      cached_index = vm->stack.idx;
      cached_count = i;
      return i;
    }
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
  si16 value = *(si16*)(&vm->stack.buf[vm->stack.idx]);
  return value;
}

bool vm_stack_push(VMachine *vm, si16 value) {
  if (vm->stack.cap <= vm->stack.idx) {
    fprintf(stderr, "[ERROR] Stack Overflow: Attempting to push into stack while full\n");
    return false;
  }
  si16 *ptr = dieq_arena_alloc(&vm->stack, sizeof(value));
  // In theory should never happen because of above check
  if (!ptr) {
    fprintf(stderr, "[ERROR] Stack Overflow: Attempting to push into stack but value doesn't fit\n");
    return false;
  }
  memcpy(ptr, &value, sizeof(value));
  return true;
}

bool vm_stack_swap(VMachine *vm) {
  if (vm_stack_count(vm) < 2) {
    fprintf(stderr, "[ERROR] Stack Underflow: Attempting to do swap with %zu elements in the stack\n", vm_stack_count(vm));
    return false;
  }
  si16 a = vm_stack_pop_si16(vm);
  si16 b = vm_stack_pop_si16(vm);
  if (!vm_stack_push(vm, a)) return false;
  if (!vm_stack_push(vm, b)) return false;
  return true;
}

bool vm_stack_drop(VMachine *vm) {
  vm_stack_pop_si16(vm);
  return true;
}

bool vm_add(VMachine *vm) {
  if (vm_stack_count(vm) < 2) return false;
  si16 b = vm_stack_pop_si16(vm);
  si16 a = vm_stack_pop_si16(vm);
  return vm_stack_push(vm, b + a);
}

bool vm_sub(VMachine *vm) {
  if (vm_stack_count(vm) < 2) return false;
  si16 b = vm_stack_pop_si16(vm);
  si16 a = vm_stack_pop_si16(vm);
  return vm_stack_push(vm, a - b);
}

bool vm_mult(VMachine *vm) {
  if (vm_stack_count(vm) < 2) return false;
  si16 b = vm_stack_pop_si16(vm);
  si16 a = vm_stack_pop_si16(vm);
  return vm_stack_push(vm, a * b);
}

bool vm_div(VMachine *vm) {
  if (vm_stack_count(vm) < 2) return false;
  si16 b = vm_stack_pop_si16(vm);
  si16 a = vm_stack_pop_si16(vm);
  return vm_stack_push(vm, a / b);
}

bool vm_mem_load(VMachine *vm) {
  if (vm_stack_is_empty(vm)) {
    fprintf(stderr, "[ERROR] Failed to load value: Stack is empty expected memory pointer\n");
    return false;
  }
  ui16 addr = vm_stack_pop_ui16(vm);
  si16 value = *(si16*)((ui8*)vm->memory.start + addr);
  return vm_stack_push(vm, value);
}

bool vm_mem_save(VMachine *vm) {
  if (vm_stack_count(vm) < 2) {
    fprintf(stderr, "[ERROR] Failed to save value: Stack has too little elements (%zu) expected 2\n", vm_stack_count(vm));
    return false;
  }
  si16 value = vm_stack_pop_si16(vm);
  ui16 addr = vm_stack_pop_ui16(vm);
  if (addr == 0) {
    fprintf(stderr, "[ERROR] Failed to save value: Attempting to save onto a null ptr (0)\n");
    return false;
  }
  ui8 *start = (ui8*)vm->memory.start;
  si16 *ptr = (si16*)&start[addr];
  *ptr = value;
  return true;
}

bool vm_mem_alloc(VMachine *vm) {
  if (vm_stack_is_empty(vm)) {
    fprintf(stderr, "[ERROR] Failed to alloc: Missing to provide count\n");
    return false;
  }
  ui16 count = vm_stack_pop_ui16(vm);
  count += count % sizeof(ui16);
  void *ptr = dieq_mem_alloc(&vm->memory, count);
  if (ptr == NULL) return vm_stack_push(vm, 0);
  ui16 addr = (ui16)(ptr - vm->memory.start);
  return vm_stack_push(vm, addr);
}

bool vm_mem_free(VMachine *vm) {
  if (vm_stack_is_empty(vm)) {
    fprintf(stderr, "[ERROR] Failed to free: Missing to provide pointer in stack\n");
    return false;
  }
  ui16 addr = vm_stack_pop_ui16(vm);
  if (addr == 0) return true;
  void *ptr = ((ui8*)vm->memory.start + addr);
  dieq_mem_free(&vm->memory, ptr);
  return true;
}

const char *vm_opcode_name(Op_Code_Kind kind) {
  switch (kind) {
  case OP_CODE_HALT:
    return "OP_CODE_HALT";
  case OP_CODE_QUIT:
    return "OP_CODE_QUIT";
  case OP_CODE_RET:
    return "OP_CODE_RET";
  case OP_CODE_PUSH:
    return "OP_CODE_PUSH";
  case OP_CODE_DUP:
    return "OP_CODE_DUP";
  case OP_CODE_SWAP:
    return "OP_CODE_SWAP";
  case OP_CODE_FORWARD_ROT:
    return "OP_CODE_FORWARD_ROT";
  case OP_CODE_BACKWARD_ROT:
    return "OP_CODE_BACKWARD_ROT";
  case OP_CODE_ADD:
    return "OP_CODE_ADD";
  case OP_CODE_SUB:
    return "OP_CODE_SUB";
  case OP_CODE_MULT:
    return "OP_CODE_MULT";
  case OP_CODE_DIV:
    return "OP_CODE_DIV";
  case OP_CODE_JMP:
    return "OP_CODE_JMP";
  case OP_CODE_JNZ:
    return "OP_CODE_JNZ";
  case OP_CODE_JZ:
    return "OP_CODE_JZ";
  case OP_CODE_CALL:
    return "OP_CODE_CALL";
  case OP_CODE_MEM_ALLOC:
    return "OP_CODE_MEM_ALLOC";
  case OP_CODE_MEM_FREE:
    return "OP_CODE_MEM_FREE";
  case OP_CODE_MEM_LOAD:
    return "OP_CODE_MEM_LOAD";
  case OP_CODE_MEM_SAVE:
    return "OP_CODE_MEM_SAVE";
  case OP_CODE_MEM_COPY:
    return "OP_CODE_MEM_COPY";
  case OP_CODE_PU16:
    return "OP_CODE_PU16";
  case OP_CODE_PS16:
    return "OP_CODE_PS16";
  case OP_CODE_PCHAR:
    return "OP_CODE_PCHAR";
  case OP_CODE_PZSTR:
    return "OP_CODE_PZSTR";
  case OP_CODE_PPTR:
    return "OP_CODE_PPTR";
  }

  return "INVALID_OP_CODE";
}

si16 vm_exec(VMachine *vm, const Op_Code *ops, uisz ops_count) {
  si16 result = 0;
  ui32 pc = 0;

  while (pc < ops_count) {
    const Op_Code inst = ops[pc++];

    switch (inst.kind) {
    case OP_CODE_QUIT:
      if (vm_stack_is_empty(vm)) {
        result = 0;
      } else {
        result = vm_stack_pop_ui16(vm);
      }
      goto defer;

    case OP_CODE_HALT:
      result = inst.data.halt.exit_code;
      printf("[HALT] si16 Stack[%zu] = {", vm_stack_count(vm));
      while (vm->stack.idx != 0) {
        si16 value = vm_stack_pop_si16(vm);
        printf(" %d,", value);
      }
      printf(" }\n");
      goto defer;

    case OP_CODE_RET:
      if (vm->call_stack_count == 0) {
        fprintf(stderr, "[ERROR] Failed to find return address in call stack. How did we get here?\n");
        return false;
      }
      pc = (vm->call_stack_count--, vm->call_stack[vm->call_stack_count]);
      break;

    case OP_CODE_PUSH:
      if (!vm_stack_push(vm, inst.data.push.value)) {
        fprintf(stderr, "Failed to push to stack: %u\n", inst.data.push.value);
        result = 139;
        goto defer;
      }
      break;

    case OP_CODE_DUP: {
      si16 value = vm_stack_pop_si16(vm);
      if (!vm_stack_push(vm, value) | !vm_stack_push(vm, value)) {
        fprintf(stderr, "Failed to push duplicate to stack: %u\n", value);
        result = 139;
        goto defer;
      }
    } break;

    case OP_CODE_SWAP: {
      if (!vm_stack_swap(vm)) {
        result = 3;
        goto defer;
      }
    } break;

    // [ a, b, c ] -> [ c, a, b ]
    case OP_CODE_FORWARD_ROT: {
      if (vm_stack_count(vm) < 3) {
        result = 3;
        goto defer;
      }
      si16 c = vm_stack_pop_si16(vm);
      si16 b = vm_stack_pop_si16(vm);
      si16 a = vm_stack_pop_si16(vm);
      vm_stack_push(vm, b);
      vm_stack_push(vm, a);
      vm_stack_push(vm, c);
    } break;

    // [ a, b, c ] -> [ b, c, a ]
    case OP_CODE_BACKWARD_ROT: {
      if (vm_stack_count(vm) < 3) {
        result = 3;
        goto defer;
      }
      si16 c = vm_stack_pop_si16(vm);
      si16 b = vm_stack_pop_si16(vm);
      si16 a = vm_stack_pop_si16(vm);
      vm_stack_push(vm, b);
      vm_stack_push(vm, c);
      vm_stack_push(vm, a);
    } break;

    case OP_CODE_ADD:
      if (!vm_add(vm)) {
        fprintf(stderr, "Failed to add elements from stack\n");
        result = 139;
        goto defer;
      }
      break;

    case OP_CODE_SUB:
      if (!vm_sub(vm)) {
        fprintf(stderr, "Failed to subtract elements from stack\n");
        result = 139;
        goto defer;
      }
      break;

    case OP_CODE_MULT:
      if (!vm_mult(vm)) {
        fprintf(stderr, "Failed to add elements from stack\n");
        result = 139;
        goto defer;
      }
      break;

    case OP_CODE_DIV:
      if (!vm_div(vm)) {
        fprintf(stderr, "Failed to add elements from stack\n");
        result = 139;
        goto defer;
      }
      break;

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

    case OP_CODE_MEM_LOAD:
      if (!vm_mem_load(vm)) {
        result = 139;
        goto defer;
      }
      break;

    case OP_CODE_MEM_SAVE:
      if (!vm_mem_save(vm)) {
        result = 139;
        goto defer;
      }
      break;

    case OP_CODE_MEM_COPY: {
      if (vm_stack_count(vm) < 3) nob_return_defer(3);
      ui16 src_addr = vm_stack_pop_ui16(vm);
      ui16 dst_addr = vm_stack_pop_ui16(vm);
      uisz count    = (uisz)vm_stack_pop_ui16(vm);
      ui8 *src      = ((ui8*)vm->memory.start + src_addr);
      ui8 *dst      = ((ui8*)vm->memory.start + dst_addr);
      memcpy(dst, src, count);
      vm_stack_push(vm, dst_addr);
    } break;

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

    case OP_CODE_CALL: {
      if (vm->call_stack_count == MACHINE_CALL_STACK_CAPACITY) {
        result = 3;
        goto defer;
      }
      vm->call_stack[vm->call_stack_count++] = pc;
      pc = inst.data.jmp.addr;
    } break;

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

    case OP_CODE_PZSTR: {
      ui16 addr = vm_stack_pop_ui16(vm);
      const char *zstr = (const char*)((ui8*)vm->memory.start + addr);
      fputs(zstr, stdout);
    } break;

    case OP_CODE_PPTR: {
      ui16 addr = vm_stack_pop_ui16(vm);
      printf("0x%05x", addr);
    } break;
    }
  }

  if (!vm_stack_is_empty(vm)) result = *(si16*)&vm->stack.buf[(vm->stack.idx == 0 ? 0 : (vm->stack.idx - 1))];
  else result = 0;

defer:
  return result;
}
