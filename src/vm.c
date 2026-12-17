#define NOB_UNSTRIP_PREFIX
#include "nob.h"

#include <sys/stat.h>
#include <fcntl.h>
#include <inttypes.h>
#include <errno.h>
#include <string.h>

#ifdef _MSC_VER
#include <BaseTsd.h>
typedef SSIZE_T ssize_t;
#define close(fd) _close(fd)
#endif

#include "thirdparty/dieq.h"
#include "lexer.h"
#include "vm-types.h"

void vm_setup(VMachine *vm, si16 argc, char **argv) {
  ui8 *stack_start = &vm->buffer[MACHINE_FRAM_MEMORY_CAPACITY];
  *vm = (VMachine) {
    .memory = {
      .start = vm->buffer,
      .end = vm->buffer + MACHINE_FRAM_MEMORY_CAPACITY,
      .head = NULL,
    },
  };
  dieq_arena_init_from_buffer(&vm->stack, stack_start, MACHINE_STACK_MEMORY_CAPACITY);

  // TODO: IDK if we really should be allocating into the VM's memory capacity
  //     but I really don't got a better idea for the sake of making the pointers
  //     make sense when used in the program. There might be cooler way, IDK.
  // fprintf(stderr, "[DEBUG] Allocating %zu bytes upfront for argv\n", (size_t)argc*sizeof(ui16));
  char **vm_argv = dieq_mem_alloc(&vm->memory, argc*sizeof(ui16));
  for (si16 i = 0; i < argc; ++i) {
    size_t len = strlen(argv[i]);
    if (len > UI16_MAX) len = UI16_MAX-2;
    void *ptr = dieq_mem_alloc(&vm->memory, len+1);
    vm_argv[i] = dieq_mem_cpy(ptr, argv[i], len+1);
  }
  vm->argc = argc;
  vm->argv = vm_argv;
}

