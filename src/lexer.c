#include <stdio.h>
#include <ctype.h>
#include <stdlib.h>

#include "ints.h"
#include "thirdparty/ciao_vista.h"
#include "thirdparty/ciao_strut.h"

#include "lexer.h"

const char *token_kind_name(Token_Kind kind) {
  switch (kind) {
  case TOK_EOF:
    return "End of File";
  case TOK_COMMA:
    return "Comma";

  case TOK_IDENT:
    return "Identifier";
  case TOK_LABEL:
    return "Label";
  case TOK_SUBLABEL:
    return "SubLabel";

  case TOK_INTEGER:
    return "Integer";
  case TOK_STRING:
    return "String";

  case TOK_MACRO:
    return "Macro";

  case TOK_UNKNOWN:
  default:
    return "Unknown";
  }
}

void lexer_init(Lexer *l, const char *file_path, const char *buf, uisz buf_size) {
  l->file_path = file_path;
  l->buffer = ciao_sv_from_parts(buf, buf_size);
  l->loc = (Loc){ .row = 1, .col = 1, .file_path = file_path };
}

static inline bool is_ident(int c) {
  return isalnum(c) || c == '_';
}
static inline bool is_ident_starter(int c) {
  return isalpha(c) || c == '_';
}

static Token lexer_lex_ident_using_token(Lexer *l, Loc loc) {
  Ciao_String_View *sv = &l->buffer;
  l->loc = loc;
  Loc *el = &l->loc;
  loc.sv = *sv;
  Token t = { .loc = loc };
  if (sv->data[0] == '@') {
    t.kind = TOK_MACRO;
  } else if (sv->data[0] == ':') {
    t.kind = TOK_LABEL;
  } else if (sv->data[0] == '.') {
    t.kind = TOK_SUBLABEL;
  } else {
    t.kind = TOK_IDENT;
  }
  if (t.kind != TOK_IDENT) {
    ciao_sv_chop_left(sv, 1);
    el->col++;
  }
  uisz len = 0;
  while (len < sv->len) {
    if (!is_ident(sv->data[len])) break;
    el->col++;
    len++;
  }
  // if (t.kind == TOK_IDENT && len == 0) {
    //   fprintf(stderr, Loc_Fmt" [ERROR,internal] Failed to read identifier properly as it was given a length of 0.\n", Loc_Arg(loc));
    //   fprintf(stderr, "    [NOTE] *sv.data <- %c\n", *sv.data);
    //   fprintf(stderr, "    [NOTE] sv.len <- %zu\n", sv.len);
    //   fprintf(stderr, "    [NOTE] len <- %zu\n", len);
    //   abort();
    // }
  t.ident = ciao_sv_from_parts(sv->data, len);
  ciao_sv_chop_left(sv, len);
  return t;
}

Token lexer_next(Lexer *l) {
  Ciao_String_View sv = l->buffer;
  Loc loc = l->loc;
  if (sv.len == 0) return (Token) { .kind = TOK_EOF };
  Token t = {0};
  while (sv.len) {
    while (sv.len > 0 && isspace(*sv.data)) {
      if (*sv.data == '\n') {
        loc.row += 1;
        loc.col  = 1;
      } else {
        loc.col += 1;
      }
      ciao_sv_chop_left(&sv, 1);
    }
    if (sv.len == 0) {
      loc.sv = sv;
      t.loc  = loc;
      t.kind = TOK_EOF;
      l->loc = loc;
      break;
    }

    if (ciao_sv_has_zstr_prefix(sv, "//")) {
      ciao_sv_chop_by_char(&sv, '\n');
      loc.row += 1;
      loc.col  = 1;
      continue;
    }

    if (*sv.data == '\'') {
      Loc end_loc = loc;
      loc.sv = sv;
      t.kind = TOK_INTEGER;
      t.integer = 0;
      ciao_sv_chop_left(&sv, 1);
      end_loc.col++;
      if (sv.len == 0) break;
      char c = sv.data[0];
      if (c == '\\') {
        if (sv.len == 1) {
          fprintf(stderr, Loc_Fmt" [ERROR] Incomplete character escape sequence\n", Loc_Arg(loc));
          abort();
        }
        c = sv.data[1];
        switch (c) {
        case 'n': c = '\n'; break;
        case 't': c = '\t'; break;
        default: break;
        }
        ciao_sv_chop_left(&sv, 2);
      } else {
        ciao_sv_chop_left(&sv, 1);
      }
      t.integer = (ui16)c;
      loc = end_loc;
      break;
    }

    if (*sv.data == '`') {
      Loc end_loc = loc;
      loc.sv = sv;
      uisz len = 0;
      while (len < sv.len) {
        if (len > 0) {
          if (sv.data[len] == '\'' && sv.data[len-1] != '\\') {
            break;
          }
        } else if (sv.data[len] == '\'') {
          break;
        }
        end_loc.col++;
        len++;
      }
      t.kind = TOK_STRING;
      t.loc = loc;
      t.string.data = sv.data + 1;
      t.string.len = len > 0 ? len - 1 : len;
      ciao_sv_chop_left(&sv, len + 1);
      l->loc = end_loc;
      break;
    }

    if (isdigit(*sv.data)) {
      Loc end_loc = loc;
      loc.sv = sv;
      uisz len = 0;
      t.integer = 0;
      while (isdigit(sv.data[len])) {
        end_loc.col++;
        t.integer = (t.integer * 10) + (sv.data[len] - '0');
        len++;
      }
      l->loc = end_loc;
      t.kind = TOK_INTEGER;
      t.loc = loc;
      ciao_sv_chop_left(&sv, len);
      break;
    }

    if (*sv.data == '@' || *sv.data == ':' || is_ident_starter(*sv.data)) {
      l->buffer = sv;
      t = lexer_lex_ident_using_token(l, loc);
      sv = l->buffer;
      break;
    }

    if (*sv.data == '.') {
      if (sv.len > 1 && is_ident(sv.data[1])) {
        l->buffer = sv;
        t = lexer_lex_ident_using_token(l, loc);
        sv = l->buffer;
        break;
      }
    }

    if (*sv.data == ',') {
      t.kind = TOK_COMMA;
      t.unknown = ',';
      t.loc = loc;
      loc.col++;
      l->loc = loc;
      break;
    }

    t.kind = TOK_UNKNOWN;
    t.unknown = *sv.data;
    t.loc = loc;
    loc.col++;
    l->loc = loc;
    break;
  }

  l->buffer = sv;
  return t;
}

bool lexer_expect_next_some_size(Lexer *l, Token_Kind *kinds, uisz kinds_count, Token *out) {
  static Ciao_Strut st = {0};
  Token t = lexer_next(l);
  st.len = 0;
  for (uisz i = 0; i < kinds_count; ++i) {
    if (t.kind == kinds[i]) {
      if (out != NULL) *out = t;
      return true;
    }
    const char *tname = token_kind_name(kinds[i]);
    if (st.len == 0) {
      ciao_st_push_zstr(&st, tname);
      continue;
    }
    ciao_st_push_fmt(&st, " or %s", tname);
  }
  ciao_st_push_null(&st);
  fprintf(stderr, Loc_Fmt" [ERROR] Expected %s but got %s\n", Loc_Arg(t.loc), st.items, token_kind_name(t.kind));
  return false;
}

