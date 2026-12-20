#include "parsing.h"

#include "ints.h"
#include "vm-types.h"
#include "lexer.h"
#include "nob.h"

#include "thirdparty/fantom-fview.h"
#include "ciao.h"

typedef bool (*Command_Parse_Fn)(Parser *p, Token t);

typedef struct {
  const char *ident;
  Command_Parse_Fn handler;
} Command;

// Gives me linker errors that tell me what I'm missing to implement I guess
#define _COMMAND_HANDLER_FORWARD_DECLARE(x) bool _parser__handle_cmd_ ## x(Parser *p, Token t);
COMMANDS(_COMMAND_HANDLER_FORWARD_DECLARE)
#undef _COMMAND_HANDLER_FORWARD_DECLARE

#define _COMMAND_FROM_NAME(x) { #x, _parser__handle_cmd_ ## x },
Command commands[] = {
  COMMANDS(_COMMAND_FROM_NAME)
};
#undef _COMMAND_FROM_NAME
size_t commands_count = sizeof(commands)/sizeof(commands[0]);

Ciao_String_View strref2vista(const Ciao_Strut *st, const StrRef rf) {
  return ciao_sv_from_parts(&st->items[rf.index], rf.len);
}

char *parser_store_sv(Parser *p, Ciao_String_View sv) {
  Ciao_Strut *st = &p->strings_buffer;
  ciao_da_foreach(char, it, st) {
    size_t i = st->items - it;
    size_t n = st->len - i;
    if (n < sv.len) break;
    if (memcmp(it, sv.data, sv.len) != 0) continue;
    return it;
  }
  if (!ciao_st_push_sv(st, sv)) return NULL;
  return st->items + (st->len - sv.len);
}

const char *parser_get_sublabel_full_name(Parser *p, Ciao_Vista base_name) {
  Label *parent = parser_get_label_by_id(p, p->cur_label_id);
  Ciao_String_View pname = strref2vista(&p->strings_buffer, parent->name);
  return nob_temp_sprintf(Vista_Fmt"."Vista_Fmt, Vista_Arg(pname), Vista_Arg(base_name));
}

Label *parser_get_program_label_by_name(Parser *p, Ciao_String_View name, bool is_sublabel) {
  if (!is_sublabel) return parser_get_label_by_name(p, name);
  size_t save_point = nob_temp_save();
  const char *full_name = parser_get_sublabel_full_name(p, name);
  Label *label = parser_get_label_by_name(p, svz(full_name));
  nob_temp_rewind(save_point);
  return label;
}

Label *parser_get_label_by_name(Parser *p, Ciao_String_View name) {
  ciao_da_foreach(Label, it, &p->labels) {
    if (ciao_sv_eq_sv(strref2vista(&p->strings_buffer, it->name), name)) return it;
  }
  return NULL;
}

Label *parser_get_label_by_id(Parser *p, uisz id) {
  ciao_da_foreach(Label, it, &p->labels) {
    if (it->id == id) return it;
  }
  return NULL;
}

Label *parser_add_label(Parser *p, uisz index, Ciao_String_View name) {
  Label label = { .op_index = index, .found = false };
  ciao_da_foreach(Label, it, &p->labels) {
    Ciao_Vista it_name = strref2vista(&p->strings_buffer, it->name);
    if (ciao_sv_eq_sv(it_name, name)) {
      if (it->found) return NULL;
      it->op_index = index;
      it->found = true;
      return it;
    }
  }
  if (p->labels.len == UI16_MAX) return NULL;
  const char *data = parser_store_sv(p, name);
  if (!data) return NULL;
  uisz str_idx = (uisz)(data - p->strings_buffer.items);
  label.name.index = str_idx;
  label.name.len = name.len;
  if (!ciao_da_push(&p->labels, label)) return NULL;
  Label *pLabel = ciao_da_last(&p->labels);
  pLabel->id = ++p->next_label_id;
  return pLabel;
}

Label *parser_add_sublabel(Parser *p, uisz index, Ciao_String_View name) {
  size_t save_point = nob_temp_save();
  const char *full_name = parser_get_sublabel_full_name(p, name);
  Label *sublabel = parser_add_label(p, index, svz(full_name));
  nob_temp_rewind(save_point);
  return sublabel;
}

