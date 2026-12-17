#ifndef _ZUX_VM_H
#define _ZUX_VM_H

#include "ints.h"
#include "thirdparty/dieq.h"

#define ZUX_MAGIC_BYTES "ZUX!"
#define ZUX_MAGIC_BYTES_LEN (sizeof(ZUX_MAGIC_BYTES)/sizeof(ZUX_MAGIC_BYTES[0]))

typedef enum {
  OP_CODE_HALT, OP_CODE_RET, OP_CODE_QUIT,

  // Stack
  OP_CODE_PUSH, OP_CODE_DUP,
  OP_CODE_SWAP, OP_CODE_FORWARD_ROT,
  OP_CODE_BACKWARD_ROT, OP_CODE_DROP,
  OP_CODE_DUP2, OP_CODE_DROP2,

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
  OP_CODE_MEM_LOAD_UI8, OP_CODE_MEM_LOAD_SI8,
  OP_CODE_MEM_SAVE_UI8, OP_CODE_MEM_SAVE_SI8,

  // Printing
  OP_CODE_PU16, OP_CODE_PS16, OP_CODE_PCHAR,
  OP_CODE_PZSTR, OP_CODE_PPTR, OP_CODE_PRINT_ERROR_MESSAGE,
  OP_CODE_PBUF,

  // Program Arguments
  OP_CODE_LOAD_ARG_COUNT, OP_CODE_LOAD_ARG,

  // Files
  OP_CODE_FILE_OPEN, OP_CODE_FILE_CLOSE,
  OP_CODE_FILE_WRITE, OP_CODE_FILE_PUT_CHAR,
  OP_CODE_FILE_PUT_ZSTR, OP_CODE_FILE_READ,
  OP_CODE_FILE_GET_CHAR, OP_CODE_FILE_SIZE,

} Op_Code_Kind;

typedef enum {
  FOPEN_PERM_READ_WRITE = 0,
  FOPEN_PERM_READ,
  FOPEN_PERM_WRITE,
} File_Open_Perm;

typedef struct {
  Op_Code_Kind kind;
  union {
    struct { si16 exit_code; } halt;
    struct { si16 value; } push;
    struct { ui16 addr; } jmp;
    struct { ui8  perm; } file_open;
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

typedef struct {
  int argc;
  char **argv;

  Dieq_Arena stack;
  Dieq_Memory memory;
  ui16 call_stack_count;
  ui16 call_stack[MACHINE_CALL_STACK_CAPACITY];

  ui8 buffer[MACHINE_MEMORY_CAPACITY];
} VMachine;

#endif// _ZUX_VM_H
