#include "ciao.h"
#include "lexer.h"
#include "vm-types.h"
#include "parsing.h"

#include <stdio.h>

#include "thirdparty/ciao_ca.h"
#include "thirdparty/fantom-fview.h"

#define NOB_UNSTRIP_PREFIX
#include "nob.h"

#ifndef return_defer
#  define return_defer(v) do { result = (v); goto defer; } while (0)
#endif

const char *program_name;
void print_usage() {
  printf("Usage: %s <input-file> [output-path]\n", program_name);
}

bool is_file(const char *path) {
  if (!nob_file_exists(path)) return false;
  return nob_get_file_type(path) == NOB_FILE_REGULAR;
}
bool is_dir(const char *path) {
  if (!nob_file_exists(path)) return false;
  return nob_get_file_type(path) == NOB_FILE_DIRECTORY;
}

bool parse_program(const char *file_path, Ops *ops) {
  FFV_File file = { .path = file_path };
  if (!ffv_read_file(file.path, &file, NULL)) return false;

  bool result = true;
  Lexer lexer = {0};
  Parser p = { .lexer = &lexer };
  lexer_init(p.lexer, file_path, file.data, file.len);

  if (!parser_parse_and_backpatch(&p)) {
    nob_log(NOB_ERROR, "Parsing %s failed", file_path);
    nob_return_defer(false);
  }

defer:
  *ops = p.ops;
  ciao_da_free(&p.labels);
  ciao_da_free(&p.patches);
  ciao_da_free(&p.strings_buffer);
  return result;
}

bool write_buf(FILE *f, void *buffer, size_t len, const char *file_path) {
  const char *buf = buffer;
  size_t n = 0;
  do {
    n += fwrite(buf+n, 1, len - n, f);
    if (ferror(f)) {
      nob_log(NOB_ERROR, "Could not write into file %s: %s", file_path, strerror(errno));
      return false;
    }
  } while (n < len);
  return true;
}

bool write_bytecode_file(const char *output_path, const Ops *ops) {
  FILE *f = fopen(output_path, "wb");
  if (!f) {
    nob_log(NOB_ERROR, "Could not open file %s for writing: %s", output_path, strerror(errno));
    return false;
  }
  bool result = true;
  if (!write_buf(f, "ZUX!", 4, output_path)) nob_return_defer(false);
  union { ui16 unsign; si16 sign; ui8 byte; char raw[sizeof(ui16)]; } data;
  ciao_da_foreach(Op_Code, op, ops) {
    fputc((char)op->kind, f);
    switch (op->kind) {
    case OP_CODE_HALT:
    case OP_CODE_PUSH:
      data.sign = op->data.push.value;
      if (!write_buf(f, data.raw, sizeof(data.raw), output_path)) return_defer(false);
      break;

    case OP_CODE_JMP: case OP_CODE_JNZ: case OP_CODE_JZ:
    case OP_CODE_CALL:
      data.unsign = op->data.jmp.addr;
      if (!write_buf(f, data.raw, sizeof(data.raw), output_path)) return_defer(false);
      break;

    case OP_CODE_FILE_OPEN:
      data.byte = op->data.file_open.perm;
      if (!write_buf(f, data.raw, sizeof(data.byte), output_path)) return_defer(false);
      break;

    case OP_CODE_RET: case OP_CODE_QUIT:
    case OP_CODE_ADD: case OP_CODE_SUB:
    case OP_CODE_MULT: case OP_CODE_DIV:
    case OP_CODE_DUP: case OP_CODE_SWAP:
    case OP_CODE_DROP: case OP_CODE_DUP2:
    case OP_CODE_DROP2:
    case OP_CODE_FORWARD_ROT: case OP_CODE_BACKWARD_ROT:
    case OP_CODE_PU16: case OP_CODE_PS16:
    case OP_CODE_PCHAR: case OP_CODE_PZSTR:
    case OP_CODE_PPTR: case OP_CODE_PRINT_ERROR_MESSAGE:
    case OP_CODE_MEM_LOAD: case OP_CODE_MEM_SAVE:
    case OP_CODE_MEM_ALLOC: case OP_CODE_MEM_FREE:
    case OP_CODE_MEM_COPY: case OP_CODE_MEM_LOAD_UI8:
    case OP_CODE_MEM_LOAD_SI8: case OP_CODE_MEM_SAVE_UI8:
    case OP_CODE_MEM_SAVE_SI8: case OP_CODE_FILE_CLOSE:
    case OP_CODE_FILE_WRITE: case OP_CODE_FILE_PUT_CHAR:
    case OP_CODE_FILE_PUT_ZSTR: case OP_CODE_FILE_READ:
    case OP_CODE_FILE_GET_CHAR: case OP_CODE_FILE_SIZE:
    case OP_CODE_PBUF: case OP_CODE_LOAD_ARG:
    case OP_CODE_LOAD_ARG_COUNT:
      break;
    }
  }

defer:
  if (f) fclose(f);
  return result;
}

int main(int argc, char **argv) {
  program_name = nob_shift(argv, argc);

  if (argc == 0) {
    nob_log(NOB_ERROR, "Missing input file path");
    print_usage();
    return 1;
  }

  const char *input_path = nob_shift(argv, argc);
  if (!is_file(input_path)) return 1;

  const char *output_path;
  if (argc > 0) {
    output_path = nob_shift(argv, argc);
    if (strlen(output_path) == 0) output_path = nob_temp_dir_name(input_path);
  } else {
    output_path = nob_temp_dir_name(input_path);
  }
  if (is_dir(output_path)) {
    Nob_String_View sv = nob_sv_from_cstr(output_path);
    if (nob_sv_ends_with_cstr(sv, "/")) {
      char *buf = (char*)output_path;
      size_t len = sv.count;
      buf[len-1] = 0;
    }
    const char *dir = output_path;
    const char *name = nob_temp_file_name(input_path);
    const char *dot = strrchr(name, '.');
    if (!dot) {
      output_path = nob_temp_sprintf("%s/%s.bzx", dir, name);
    } else {
      size_t idx = (size_t)(dot - name);
      output_path = nob_temp_sprintf("%s/%.*s.bzx", dir, (int)idx, name);
    }
  }

  // {
  //   size_t save_point = nob_temp_save();
  //   const char *dir = nob_temp_dir_name(input_path);
  //   nob_set_current_dir(dir);
  //   nob_temp_rewind(save_point);
  //   const char *cdir = nob_get_current_dir_temp();
  //   printf("[DEBUG] CWD: '%s'\n", cdir);
  //   nob_temp_rewind(save_point);
  // }

  Ops ops = {0};
  if (!parse_program(input_path, &ops)) {
    ciao_da_free(&ops);
    return 1;
  }
  if (!write_bytecode_file(output_path, &ops)) {
    ciao_da_free(&ops);
    return 1;
  }

  printf("Compiled %s successfully.\n", output_path);
  ciao_da_free(&ops);
  return 0;
}

#define FANTOM_FVIEW_IMPLEMENTATION
#include "thirdparty/fantom-fview.h"

#define CIAO_IMPLEMENTATION
#include "ciao.h"

#define NOB_IMPLEMENTATION
#include "nob.h"
