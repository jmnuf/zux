#ifndef _ZUX_PARSING_H_
#define _ZUX_PARSING_H_

#include "ints.h"
#include <stdbool.h>

#include "vm-types.h"
#include "lexer.h"

#include "ciao.h"

typedef struct {
  size_t index;
  size_t len;
} StrRef;

typedef struct {
  uisz id;
  uisz op_index;
  StrRef name;
  bool found;
} Label;

typedef struct {
  uisz label_id;
  uisz op_index;
  Loc loc;
  StrRef name;
} Patch_Request;

typedef struct {
  Ciao_Strut strings_buffer;
  Lexer *lexer;

  Ops ops;
  CIAO_DynamicArray(Label) labels;
  CIAO_DynamicArray(Patch_Request) patches;
  uisz cur_label_id;
  uisz next_label_id;
} Parser;

#define COMMANDS(X) \
  X(push)           \
  X(drop)           \
  X(drop2)          \
  X(add)            \
  X(sub)            \
  X(mlt)            \
  X(div)            \
  X(dup)            \
  X(dup2)           \
  X(swap)           \
  X(frot)           \
  X(brot)           \
  X(ret)            \
  X(quit)           \
  X(pchar)          \
  X(pzstr)          \
  X(pui16)          \
  X(psi16)          \
  X(pptr)           \
  X(pbuf)           \
  X(perror)         \
  X(halt)           \
  X(malloc)         \
  X(msave)          \
  X(msave_ui8)      \
  X(msave_si8)      \
  X(mcopy)          \
  X(mload)          \
  X(mload_ui8)      \
  X(mload_si8)      \
  X(mfree)          \
  X(fopen)          \
  X(fclose)         \
  X(fwrite)         \
  X(fputc)          \
  X(fputz)          \
  X(fread)          \
  X(fgetc)          \
  X(fsize)          \
  X(call)           \
  X(jmp)            \
  X(jnz)            \
  X(jz)             \
  X(load_arg)       \
  X(load_argc)      \

Ciao_String_View strref2vista(const Ciao_Strut *st, const StrRef rf);
char *parser_store_sv(Parser *p, Ciao_String_View sv);
const char *parser_get_sublabel_full_name(Parser *p, Ciao_Vista base_name);
Label *parser_get_label_by_name(Parser *p, Ciao_String_View name);
Label *parser_get_label_by_id(Parser *p, uisz id);
Label *parser_add_label(Parser *p, uisz index, Ciao_String_View name);
Label *parser_add_sublabel(Parser *p, uisz index, Ciao_String_View name);
bool parser_parse_and_backpatch(Parser *p);
bool parser_step(Parser *p, bool *done);
bool parser_parse(Parser *p);
bool parser_backpatch(Parser *p);
bool parser_parse_and_backpatch(Parser *p);

#endif// _ZUX_PARSING_H_