VMachine *vm_new(si16 argc, char **argv) {
  VMachine *vm = (VMachine*)malloc(sizeof(*vm));
  if (!vm) return NULL;
  vm_setup(vm, argc, argv);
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

ui8 *vm_stack_peek(VMachine *vm) {
  if (vm_stack_is_empty(vm)) return NULL;
  size_t idx = vm->stack.idx - sizeof(si16);
  ui8 *buf = &vm->stack.buf[idx];
  return buf;
}

ui16 vm_stack_pop_ui16(VMachine *vm) {
  void *buf;
  if (vm_stack_is_empty(vm)) {
    // Return garbage if empty
    buf = vm->stack.buf - 1;
  } else {
    vm->stack.idx -= sizeof(si16);
    buf = &vm->stack.buf[vm->stack.idx];
  }
  ui16 value;
  memcpy(&value, buf, sizeof(ui16));
  return value;
}

si16 vm_stack_pop_si16(VMachine *vm) {
  void *buf;
  if (vm_stack_is_empty(vm)) {
    // Return garbage if empty
    buf = vm->stack.buf - 1;
  } else {
    vm->stack.idx -= sizeof(si16);
    buf = &vm->stack.buf[vm->stack.idx];
  }
  si16 value;
  memcpy(&value, buf, sizeof(si16));
  return value;
}

char vm_stack_pop_char(VMachine *vm) {
  return (char)vm_stack_pop_si16(vm);
}

ui8 *vm_stack_pop_ptr(VMachine *vm) {
  ui16 addr = vm_stack_pop_ui16(vm);
  ui8 *buf = (ui8*)vm->memory.start + addr;
  return buf;
}

char *vm_stack_pop_zstr(VMachine *vm) {
  return (char*)vm_stack_pop_ptr(vm);
}

bool vm_stack_push(VMachine *vm, void *value) {
  if (vm->stack.cap <= vm->stack.idx) {
    fprintf(stderr, "[ERROR] Stack Overflow: Attempting to push into stack while full\n");
    return false;
  }
  void *ptr = dieq_arena_alloc(&vm->stack, sizeof(ui16));
  // In theory should never happen because of above check
  if (!ptr) {
    fprintf(stderr, "[ERROR] Stack Overflow: Attempting to push into stack but value doesn't fit\n");
    return false;
  }
  memcpy(ptr, value, sizeof(ui16));
  return true;
}

bool vm_stack_push_si16(VMachine *vm, si16 value) {
  return vm_stack_push(vm, &value);
}
bool vm_stack_push_ui16(VMachine *vm, ui16 value) {
  return vm_stack_push(vm, &value);
}

bool vm_stack_swap(VMachine *vm) {
  if (vm_stack_count(vm) < 2) {
    fprintf(stderr, "[ERROR] Stack Underflow: Attempting to do swap with %zu elements in the stack\n", vm_stack_count(vm));
    return false;
  }
  si16 a = vm_stack_pop_si16(vm);
  si16 b = vm_stack_pop_si16(vm);
  if (!vm_stack_push(vm, &a)) return false;
  if (!vm_stack_push(vm, &b)) return false;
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
  return vm_stack_push_si16(vm, a+b);
}

bool vm_sub(VMachine *vm) {
  if (vm_stack_count(vm) < 2) return false;
  si16 b = vm_stack_pop_si16(vm);
  si16 a = vm_stack_pop_si16(vm);
  return vm_stack_push_si16(vm, a-b);
}

bool vm_mult(VMachine *vm) {
  if (vm_stack_count(vm) < 2) return false;
  si16 b = vm_stack_pop_si16(vm);
  si16 a = vm_stack_pop_si16(vm);
  return vm_stack_push_si16(vm, a*b);
}

bool vm_div(VMachine *vm) {
  if (vm_stack_count(vm) < 2) return false;
  si16 b = vm_stack_pop_si16(vm);
  si16 a = vm_stack_pop_si16(vm);
  return vm_stack_push_si16(vm, a/b);
}

bool vm_mem_load(VMachine *vm) {
  if (vm_stack_is_empty(vm)) {
    fprintf(stderr, "[ERROR] Failed to load value: Stack is empty expected memory pointer\n");
    return false;
  }
  ui16 addr = vm_stack_pop_ui16(vm);
  si16 value;
  memcpy(&value, (ui8*)vm->memory.start+addr, sizeof(value));
  return vm_stack_push_si16(vm, value);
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
  ui8 *ptr = &start[addr];
  memcpy(ptr, &value, sizeof(ui16));
  return true;
}

bool vm_mem_alloc(VMachine *vm) {
  if (vm_stack_is_empty(vm)) {
    fprintf(stderr, "[ERROR] Failed to alloc: Missing to provide count\n");
    return false;
  }
  ui16 count = vm_stack_pop_ui16(vm);
  count += count % sizeof(ui16);
  ui8 *ptr = dieq_mem_alloc(&vm->memory, count);
  if (ptr == NULL) return vm_stack_push_si16(vm, 0);
  ui16 addr = (ui16)(ptr - (ui8*)vm->memory.start);
  return vm_stack_push(vm, &addr);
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
  case OP_CODE_DUP2:
    return "OP_CODE_DUP2";
  case OP_CODE_SWAP:
    return "OP_CODE_SWAP";
  case OP_CODE_FORWARD_ROT:
    return "OP_CODE_FORWARD_ROT";
  case OP_CODE_BACKWARD_ROT:
    return "OP_CODE_BACKWARD_ROT";
  case OP_CODE_DROP:
    return "OP_CODE_DROP";
  case OP_CODE_DROP2:
    return "OP_CODE_DROP2";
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
  case OP_CODE_MEM_LOAD_UI8:
    return "OP_CODE_MEM_LOAD_UI8";
  case OP_CODE_MEM_LOAD_SI8:
    return "OP_CODE_MEM_LOAD_SI8";
  case OP_CODE_MEM_SAVE:
    return "OP_CODE_MEM_SAVE";
  case OP_CODE_MEM_SAVE_UI8:
    return "OP_CODE_MEM_SAVE_UI8";
  case OP_CODE_MEM_SAVE_SI8:
    return "OP_CODE_MEM_SAVE_SI8";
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
  case OP_CODE_PRINT_ERROR_MESSAGE:
    return "OP_CODE_PRINT_ERROR_MESSAGE";
  case OP_CODE_PBUF:
    return "OP_CODE_PBUF";
  case OP_CODE_FILE_OPEN:
    return "OP_CODE_FILE_OPEN";
  case OP_CODE_FILE_CLOSE:
    return "OP_CODE_FILE_CLOSE";
  case OP_CODE_FILE_WRITE:
    return "OP_CODE_FILE_WRITE";
  case OP_CODE_FILE_PUT_CHAR:
    return "OP_CODE_FILE_PUT_CHAR";
  case OP_CODE_FILE_PUT_ZSTR:
    return "OP_CODE_FILE_PUT_ZSTR";
  case OP_CODE_FILE_READ:
    return "OP_CODE_FILE_READ";
  case OP_CODE_FILE_GET_CHAR:
    return "OP_CODE_FILE_GET_CHAR";
  case OP_CODE_FILE_SIZE:
    return "OP_CODE_FILE_SIZE";
  case OP_CODE_LOAD_ARG:
    return "OP_CODE_LOAD_ARG";
  case OP_CODE_LOAD_ARG_COUNT:
    return "OP_CODE_LOAD_ARG_COUNT";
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

    case OP_CODE_HALT: {
      printf("[HALT] si16 Stack[%zu] = {", vm_stack_count(vm));
      size_t idx = 0;
      si16 *buf = (si16*)vm->stack.buf;
      while (idx*sizeof(*buf) < vm->stack.idx) {
        si16 value = buf[idx++];
        printf(" "SI16_Fmt",", value);
      }
      printf(" }\n");
      nob_return_defer(inst.data.halt.exit_code);
    } break;

    case OP_CODE_RET:
      if (vm->call_stack_count == 0) {
        fprintf(stderr, "[ERROR] Failed to find return address in call stack. How did we get here?\n");
        return false;
      }
      pc = (vm->call_stack_count--, vm->call_stack[vm->call_stack_count]);
      break;

    case OP_CODE_PUSH:
      if (!vm_stack_push(vm, (void*)&inst.data.push.value)) {
        fprintf(stderr, "Failed to push to stack: %u\n", inst.data.push.value);
        result = 139;
        goto defer;
      }
      break;

    case OP_CODE_DUP: {
      ui8 *ref = vm_stack_peek(vm);
      if (!vm_stack_push(vm, ref)) {
        ui16 value;
        memcpy(&value, ref, sizeof(value));
        fprintf(stderr, "Failed to push duplicate to stack: %u\n", value);
        nob_return_defer(139);
      }
    } break;

    case OP_CODE_DUP2: {
      if (vm_stack_count(vm) < 2) {
        fprintf(stderr, "dup2 instruction expected 2 items on the stack but the stack has %zu items\n", vm_stack_count(vm));
        nob_return_defer(3);
      }
      uisz idx = vm->stack.idx - sizeof(ui16)*2;
      ui16 *items = (ui16*)&vm->stack.buf[idx];
      if (!vm_stack_push(vm, &items[0])) nob_return_defer(132);
      if (!vm_stack_push(vm, &items[1])) nob_return_defer(132);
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
      vm_stack_push(vm, &c);
      vm_stack_push(vm, &a);
      vm_stack_push(vm, &b);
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
      vm_stack_push(vm, &b);
      vm_stack_push(vm, &c);
      vm_stack_push(vm, &a);
    } break;

    case OP_CODE_DROP:
      vm_stack_drop(vm);
      break;

    case OP_CODE_DROP2:
      vm_stack_drop(vm);
      vm_stack_drop(vm);
      break;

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
        fprintf(stderr, "Failed to multiply elements from stack\n");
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

    case OP_CODE_MEM_LOAD_UI8: {
      if (vm_stack_is_empty(vm)) {
        fprintf(stderr, "Load unsigned 8 bit integer instruction expected an pointer but the stack is empty.\n");
        nob_return_defer(3);
      }
      ui8 *ptr = vm_stack_pop_ptr(vm);
      ui8  val = *ptr;
      if (!vm_stack_push_ui16(vm, val)) nob_return_defer(132);
    } break;

    case OP_CODE_MEM_LOAD_SI8: {
      if (vm_stack_is_empty(vm)) {
        fprintf(stderr, "Load signed 8 bit integer instruction expected an pointer but the stack is empty.\n");
        nob_return_defer(3);
      }
      si8 *ptr = (si8*)vm_stack_pop_ptr(vm);
      si8  val = *ptr;
      if (!vm_stack_push_si16(vm, val)) nob_return_defer(132);
    } break;

    case OP_CODE_MEM_SAVE:
      if (!vm_mem_save(vm)) {
        result = 139;
        goto defer;
      }
      break;

    case OP_CODE_MEM_SAVE_UI8: {
      if (vm_stack_count(vm) < 2) {
        fprintf(stderr, "Save unsigned 8bit integer instruction expected an pointer but the stack is empty.\n");
        nob_return_defer(3);
      }
      ui8  value = (ui8)vm_stack_pop_ui16(vm);
      ui16 addr  = vm_stack_pop_ui16(vm);
      if (addr == 0) {
        fprintf(stderr, "Attempting to save value onto null pointer\n");
        nob_return_defer(139);
      }
      ui8 *ptr = (ui8*)vm->memory.start + addr;
      ptr[0] = value;
    } break;

    case OP_CODE_MEM_SAVE_SI8: {
      if (vm_stack_count(vm) < 2) {
        fprintf(stderr, "Save signed 8bit integer instruction expected an pointer but the stack is empty.\n");
        nob_return_defer(3);
      }
      si8  value = (si8)vm_stack_pop_si16(vm);
      ui16 addr  = vm_stack_pop_ui16(vm);
      if (addr == 0) {
        fprintf(stderr, "Attempting to save value onto null pointer\n");
        nob_return_defer(139);
      }
      si8 *ptr = (si8*)((ui8*)vm->memory.start + addr);
      ptr[0] = value;
    } break;

    case OP_CODE_MEM_COPY: {
      if (vm_stack_count(vm) < 3) nob_return_defer(3);
      ui8 *src = vm_stack_pop_ptr(vm);
      ui16 dst_addr = vm_stack_pop_ui16(vm);
      ui16 count = vm_stack_pop_ui16(vm);

      ui8 *dst = (ui8*)vm->memory.start + dst_addr;
      memcpy(dst, src, count);
      vm_stack_push(vm, &dst_addr);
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
      printf(UI16_Fmt, val);
      fflush(stdout);
    } break;

    case OP_CODE_PS16: {
      si16 val = vm_stack_pop_si16(vm);
      printf(SI16_Fmt, val);
      fflush(stdout);
    } break;

    case OP_CODE_PCHAR: {
      char ch = vm_stack_pop_char(vm);
      fputc(ch, stdout);
      fflush(stdout);
    } break;

    case OP_CODE_PZSTR: {
      const char *zstr = vm_stack_pop_zstr(vm);
      fputs(zstr, stdout);
    } break;

    case OP_CODE_PPTR: {
      ui16 addr = vm_stack_pop_ui16(vm);
      printf("0x%05x", addr);
    } break;

    case OP_CODE_PRINT_ERROR_MESSAGE: {
      if (vm_stack_is_empty(vm)) {
        fprintf(stderr, "Print error message instruction expected an error number but the stack is empty.\n");
        nob_return_defer(3);
      }
      int err = (int)vm_stack_pop_ui16(vm);
      const char *message = strerror(err);
      printf("ERROR(%d): %s\n", err, message);
    } break;

    // [ buf, buf_size ] -> [ ]
    case OP_CODE_PBUF: {
      if (vm_stack_count(vm) < 2) {
        fprintf(stderr, "Print buffer instruction expected 2 elements but the stack has %zu.\n", vm_stack_count(vm));
        nob_return_defer(3);
      }
      ui16 buf_size = vm_stack_pop_ui16(vm);
      ui8 *buf      = vm_stack_pop_ptr(vm);
      Ciao_Vista v  = ciao_sv_from_parts((const char*)buf, buf_size);
      printf(SV_Fmt, Vista_Arg(v));
    } break;

    case OP_CODE_LOAD_ARG_COUNT: {
      if (!vm_stack_push(vm, &vm->argc)) nob_return_defer(132);
    } break;

    case OP_CODE_LOAD_ARG: {
      if (vm_stack_is_empty(vm)) {
        fprintf(stderr, "Load program argument instruction expected an index but the stack is empty.\n");
        nob_return_defer(3);
      }
      ui16 index = vm_stack_pop_ui16(vm);
      if (index >= (ui16)vm->argc) {
        fprintf(stderr, "Index provided for argv is too large. Attempting to read arg "UI16_Fmt" but there's only "UI16_Fmt" args\n", index, vm->argc);
        nob_return_defer(132);
      }
      ui8 *arg   = (ui8*)vm->argv[index];
      ui8 *mem   = (ui8*)vm->memory.start;
      ui16 addr  = (ui16)(arg - mem);
      if (!vm_stack_push(vm, &addr)) nob_return_defer(132);
    } break;

    // [ file_path_zstr ] -> [ fd, errno ]
    case OP_CODE_FILE_OPEN: {
      if (vm_stack_is_empty(vm)) {
        fprintf(stderr, "File open instruction expected a zstr ptr but the stack is empty.\n");
        nob_return_defer(3);
      }
      ui16 addr = vm_stack_pop_ui16(vm);
      const char *zstr = (const char*)((ui8*)vm->memory.start + addr);
      int oflag = O_RDWR;
      switch(inst.data.file_open.perm) {
      case FOPEN_PERM_READ_WRITE:
        oflag = O_RDWR | O_CREAT;
        break;
      case FOPEN_PERM_READ:
        oflag = O_RDONLY;
        break;
      case FOPEN_PERM_WRITE:
        oflag = O_WRONLY | O_CREAT;
        break;
      }
      int fd = open(zstr, oflag, 0666);
      ui16 err = 0;
      if (fd < 0) {
        err = (ui16)errno;
      }
      if (fd >= UI16_MAX) {
        err = (ui16)ENFILE;
        close(fd);
      }
      ui16 vfd = (ui16)fd;
      if (!vm_stack_push(vm, &vfd)) nob_return_defer(132);
      if (!vm_stack_push(vm, &err)) nob_return_defer(132);
    } break;

    case OP_CODE_FILE_CLOSE: {
      if (vm_stack_is_empty(vm)) {
        fprintf(stderr, "File close instruction expected a file id but the stack is empty.\n");
        nob_return_defer(3);
      }
      int fd = (int)vm_stack_pop_ui16(vm);
      close(fd);
    } break;

    // [ fd, buf, buf_len ] -> [ fd, err ]
    case OP_CODE_FILE_WRITE: {
      if (vm_stack_count(vm) < 3) {
        fprintf(stderr, "File write instruction expected 3 elements but there's only: %zu.\n", vm_stack_count(vm));
        nob_return_defer(3);
      }
      ui16 count = vm_stack_pop_ui16(vm);
      ui16 addr  = vm_stack_pop_ui16(vm);
      ui16 vfd   = vm_stack_pop_ui16(vm);

      int fd = (int)vfd;
      ui8 *buf = (ui8*)vm->memory.start + addr;

      ssize_t e_or_n = write(fd, buf, count);
      if (e_or_n < 0) {
        ui16 err = (ui16)errno;
        if (!vm_stack_push(vm, &vfd)) nob_return_defer(132);
        if (!vm_stack_push(vm, &err)) nob_return_defer(132);
      } else {
        if (!vm_stack_push(vm, &vfd)) nob_return_defer(132);
        if (!vm_stack_push_si16(vm, 0))  nob_return_defer(132);
      }
    } break;

    case OP_CODE_FILE_PUT_CHAR: {
      if (vm_stack_count(vm) < 2) {
        fprintf(stderr, "File put char instruction expected 2 elements but there's only: %zu.\n", vm_stack_count(vm));
        nob_return_defer(3);
      }
      char chr   = vm_stack_pop_char(vm);
      ui16 vfd   = vm_stack_pop_ui16(vm);

      int fd = (int)vfd;
      ssize_t e_or_n = write(fd, &chr, 1);
      if (e_or_n < 0) {
        ui16 err = (ui16)errno;
        if (!vm_stack_push(vm, &vfd)) nob_return_defer(132);
        if (!vm_stack_push(vm, &err)) nob_return_defer(132);
      } else {
        if (!vm_stack_push(vm, &vfd))   nob_return_defer(132);
        if (!vm_stack_push_si16(vm, 0)) nob_return_defer(132);
      }
    } break;

    case OP_CODE_FILE_PUT_ZSTR: {
      if (vm_stack_count(vm) < 2) {
        fprintf(stderr, "File put zstring instruction expected 2 elements but there's only: %zu.\n", vm_stack_count(vm));
        nob_return_defer(3);
      }
      const char *zstr = vm_stack_pop_zstr(vm);
      ui16 vfd = vm_stack_pop_ui16(vm);

      int fd = (int)vfd;
      size_t len = strlen(zstr);
      ssize_t e_or_n = write(fd, zstr, len);
      if (e_or_n < 0) {
        ui16 err = (ui16)errno;
        if (!vm_stack_push(vm, &vfd)) nob_return_defer(132);
        if (!vm_stack_push(vm, &err)) nob_return_defer(132);
      } else {
        if (!vm_stack_push(vm, &vfd))   nob_return_defer(132);
        if (!vm_stack_push_si16(vm, 0)) nob_return_defer(132);
      }
    } break;

    // [ fd, buf, buf_len ] -> [ fd, buf, buf_len, n, err ]
    case OP_CODE_FILE_READ: {
      if (vm_stack_count(vm) < 3) {
        fprintf(stderr, "File read instruction expected 3 elements but there's only: %zu.\n", vm_stack_count(vm));
        nob_return_defer(3);
      }
      ui16 count = vm_stack_pop_ui16(vm);
      ui16 addr  = vm_stack_pop_ui16(vm);
      ui16 vfd   = vm_stack_pop_ui16(vm);
      ui8 *buf = (ui8*)vm->memory.start + addr;
      ui16 n, err;
      int fd = (int)vfd;
      ssize_t err_or_n = read(fd, buf, count);
      if (err_or_n < 0) {
        err = (ui16)errno;
        n = 0;
      } else {
        err = 0;
        n = (ui16)err_or_n;
      }
      if (!vm_stack_push(vm, &vfd)) nob_return_defer(132);
      if (!vm_stack_push(vm, &addr)) nob_return_defer(132);
      if (!vm_stack_push(vm, &count)) nob_return_defer(132);
      if (!vm_stack_push(vm, &n))   nob_return_defer(132);
      if (!vm_stack_push(vm, &err)) nob_return_defer(132);
    } break;

    // [ fd ] -> [ fd, char, n, err ]
    case OP_CODE_FILE_GET_CHAR: {
      if (vm_stack_is_empty(vm)) {
        fprintf(stderr, "File get char instruction expected file descriptor but the stack is empty.\n");
        nob_return_defer(3);
      }
      ui16 vfd = vm_stack_pop_ui16(vm);

      int fd = (int)vfd;
      unsigned char ch = 0;
      ssize_t err_or_n = read(fd, &ch, 1);
      ui16 err;
      ui16 val, count;
      if (err_or_n < 0) {
        err = (ui16)errno;
        val = 0;
        count = 0;
      } else {
        if (err_or_n == 0) val = UI8_MAX + 1;
        else val = (ui16)ch;
        count = 1;
        err = 0;
      }
      if (!vm_stack_push(vm, &vfd))   nob_return_defer(132);
      if (!vm_stack_push(vm, &val))   nob_return_defer(132);
      if (!vm_stack_push(vm, &count)) nob_return_defer(132);
      if (!vm_stack_push(vm, &err))   nob_return_defer(132);
    } break;

    // [ fd ] -> [ fd, size, err ]
    case OP_CODE_FILE_SIZE: {
      if (vm_stack_is_empty(vm)) {
        fprintf(stderr, "File size instruction expected file descriptor but the stack is empty.\n");
        nob_return_defer(3);
      }
      ui16 vfd = vm_stack_pop_ui16(vm);
      ui16 size, err;
      int fd = (int)vfd;
      struct stat st;
      if (fstat(fd, &st) < 0) {
        err = (ui16)errno;
        size = 0;
      } else {
        if (st.st_size >= UI16_MAX) {
          err = EOVERFLOW;
          size = 0;
        } else {
          err = 0;
          size = (ui16)st.st_size;
        }
      }
      if (!vm_stack_push(vm, &vfd))  nob_return_defer(132);
      if (!vm_stack_push(vm, &size)) nob_return_defer(132);
      if (!vm_stack_push(vm, &err))  nob_return_defer(132);
    } break;
    }
  }

  if (!vm_stack_is_empty(vm)) result = *(si16*)&vm->stack.buf[(vm->stack.idx == 0 ? 0 : (vm->stack.idx - 1))];
  else result = 0;

defer:
  return result;
}