static bool parser_handle_label(Parser *p, Ciao_Vista ident, Loc loc, uisz *found_id) {
  Ops *ops = &p->ops;
  Label *label = parser_get_label_by_name(p, ident);
  if (label != NULL) {
    if (found_id) *found_id = label->id;
    if (label->found) {
      fprintf(stderr, Loc_Fmt" [ERROR] Redefining label that already exists: "CIAO_SV_Fmt"\n", Loc_Arg(loc), CIAO_SV_Arg(ident));
      return false;
    }
    label->op_index = ops->len;
    label->found = true;
  } else {
    label = parser_add_label(p, ops->len, ident);
    if (!label) {
      fprintf(stderr, Loc_Fmt" [ERROR,internal] Failed to retrieve label while attempting to define it\n", Loc_Arg(loc));
      return false;
    }
    label->found = true;
    if (found_id) *found_id = label->id;
  }
  return true;
}

bool parser_step(Parser *p, bool *done) {
  Ops *ops = &p->ops;
  Lexer *l = p->lexer;
  Token t = lexer_next(l);
  *done = t.kind == TOK_EOF;
  if (t.kind == TOK_EOF) {
    *done = true;
    return true;
  }

  if (ops->len > UI32_MAX) {
    fprintf(stderr, "Too many instructions to compile onto the running system\n");
    return false;
  }

  if (t.kind == TOK_UNKNOWN && t.unknown == '#') {
    t.kind = TOK_IDENT;
    t.ident = svz("call");
  }

  switch (t.kind) {
  case TOK_COMMA:
    // fprintf(stderr, "%s:%zu:%zu:"" [ERROR] Unexpected ',' while looking for a command\n", t.loc.file_path, t.loc.row, t.loc.col);
    fprintf(stderr, Loc_Fmt" [ERROR] Unexpected ',' while looking for a command\n", Loc_Arg(t.loc));
    return false;

  case TOK_MACRO:
    if (ciao_sv_eq(t.ident, svz("zstr")) || ciao_sv_eq(t.ident, svz("zstrc"))) {
      bool push_count = ciao_sv_eq(t.ident, svz("zstrc"));
      if (!lexer_expect_next_one(l, TOK_STRING, &t)) return false;
      Op_Code op;
      Ciao_String_View v = t.ident;

      op = (Op_Code){ .kind = OP_CODE_PUSH, .data.push.value = 0 };
      if (v.len == 0) {
        if (push_count) ciao_da_push(ops, op);
        return ciao_da_push(ops, op);
      }

      size_t len = 0;
      bool last_add_res = ciao_da_push(ops, op);
      for (size_t i = v.len; i > 0; --i, ++len) {
        size_t index = i - 1;
        char c = v.data[index];
        if (index != 0 && v.data[index-1] == '\\') {
          if (c == 'n') {
            c = '\n';
          } else if (c == 't') {
            c = '\t';
          } else if (c != '\'') {
            fprintf(stderr, Loc_Fmt"[WARNING] Unknown escape sequence used: \\%c\n", Loc_Arg(t.loc), c);
          }
          i--;
        }
        op = (Op_Code){ .kind = OP_CODE_PUSH, .data.push.value = c };
        last_add_res = ciao_da_push(ops, op);
        if (!last_add_res) return false;
      }
      if (!push_count) return last_add_res;
      op = (Op_Code){ .kind = OP_CODE_PUSH, .data.push.value = len };
      return ciao_da_push(ops, op);
    }

    if (ciao_sv_eq(t.ident, svz("pchar"))) {
      if (!lexer_expect_next_one(l, TOK_INTEGER, &t)) return false;
      Op_Code op;
      op = (Op_Code){ .kind = OP_CODE_PUSH, .data.push.value = t.integer };
      ciao_da_push(ops, op);
      op = (Op_Code){ .kind = OP_CODE_PCHAR };
      return ciao_da_push(ops, op);
    }

    if (ciao_sv_eq(t.ident, svz("true"))) {
      Op_Code op = { .kind = OP_CODE_PUSH, .data.push.value = 1 };
      return ciao_da_push(ops, op);
    }

    if (ciao_sv_eq(t.ident, svz("false"))) {
      Op_Code op = { .kind = OP_CODE_PUSH, .data.push.value = 0 };
      return ciao_da_push(ops, op);
    }

    if (ciao_sv_eq(t.ident, svz("import"))) {
      if (!lexer_expect_next_one(l, TOK_STRING, &t)) return false;
      // TODO: We need to store what files we have read and then do nothing if we have read it
      // if (!ciao_st_push_sv(sbuf, t.ident)) {
      //   fputs("[ERROR] Ran out memory\n", stderr);
      //   return false;
      // }
      size_t save_point = nob_temp_save();
      const char *file_name;
      if (ciao_sv_has_zstr_suffix(t.ident, ".zux")) {
        file_name = nob_temp_sv_to_cstr(nob_sv_from_parts(t.ident.data, t.ident.len));
      } else {
        file_name = nob_temp_sprintf(Vista_Fmt".zux", Vista_Arg(t.ident));
      }
      const char *file_path = file_name;
      if (!nob_file_exists(file_path)) {
        if (ciao_sv_has_zstr_prefix(svz(file_path), "./") || ciao_sv_has_zstr_prefix(svz(file_path), "../")) {
          nob_temp_rewind(save_point);
          fprintf(stderr, Loc_Fmt" [ERROR] Attempting to import inexistent file: "Vista_Fmt"\n",
            Loc_Arg(t.loc), Vista_Arg(t.ident));
          return false;
        }
        size_t save_point2 = nob_temp_save();
        file_path = nob_temp_sprintf("libs/%s", file_name);
        if (!nob_file_exists(file_path)) {
          nob_temp_rewind(save_point2);
          file_path = nob_temp_sprintf("modules/%s", file_name);
          if (!nob_file_exists(file_path)) {
            nob_temp_rewind(save_point2);
            const char *exe_path = nob_temp_running_executable_path();
            if (*exe_path == '\0') {
              nob_temp_rewind(save_point);
              fprintf(stderr, Loc_Fmt" [ERROR] Attempting to import inexistent file: "Vista_Fmt"\n",
                Loc_Arg(t.loc), Vista_Arg(t.ident));
              return false;
            }
            const char *exe_dir = nob_temp_dir_name(exe_path);
            file_path = nob_temp_sprintf("%s/.zux-libs/%s", exe_dir, file_name);
            if (!nob_file_exists(file_path)) {
              nob_temp_rewind(save_point);
              fprintf(stderr, Loc_Fmt" [ERROR] Attempting to import inexistent file: "Vista_Fmt"\n",
                Loc_Arg(t.loc), Vista_Arg(t.ident));
              return false;
            }
          }
        }
      }
      Lexer *stored_l = l;
      Lexer  import_l = {0};
      Parser import_p = *p;
      import_p.lexer = &import_l;
      FFV_File import_file = { .path = file_path };

      if (!ffv_read_file(import_file.path, &import_file, NULL)) {
        fprintf(stderr, Loc_Fmt" [ERROR] Failed to import file: %s\n", Loc_Arg(t.loc), import_file.path);
        nob_temp_rewind(save_point);
        return false;
      }

      lexer_init(import_p.lexer, import_file.path, import_file.data, import_file.len);

      if (!parser_parse(&import_p)) {
        fprintf(stderr, Loc_Fmt" [ERROR] Failed to parse file: %s\n", Loc_Arg(t.loc), import_file.path);
        ffv_close_read(&import_file);
        nob_temp_rewind(save_point);
        l = stored_l;
        return false;
      }

      ffv_close_read(&import_file);
      nob_temp_rewind(save_point);
      *p = import_p;
      p->lexer = stored_l;
      return true;
    }
    fprintf(stderr, Loc_Fmt" [ERROR] Unknown macro "CIAO_SV_Fmt"\n", Loc_Arg(t.loc), CIAO_SV_Arg(t.ident));
    return false;

  case TOK_SUBLABEL: {
    if (p->cur_label_id == 0) {
      fprintf(stderr, Loc_Fmt" [ERROR] Using a sublabel but there is no parent label before it.\n", Loc_Arg(t.loc));
      return false;
    }
    Label *parent = parser_get_label_by_id(p, p->cur_label_id);
    size_t save_point = nob_temp_save();
    Ciao_String_View pname = strref2vista(&p->strings_buffer, parent->name);
    const char *label_name = nob_temp_sprintf(Vista_Fmt"."Vista_Fmt, Vista_Arg(pname), Vista_Arg(t.ident));
    bool result = parser_handle_label(p, svz(label_name), t.loc, NULL);
    nob_temp_rewind(save_point);
    return result;
  }

  case TOK_LABEL:
    if (!parser_handle_label(p, t.ident, t.loc, &p->cur_label_id)) return false;
    return true;

  case TOK_IDENT:
    for (size_t i = 0; i <  commands_count; ++i) {
      if (!ciao_sv_eq(t.ident, svz(commands[i].ident))) continue;
      return commands[i].handler(p, t);
    }
    fprintf(stderr, Loc_Fmt" [ERROR] Unknown word used: '"CIAO_SV_Fmt"'\n", Loc_Arg(t.loc), CIAO_SV_Arg(t.ident));
    return false;

  case TOK_UNKNOWN:
    fprintf(stderr, Loc_Fmt" [ERROR] Unexpected byte hit while lexing: %d\n", Loc_Arg(t.loc), t.unknown);
    return false;

  case TOK_INTEGER:
  case TOK_STRING:
    fprintf(stderr, Loc_Fmt" [WARN] Free-standing %s is ignored.\n", Loc_Arg(t.loc), token_kind_name(t.kind));
    return true;

  case TOK_EOF:
    return true;
  }

  fprintf(stderr, "%s:%d: [ERROR] Unhandled token kind while parsing: %d\n", __FILE__, __LINE__, (int)t.kind);
  return false;
}

