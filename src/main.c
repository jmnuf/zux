#include <stdio.h>
#include <stdlib.h>
#include <stdbool.h>
#include <string.h>
#include <assert.h>
#include <ctype.h>

#include "ints.h"
#include "ciao.h"

#include "vm.c"
#include "lexer.c"
#include "parsing.c"

#include "nob.h"

#define _AS_STR_IMPL(...) #__VA_ARGS__
#define AS_STR(...) _AS_STR_IMPL(__VA_ARGS__)

const char *program_name;

void print_usage() {
  printf("Usage: %s <command>\n", program_name);
  printf("Commands:\n");
  printf("    compile <input> [output]    ----    Compile passed program into bytecode\n");
  printf("    interpret <input>           ----    Interpret passed program\n");
  printf("    run <input>                 ----    Run compiled bytecode\n");
  printf("    help                        ----    Print this help message\n");
}

typedef enum {
  ACTION_NOOP = 0,
  ACTION_COMPILE,
  ACTION_INTERPRET,
  ACTION_RUN,
} Cli_Action_Kind;

typedef struct {
  Cli_Action_Kind kind;
  union {
    struct { const char *input_path; const char *output_path; } compile;
    struct { const char *input_path; } interpret;
    struct { const char *input_path; } run;
  };
} Cli_Action;

bool parse_program(String_Builder *sb, const char *file_path, Ops *ops) {
  static Lexer l = {0};
  bool result = true;
  Parser p = { .lexer = &l, .ops = *ops };

  sb->count = 0;
  if (!read_entire_file(file_path, sb)) return_defer(false);

  lexer_init(p.lexer, file_path, sb->items, sb->count);

  if (!parser_parse_and_backpatch(&p)) {
    nob_log(ERROR, "Parsing %s failed\n", file_path);
    return_defer(false);
  }

defer:
  sb->count = 0;
  *ops = p.ops;
  ciao_da_free(&p.labels);
  ciao_da_free(&p.patches);
  ciao_da_free(&p.strings_buffer);
  return result;
}

#define BYTECODE_MAGIC "ZUX!"

bool write_bytecode_file(String_Builder *sb, const char *output_path, const Ops *ops) {
  sb->count = 0;
  sb_append_cstr(sb, BYTECODE_MAGIC);
  union { ui16 unsign; si16 sign; char raw[sizeof(ui16)]; } data;
  ciao_da_foreach(Op_Code, op, ops) {
    sb_append(sb, (char)op->kind);
    switch (op->kind) {
    case OP_CODE_HALT:
    case OP_CODE_PUSH:
      data.sign = op->data.push.value;
      sb_append_buf(sb, data.raw, sizeof(data.raw));
      break;

    case OP_CODE_JMP: case OP_CODE_JNZ: case OP_CODE_JZ:
    case OP_CODE_CALL:
      data.unsign = op->data.jmp.addr;
      sb_append_buf(sb, data.raw, sizeof(data.raw));
      break;

    case OP_CODE_RET: case OP_CODE_QUIT:
    case OP_CODE_ADD: case OP_CODE_SUB:
    case OP_CODE_MULT: case OP_CODE_DIV:
    case OP_CODE_DUP: case OP_CODE_SWAP:
    case OP_CODE_FORWARD_ROT: case OP_CODE_BACKWARD_ROT:
    case OP_CODE_PU16: case OP_CODE_PS16:
    case OP_CODE_PCHAR: case OP_CODE_PZSTR:
    case OP_CODE_PPTR:
    case OP_CODE_MEM_LOAD:
    case OP_CODE_MEM_SAVE:
    case OP_CODE_MEM_COPY:
    case OP_CODE_MEM_ALLOC:
    case OP_CODE_MEM_FREE:
      break;
    }
  }

  void *buffer = sb->items;
  size_t buf_size = sb->count;
  sb->count = 0;
  if (!write_entire_file(output_path, buffer, buf_size)) return false;
  return true;
}

