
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

static inline const char *token_kind_name(Token_Kind kind) {
  switch (kind) {
  case TOK_EOF:
    return "End of File";
  case TOK_COMMA:
    return "Comma";

  case TOK_IDENT:
    return "Identifier";
  case TOK_LABEL:
    return "Label";

  case TOK_INTEGER:
    return "Integer";
  case TOK_STRING:
    return "String";

  default:
    return "Unknown";
  }
}

void lexer_init(Lexer *l, const char *file_path, const char *buf, uisz buf_size) {
  l->file_path = file_path;
  l->buffer = ciao_sv_from_parts(buf, buf_size);
  l->loc = (Loc){ .row = 1, .col = 1, .file_path = file_path };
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
      while (len < sv.len && sv.data[len] != '\'') {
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

    if (isalpha(*sv.data) || *sv.data == '_') {
      Loc end_loc = loc;
      loc.sv = sv;
      uisz len = 0;
      while (len < sv.len && (isalnum(sv.data[len]) || sv.data[len] == '_')) {
        end_loc.col++;
        len++;
      }
      t.kind = TOK_IDENT;
      t.loc = loc;
      t.ident = ciao_sv_from_parts(sv.data, len);
      ciao_sv_chop_left(&sv, len);
      l->loc = end_loc;
      break;
    }

    if (*sv.data == '@') {
      Loc end_loc = loc;
      ciao_sv_chop_left(&sv, 1);
      loc.sv = sv;
      uisz len = 0;
      while (len < sv.len && ((len == 0 ? isalpha(sv.data[len]) : isalnum(sv.data[len])) || sv.data[len] == '_')) {
        end_loc.col++;
        len++;
      }
      t.kind = TOK_MACRO;
      t.loc = loc;
      t.ident = ciao_sv_from_parts(sv.data, len);
      ciao_sv_chop_left(&sv, len);
      l->loc = end_loc;
      break;
    }

    if (*sv.data == ':') {
      Loc end_loc = loc;
      ciao_sv_chop_left(&sv, 1);
      loc.sv = sv;
      uisz len = 0;
      while (len < sv.len && (sv.data[len] == '_' || (len == 0 ? isalpha(*sv.data) : isalnum(sv.data[len])))) {
        end_loc.col++;
        len++;
      }
      t.kind = TOK_LABEL;
      t.loc = loc;
      t.ident = ciao_sv_from_parts(sv.data, len);
      ciao_sv_chop_left(&sv, len);
      l->loc = end_loc;
      break;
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

bool lexer_expect_next_some(Lexer *l, Token_Kind *kinds, uisz kinds_count, Token *out) {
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

#define lexer_expect_next_one(l, kind, out) lexer_expect_next_some((l), (Token_Kind[]){ (kind) }, 1, (out))