bool parser_backpatch(Parser *p) {
  Patch_Request pr;
  while (ciao_da_pop(&p->patches, &pr)) {
    Label *label = parser_get_label_by_id(p, pr.label_id);
    Ciao_Vista pr_name = strref2vista(&p->strings_buffer, pr.name);
    if (!label) label = parser_get_label_by_name(p, pr_name);
    if (!label || !label->found) {
      fprintf(stderr, Loc_Fmt" [ERROR] Referencing label that does not exist: "CIAO_SV_Fmt"(%zu)\n", Loc_Arg(pr.loc), CIAO_SV_Arg(pr_name), pr.label_id);
      if (0) {
        if (label) {
          fprintf(stderr, "    [NOTE] Label is referenced but location is unknown\n");
        }
        ciao_da_foreach(Label, it, &p->labels) {
          Ciao_Vista it_name = strref2vista(&p->strings_buffer, it->name);
          // if (ciao_sv_eq_sv(it_name, pr_name)) {
            if (it->id == pr.label_id) {
              fprintf(stderr, "    [NOTE] Label: "CIAO_SV_Fmt"(%zu) MATCH\n", CIAO_SV_Arg(it_name), it->id);
            } else {
              fprintf(stderr, "    [NOTE] Label: "CIAO_SV_Fmt"(%zu)\n", CIAO_SV_Arg(it_name), it->id);
            }
          }
        }
        return false;
      }
      p->ops.items[pr.op_index].data.jmp.addr = label->op_index;
    }
    return true;
  }