bool read_bytecode_file(String_Builder *sb, const char *file_path, Ops *ops) {
  bool result = true;
  if (!read_entire_file(file_path, sb)) return_defer(false);
  Ciao_String_View sv = ciao_sv_from_parts(sb->items, sb->count);
  union { ui16 unsign; si16 sign; char raw[sizeof(ui16)]; } data;

  if (!ciao_sv_has_zstr_prefix(sv, BYTECODE_MAGIC)) {
    nob_log(ERROR, "Invalid bytecode file");
    return_defer(false);
  }
  ciao_sv_chop_by_zstr(&sv, BYTECODE_MAGIC);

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

    case OP_CODE_DUP: case OP_CODE_SWAP:
    case OP_CODE_FORWARD_ROT: case OP_CODE_BACKWARD_ROT:
    case OP_CODE_RET: case OP_CODE_QUIT:
    case OP_CODE_ADD: case OP_CODE_SUB:
    case OP_CODE_MULT: case OP_CODE_DIV:
    case OP_CODE_PCHAR: case OP_CODE_PZSTR:
    case OP_CODE_PPTR:
    case OP_CODE_PU16: case OP_CODE_PS16:
    case OP_CODE_MEM_ALLOC: case OP_CODE_MEM_SAVE:
    case OP_CODE_MEM_LOAD: case OP_CODE_MEM_FREE:
    case OP_CODE_MEM_COPY:
      valid = true;
      break;
    }

    if (!valid) {
      nob_log(ERROR, "Invalid bytecode op code provided: %s(%d)", vm_opcode_name(inst.kind), inst.kind);
      return_defer(false);
    }

    ciao_da_push(ops, inst);
  }
  
defer:
  sb->count = 0;
  return result;
}

VMachine vm;

int main(int argc, char **argv) {
  program_name = shift(argv, argc);

  Cli_Action action = {0};
  while (argc) {
    const char *arg = shift(argv, argc);

    if (strcmp(arg, "-h") == 0 || strcmp(arg, "--help") == 0 || strcmp(arg, "help") == 0) {
      print_usage();
      return 0;
    }

    if (strcmp(arg, "compile") == 0) {
      action.kind = ACTION_COMPILE;
      if (argc == 0) {
        nob_log(ERROR, "No file path provided for compilation");
        return 1;
      }
      action.compile.input_path = shift(argv, argc);
      action.compile.output_path = argc == 0 ? NULL : shift(argv, argc);
      break;
    }

    if (strcmp(arg, "interpret") == 0) {
      action.kind = ACTION_INTERPRET;
      if (argc == 0) {
        nob_log(ERROR, "No file path provided for interpretation");
        return 1;
      }
      action.interpret.input_path = shift(argv, argc);
      break;
    }

    if (strcmp(arg, "run") == 0) {
      action.kind = ACTION_RUN;
      if (argc == 0) {
        nob_log(ERROR, "No file path provided for running");
        return 1;
      }
      action.run.input_path = shift(argv, argc);
      break;
    }

    nob_log(ERROR, "Unknown command: %s", arg);
    print_usage();
    return 1;
  }

  String_Builder sb = {0};
  Ops ops = {0};
  int result = 0;
  switch (action.kind) {
  case ACTION_NOOP:
    nob_log(ERROR, "No command provided");
    print_usage();
    return_defer(1);

  case ACTION_COMPILE:
    if (!parse_program(&sb, action.compile.input_path, &ops)) return_defer(1);
    if (action.compile.output_path) {
      if (!write_bytecode_file(&sb, action.compile.output_path, &ops)) return_defer(1);
    } else {
      nob_log(WARNING, "No output file provided so no output was generated");
    }
    break;

  case ACTION_INTERPRET:
    if (!parse_program(&sb, action.interpret.input_path, &ops)) return_defer(1);
    vm_setup(&vm);
    return_defer(vm_exec(&vm, ops.items, ops.len));

  case ACTION_RUN:
    if (!read_bytecode_file(&sb, action.run.input_path, &ops)) return 1;
    vm_setup(&vm);
    return_defer(vm_exec(&vm, ops.items, ops.len));
  }

defer:
  if (sb.items) free(sb.items);
  ciao_da_free(&ops);
  return result;
}

#define NOB_IMPLEMENTATION
#include "nob.h"

#define CIAO_IMPLEMENTATION
#include "ciao.h"

#define DIEQ_IMPLEMENTATION
#include "thirdparty/dieq.h"

#define FANTOM_FVIEW_IMPLEMENTATION
#include "thirdparty/fantom-fview.h"
