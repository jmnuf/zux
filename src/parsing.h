#ifndef _ZUX_PARSING_H_
#define _ZUX_PARSING_H_

#include "ints.h"
#include <stdbool.h>

#include "vm-types.h"
#include "lexer.h"

#include "ciao.h"

typedef struct {
    uisz id;
    uisz op_index;
    Ciao_String_View name;
    bool found;
} Label;

typedef struct {
    uisz label_id;
    uisz op_index;
    Loc loc;
    Ciao_String_View name;
} Patch_Request;

typedef struct {
  Ciao_Strut strings_buffer;
  Lexer *lexer;

  Ops ops;
  CIAO_DynamicArray(Label) labels;
  CIAO_DynamicArray(Patch_Request) patches;
  uisz next_label_id;
} Parser;

char *parser_store_sv(Parser *p, Ciao_String_View sv);
Label *parser_get_label_by_name(Parser *p, Ciao_String_View name);
Label *parser_get_label_by_id(Parser *p, uisz id);
Label *parser_add_label(Parser *p, uisz index, Ciao_String_View name);
bool parser_parse_and_backpatch(Parser *p);
bool parser_step(Parser *p, bool *done);
bool parser_parse(Parser *p);
bool parser_backpatch(Parser *p);
bool parser_parse_and_backpatch(Parser *p);

#endif// _ZUX_PARSING_H_