bool parser_parse(Parser *p) {
  bool result = true;
  while (result) {
    bool done = false;
    result = parser_step(p, &done);
    if (done) break;
    if (!result) return false;
  }
  return result;
}

bool parser_parse_and_backpatch(Parser *p) {
  return parser_parse(p) && parser_backpatch(p);
}


// Command Handlers Mess

static inline bool _parser__quick_add_op(Parser *p, Op_Code_Kind kind) {
  Op_Code op = { .kind = kind };
  return ciao_da_push(&p->ops, op);
}

bool _parser__handle_cmd_push(Parser *p, Token t) {
  Op_Code op = { .kind = OP_CODE_PUSH };
  if (!lexer_expect_next_one(p->lexer, TOK_INTEGER, &t)) return false;
  op.data.push.value = t.integer;
  return ciao_da_push(&p->ops, op);
}

bool _parser__handle_cmd_drop(Parser *p, Token t)  { (void)t; return _parser__quick_add_op(p, OP_CODE_DROP);         }
bool _parser__handle_cmd_drop2(Parser *p, Token t) { (void)t; return _parser__quick_add_op(p, OP_CODE_DROP2);        }
bool _parser__handle_cmd_add(Parser *p, Token t)   { (void)t; return _parser__quick_add_op(p, OP_CODE_ADD);          }
bool _parser__handle_cmd_sub(Parser *p, Token t)   { (void)t; return _parser__quick_add_op(p, OP_CODE_SUB);          }
bool _parser__handle_cmd_mlt(Parser *p, Token t)   { (void)t; return _parser__quick_add_op(p, OP_CODE_MULT);         }
bool _parser__handle_cmd_div(Parser *p, Token t)   { (void)t; return _parser__quick_add_op(p, OP_CODE_DIV);          }
bool _parser__handle_cmd_dup(Parser *p, Token t)   { (void)t; return _parser__quick_add_op(p, OP_CODE_DUP);          }
bool _parser__handle_cmd_dup2(Parser *p, Token t)  { (void)t; return _parser__quick_add_op(p, OP_CODE_DUP2);         }
bool _parser__handle_cmd_swap(Parser *p, Token t)  { (void)t; return _parser__quick_add_op(p, OP_CODE_SWAP);         }
bool _parser__handle_cmd_frot(Parser *p, Token t)  { (void)t; return _parser__quick_add_op(p, OP_CODE_FORWARD_ROT);  }
bool _parser__handle_cmd_brot(Parser *p, Token t)  { (void)t; return _parser__quick_add_op(p, OP_CODE_BACKWARD_ROT); }
bool _parser__handle_cmd_ret(Parser *p, Token t)   { (void)t; return _parser__quick_add_op(p, OP_CODE_RET);          }
bool _parser__handle_cmd_quit(Parser *p, Token t)  { (void)t; return _parser__quick_add_op(p, OP_CODE_QUIT);         }
bool _parser__handle_cmd_pchar(Parser *p, Token t) { (void)t; return _parser__quick_add_op(p, OP_CODE_PCHAR);        }
bool _parser__handle_cmd_pzstr(Parser *p, Token t) { (void)t; return _parser__quick_add_op(p, OP_CODE_PZSTR);        }
bool _parser__handle_cmd_pui16(Parser *p, Token t) { (void)t; return _parser__quick_add_op(p, OP_CODE_PU16);         }
bool _parser__handle_cmd_psi16(Parser *p, Token t) { (void)t; return _parser__quick_add_op(p, OP_CODE_PS16);         }
bool _parser__handle_cmd_pptr(Parser *p, Token t)  { (void)t; return _parser__quick_add_op(p, OP_CODE_PPTR);         }
bool _parser__handle_cmd_pbuf(Parser *p, Token t)  { (void)t; return _parser__quick_add_op(p, OP_CODE_PBUF);         }

