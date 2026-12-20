#ifndef _ZUX_LEXER_TYPES_
#define _ZUX_LEXER_TYPES_

#include "ints.h"
#include "thirdparty/ciao_vista.h"

typedef struct {
  uisz col;
  uisz row;
  const char *file_path;
  Ciao_String_View sv;
} Loc;
#define Loc_Fmt "%s:%zu:%zu:"
#define Loc_Arg(arg) (arg).file_path, (arg).row, (arg).col

typedef enum {
  TOK_EOF = 0,
  TOK_COMMA = ',',

  TOK_IDENT = 256,
  TOK_LABEL,
  TOK_SUBLABEL,
  TOK_INTEGER,
  TOK_STRING,
  TOK_MACRO,
  TOK_UNKNOWN,
} Token_Kind;

typedef struct {
  Token_Kind kind;
  Loc loc;
  union {
    Ciao_String_View ident;
    Ciao_String_View string;
    ui16 integer;
    char unknown;
  };
} Token;

typedef struct {
  const char *file_path; // For error reporting
  Ciao_String_View buffer;

  Loc loc;
} Lexer;

const char *token_kind_name(Token_Kind kind);
void lexer_init(Lexer *l, const char *file_path, const char *buf, uisz buf_size);
Token lexer_next(Lexer *l);
bool lexer_expect_next_some_size(Lexer *l, Token_Kind *kinds, uisz kinds_count, Token *out);
#define lexer_expect_next_one(l, kind, out) lexer_expect_next_some_size((l), (Token_Kind[]){ (kind) }, 1, (out))
#define lexer_expect_next_some(l, out, ...) lexer_expect_next_some_size((l), ((Token_Kind[]){__VA_ARGS__}), sizeof((Token_Kind[]){__VA_ARGS__})/sizeof(Token_Kind), (out))

#endif// _ZUX_LEXER_TYPES_
