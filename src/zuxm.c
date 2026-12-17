#include <stdio.h>

#define NOB_UNSTRIP_PREFIX
#include "nob.h"

#include "ciao.h"
#include "vm.c"
#include "thirdparty/fantom-fview.h"

#ifndef return_defer
#  define return_defer(v) do { result = (v); goto defer; } while (0)
#endif

const char *program_name;
void print_usage(void) {
  printf("Usage: %s <input.bzx>\n", program_name);
}

bool read_bytecode_file(const char *file_path, Ops *ops) {
  bool result = true;
  FFV_File file = { .path = file_path };
  if (!ffv_read_file(file_path, &file, NULL)) return_defer(false);
  Ciao_String_View sv = ciao_sv_from_parts(file.data, file.len);
  union { ui16 unsign; si16 sign; ui8 byte; char raw[sizeof(ui16)]; } data;

  if (!ciao_sv_has_zstr_prefix(sv, ZUX_MAGIC_BYTES)) {
    nob_log(NOB_ERROR, "Invalid bytecode file");
    return_defer(false);
  }
  ciao_sv_chop_by_zstr(&sv, ZUX_MAGIC_BYTES);

  while (sv.len) {
    Ciao_String_View ssv = ciao_sv_chop_left(&sv, 1);
    char b = ssv.data[0];
    Op_Code inst = { .kind = (Op_Code_Kind)b };
    bool valid = false;
    switch (inst.kind) {
    case OP_CODE_HALT:
      valid = true;
      ssv = ciao_sv_chop_left(&sv, sizeof(data.raw));
      memcpy(data.raw, ssv.data, ssv.len);
      inst.data.halt.exit_code = data.sign;
      break;

    case OP_CODE_PUSH:
      valid = true;
      ssv = ciao_sv_chop_left(&sv, sizeof(data.raw));
      memcpy(data.raw, ssv.data, ssv.len);
      inst.data.push.value = data.sign;
      break;

    case OP_CODE_JMP:
    case OP_CODE_JNZ:
    case OP_CODE_JZ:
    case OP_CODE_CALL:
      valid = true;
      ssv = ciao_sv_chop_left(&sv, sizeof(data.raw));
      memcpy(data.raw, ssv.data, ssv.len);
      inst.data.jmp.addr = data.unsign;
      break;

    case OP_CODE_FILE_OPEN:
      valid = true;
      ssv = ciao_sv_chop_left(&sv, sizeof(data.byte));
      memcpy(data.raw, ssv.data, ssv.len);
      inst.data.file_open.perm = data.byte;
      break;

    case OP_CODE_DUP: case OP_CODE_SWAP:
    case OP_CODE_FORWARD_ROT: case OP_CODE_BACKWARD_ROT:
    case OP_CODE_DROP: case OP_CODE_DUP2:
    case OP_CODE_DROP2:
    case OP_CODE_RET: case OP_CODE_QUIT:
    case OP_CODE_ADD: case OP_CODE_SUB:
    case OP_CODE_MULT: case OP_CODE_DIV:
    case OP_CODE_PCHAR: case OP_CODE_PZSTR:
    case OP_CODE_PPTR: case OP_CODE_PRINT_ERROR_MESSAGE:
    case OP_CODE_PU16: case OP_CODE_PS16:
    case OP_CODE_MEM_ALLOC: case OP_CODE_MEM_SAVE:
    case OP_CODE_MEM_LOAD: case OP_CODE_MEM_LOAD_UI8:
    case OP_CODE_MEM_LOAD_SI8: case OP_CODE_MEM_SAVE_UI8:
    case OP_CODE_MEM_SAVE_SI8: case OP_CODE_MEM_FREE:
    case OP_CODE_MEM_COPY: case OP_CODE_FILE_CLOSE:
    case OP_CODE_FILE_WRITE: case OP_CODE_FILE_PUT_CHAR:
    case OP_CODE_FILE_PUT_ZSTR: case OP_CODE_FILE_READ:
    case OP_CODE_FILE_GET_CHAR: case OP_CODE_FILE_SIZE:
    case OP_CODE_PBUF: case OP_CODE_LOAD_ARG:
    case OP_CODE_LOAD_ARG_COUNT:
      valid = true;
      break;
    }

    if (!valid) {
      nob_log(NOB_ERROR, "Invalid bytecode op code provided: %s(%d)", vm_opcode_name(inst.kind), inst.kind);
      return_defer(false);
    }

    ciao_da_push(ops, inst);
  }
  
defer:
  return result;
}

int main(int argc, char **argv) {
  program_name = (argc--, *argv++);
  if (argc == 0) {
    fprintf(stderr, "[ERROR] Missing to provide input bytecode file.\n");
    print_usage();
    return 1;
  }

  const char *input_path = *argv;

  VMachine vm;
  Ops ops = {0};
  if (!read_bytecode_file(input_path, &ops)) return 1;

  if (argc > 10) {
    fprintf(stderr, "[WARNING] Truncating argc/argv because over 10 arguments is crazy bro, chill honestly.\n");
    argc = 10;
  }
  vm_setup(&vm, (si16)argc, argv);

  int result = vm_exec(&vm, ops.items, ops.len);

  ciao_da_free(&ops);
  return result;
}

#define FANTOM_FVIEW_IMPLEMENTATION
#include "thirdparty/fantom-fview.h"

#define DIEQ_IMPLEMENTATION
#include "thirdparty/dieq.h"

#define CIAO_IMPLEMENTATION
#include "ciao.h"

#define NOB_IMPLEMENTATION
#include "nob.h"