bool _parser__handle_cmd_halt(Parser *p, Token t) {
  Op_Code op = { .kind = OP_CODE_HALT };
  if (!lexer_expect_next_one(p->lexer, TOK_INTEGER, &t)) return false;
  op.data.halt.exit_code = t.integer;
  return ciao_da_push(&p->ops, op);
}

bool _parser__handle_cmd_malloc(Parser *p, Token t)    { (void)t; return _parser__quick_add_op(p, OP_CODE_MEM_ALLOC);    }
bool _parser__handle_cmd_msave(Parser *p, Token t)     { (void)t; return _parser__quick_add_op(p, OP_CODE_MEM_SAVE);     }
bool _parser__handle_cmd_msave_ui8(Parser *p, Token t) { (void)t; return _parser__quick_add_op(p, OP_CODE_MEM_SAVE_UI8); }
bool _parser__handle_cmd_msave_si8(Parser *p, Token t) { (void)t; return _parser__quick_add_op(p, OP_CODE_MEM_SAVE_SI8); }
bool _parser__handle_cmd_mcopy(Parser *p, Token t)     { (void)t; return _parser__quick_add_op(p, OP_CODE_MEM_COPY);     }
bool _parser__handle_cmd_mload(Parser *p, Token t)     { (void)t; return _parser__quick_add_op(p, OP_CODE_MEM_LOAD);     }
bool _parser__handle_cmd_mload_ui8(Parser *p, Token t) { (void)t; return _parser__quick_add_op(p, OP_CODE_MEM_LOAD_UI8); }
bool _parser__handle_cmd_mload_si8(Parser *p, Token t) { (void)t; return _parser__quick_add_op(p, OP_CODE_MEM_LOAD_SI8); }
bool _parser__handle_cmd_mfree(Parser *p, Token t)     { (void)t; return _parser__quick_add_op(p, OP_CODE_MEM_FREE);     }

bool _parser__handle_cmd_fopen(Parser *p, Token t) {
  if (!lexer_expect_next_one(p->lexer, TOK_IDENT, &t)) {
    fprintf(stderr, Loc_Fmt" [NOTE] Valid fopen instructions are: READ_WRITE | READ | WRITE\n", Loc_Arg(t.loc));
    return false;
  }
  ui8 perm = 0;
  if (ciao_sv_eq(t.ident, svz("READ_WRITE"))) {
    perm = FOPEN_PERM_READ_WRITE;
  } else if (ciao_sv_eq(t.ident, svz("READ"))) {
    perm = FOPEN_PERM_READ;
  } else if (ciao_sv_eq(t.ident, svz("WRITE"))) {
    perm = FOPEN_PERM_WRITE;
  } else {
    fprintf(stderr, Loc_Fmt" [ERROR] Invalid fopen instructions provided: "CIAO_SV_Fmt"\n", Loc_Arg(t.loc), CIAO_SV_Arg(t.ident));
    fprintf(stderr, Loc_Fmt" [NOTE] Valid fopen instructions are: READ_WRITE | READ | WRITE\n", Loc_Arg(t.loc));
    return false;
  }
  Op_Code op = { .kind = OP_CODE_FILE_OPEN, .data.file_open.perm = perm };
  return ciao_da_push(&p->ops, op);
}

bool _parser__handle_cmd_fclose(Parser *p, Token t) { (void)t; return _parser__quick_add_op(p, OP_CODE_FILE_CLOSE);          }
bool _parser__handle_cmd_fwrite(Parser *p, Token t) { (void)t; return _parser__quick_add_op(p, OP_CODE_FILE_WRITE);          }
bool _parser__handle_cmd_fputc(Parser *p, Token t)  { (void)t; return _parser__quick_add_op(p, OP_CODE_FILE_PUT_CHAR);       }
bool _parser__handle_cmd_fputz(Parser *p, Token t)  { (void)t; return _parser__quick_add_op(p, OP_CODE_FILE_PUT_ZSTR);       }
bool _parser__handle_cmd_fread(Parser *p, Token t)  { (void)t; return _parser__quick_add_op(p, OP_CODE_FILE_READ);           }
bool _parser__handle_cmd_fgetc(Parser *p, Token t)  { (void)t; return _parser__quick_add_op(p, OP_CODE_FILE_GET_CHAR);       }
bool _parser__handle_cmd_fsize(Parser *p, Token t)  { (void)t; return _parser__quick_add_op(p, OP_CODE_FILE_SIZE);           }
bool _parser__handle_cmd_perror(Parser *p, Token t) { (void)t; return _parser__quick_add_op(p, OP_CODE_PRINT_ERROR_MESSAGE); }

bool _parser__handle_label_referencing_op_code(Parser *p, Token t, Op_Code_Kind kind) {
  Op_Code op = { .kind = kind };
  if (!lexer_expect_next_some(p->lexer, &t, TOK_IDENT, TOK_LABEL, TOK_SUBLABEL)) return false;
  Label *label = parser_get_program_label_by_name(p, t.ident, t.kind == TOK_SUBLABEL);
  if (!label) {
    if (t.kind == TOK_SUBLABEL) {
      label = parser_add_sublabel(p, 0, t.ident);
    } else {
      label = parser_add_label(p, 0, t.ident);
    }
    if (!label) return false;
  }
  if (label->found) {
    op.data.jmp.addr = label->op_index;
  } else {
    Patch_Request patch = {
      .label_id = label->id,
      .op_index = p->ops.len,
      .name = label->name,
      .loc = t.loc,
    };
    if (!ciao_da_push(&p->patches, patch)) return false;
  }
  return ciao_da_push(&p->ops, op);
}

bool _parser__handle_cmd_call(Parser *p, Token t) { return _parser__handle_label_referencing_op_code(p, t, OP_CODE_CALL); }
bool _parser__handle_cmd_jmp(Parser *p, Token t)  { return _parser__handle_label_referencing_op_code(p, t, OP_CODE_JMP); }
bool _parser__handle_cmd_jnz(Parser *p, Token t)  { return _parser__handle_label_referencing_op_code(p, t, OP_CODE_JNZ); }
bool _parser__handle_cmd_jz(Parser *p, Token t)   { return _parser__handle_label_referencing_op_code(p, t, OP_CODE_JZ); }

bool _parser__handle_cmd_load_arg(Parser *p, Token t)  { (void)t; return _parser__quick_add_op(p, OP_CODE_LOAD_ARG);       }
bool _parser__handle_cmd_load_argc(Parser *p, Token t) { (void)t; return _parser__quick_add_op(p, OP_CODE_LOAD_ARG_COUNT); }
