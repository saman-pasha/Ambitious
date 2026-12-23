/* src/js/compile.c -- a script's text into bytecode (src/js/js.h): a lexer, a parser to an
   AST in an index arena, the scopes resolved (each variable a frame slot, an environment
   cell when a closure captures it, or a global), and the code written function by
   function.

   The language: ES2020's statements and expressions, with classes (fields, accessors,
   static members, super), destructuring, spread and rest, default parameters, template
   literals, optional chaining and nullish coalescing, getters and setters, labels,
   for-in and for-of, generators (yield and yield*) and async functions (await), as
   functions, arrows and methods. Not read: async generators and for await, modules,
   with, BigInt and regular expressions' semantics (a literal makes a RegExp object
   whose methods throw), and direct eval. Each is a SyntaxError that names it. */
#include <stdlib.h>
#include <math.h>
#include "js.h"

/* a compile's mode beside js.h's JS_CC_*: a site's source read again to print it (js_site_text), code that parsed in
   its own place, so that no check of where it stands (super, new.target) refuses it */
#define JS_CC_SITE 99

/* ---- tokens ---- */

/* a statement's place, where V8 refuses declarations: an if's branch, a loop's or a with's body, a label's at a
   statement list's level, a label's inside one of those */
enum { SS_NONE, SS_IF, SS_LOOP, SS_LABEL, SS_LABEL_IN };

enum { T_EOF, T_NAME, T_NUM, T_STR, T_TEMPLATE, T_REGEX, T_PUNCT };
enum {
    P_LBRACE = 1, P_RBRACE, P_LPAREN, P_RPAREN, P_LBRACK, P_RBRACK, P_DOT, P_ELLIPSIS, P_SEMI, P_COMMA,
    P_LT, P_GT, P_LE, P_GE, P_EQ, P_NE, P_SEQ, P_SNE, P_PLUS, P_MINUS, P_STAR, P_SLASH, P_PERCENT, P_POW,
    P_INC, P_DEC, P_SHL, P_SAR, P_SHR, P_AMP, P_PIPE, P_CARET, P_BANG, P_TILDE, P_AND, P_OR, P_NULLISH,
    P_QUESTION, P_OPTCHAIN, P_COLON, P_ASSIGN, P_ADD_ASSIGN, P_SUB_ASSIGN, P_MUL_ASSIGN, P_DIV_ASSIGN,
    P_MOD_ASSIGN, P_POW_ASSIGN, P_SHL_ASSIGN, P_SAR_ASSIGN, P_SHR_ASSIGN, P_BAND_ASSIGN, P_BOR_ASSIGN,
    P_BXOR_ASSIGN, P_LAND_ASSIGN, P_LOR_ASSIGN, P_NULLISH_ASSIGN, P_ARROW, P_IN, P_INSTANCEOF
};

/* the keywords, by their atoms */
enum {
    K_BREAK, K_CASE, K_CATCH, K_CLASS, K_CONST, K_CONTINUE, K_DEBUGGER, K_DEFAULT, K_DELETE, K_DO, K_ELSE,
    K_EXPORT, K_EXTENDS, K_FALSE, K_FINALLY, K_FOR, K_FUNCTION, K_IF, K_IMPORT, K_IN, K_INSTANCEOF, K_LET,
    K_NEW, K_NULL, K_OF, K_RETURN, K_STATIC, K_SUPER, K_SWITCH, K_THIS, K_THROW, K_TRUE, K_TRY, K_TYPEOF,
    K_VAR, K_VOID, K_WHILE, K_WITH, K_YIELD, K_ASYNC, K_AWAIT, K_GET, K_SET, K_TARGET, K_CONSTRUCTOR,
    K_ARGUMENTS, K_SLICE, K_ENUM, K_EVAL, K_AS, K_FROM, K_META, K_ASSERT,
    K_IMPLEMENTS, K_INTERFACE, K_PACKAGE, K_PRIVATE, K_PROTECTED, K_PUBLIC, KW_N
};
static const char *const js_kw_names[KW_N] = {
    "break", "case", "catch", "class", "const", "continue", "debugger", "default", "delete", "do", "else",
    "export", "extends", "false", "finally", "for", "function", "if", "import", "in", "instanceof", "let",
    "new", "null", "of", "return", "static", "super", "switch", "this", "throw", "true", "try", "typeof",
    "var", "void", "while", "with", "yield", "async", "await", "get", "set", "target", "constructor",
    "arguments", "slice", "enum", "eval", "as", "from", "meta", "assert",
    "implements", "interface", "package", "private", "protected", "public" };
/* the reserved words among them: never a binding's name, even in sloppy code */
static const uint8_t js_kw_reserved[] = { K_BREAK, K_CASE, K_CATCH, K_CLASS, K_CONST, K_CONTINUE, K_DEBUGGER, K_DEFAULT,
    K_DELETE, K_DO, K_ELSE, K_EXPORT, K_EXTENDS, K_FALSE, K_FINALLY, K_FOR, K_FUNCTION, K_IF, K_IMPORT, K_IN, K_INSTANCEOF,
    K_NEW, K_NULL, K_RETURN, K_SUPER, K_SWITCH, K_THIS, K_THROW, K_TRUE, K_TRY, K_TYPEOF, K_VAR, K_VOID, K_WHILE, K_WITH,
    K_ENUM };

/* oct: a number or a string strict code refuses (JL_*) */
typedef struct jtok { uint32_t type, op, start, end, line, nl, str, aux, oct; double num; } jtok;
enum { JL_NONE, JL_OCTAL, JL_ZERO_DECIMAL, JL_OCTAL_ESCAPE, JL_8_9 };

/* ---- the AST ---- */

enum {
    N_NONE, N_NUM, N_STR, N_TEMPLATE, N_REGEX, N_IDENT, N_THIS, N_SUPER_MEMBER, N_SUPER_CALL, N_NEW_TARGET,
    N_ARRAY, N_OBJECT, N_PROP, N_FUNC, N_CLASS, N_UNARY, N_UPDATE, N_BINARY, N_LOGICAL, N_COND, N_ASSIGN,
    N_SEQ, N_MEMBER, N_CALL, N_NEW, N_SPREAD, N_HOLE, N_CHAIN, N_PATTERN_OBJ, N_PATTERN_ARR, N_PELEM,
    N_PARAM,
    N_VAR, N_DECL, N_EXPR, N_BLOCK, N_IF, N_FOR, N_FORIN, N_WHILE, N_DO, N_RETURN, N_BREAK, N_CONTINUE,
    N_THROW, N_TRY, N_SWITCH, N_CASE, N_LABEL, N_EMPTY, N_FUNCDECL, N_CLASSDECL,
    N_YIELD,           /* a its operand (0: none), op 1 for yield* */
    N_AWAIT,           /* a its operand */
    N_WITH,            /* a its object, b its body, s the body's scope (its object's cell there) */
    N_EXPORT_DEFAULT,  /* a its expression, b the default binding's declaration */
    N_IMPORT_META,
    N_IMPORT_CALL,     /* a the specifier, b the options (0: none) */
    N_PRIV_NAME        /* #x before in: a its hidden binding's read, s its name */
};
/* N_PROP's kinds */
enum { PK_INIT, PK_GET, PK_SET, PK_METHOD, PK_SPREAD, PK_FIELD, PK_COVER, PK_BLOCK };
#define NF_COMPUTED 1      /* a member's or a property's key is an expression */
#define NF_OPTIONAL 2      /* ?. */
#define NF_STATIC 4
#define NF_PREFIX 8
#define NF_REST 16
#define NF_EVAL 32         /* a call of eval by its name: a direct eval, s its site's scope */
#define NF_PROTO 64        /* an object literal's __proto__: v (not computed, not shorthand, not a method): its prototype */
#define NF_SHORT 256       /* an object literal's shorthand property ({a}, {a = 1}) */
#define NF_TRAIL 512       /* an array or an object literal written with a comma after its last element */
#define NF_PRIVATE 128     /* a member's key a private name (#x), computed from b (its hidden binding's read), s its name;
                              a class element's: c its private name's record, plus one */

/* pos and, where a node keeps it there, d: the source of an expression an error names
   (src/js/js.h's js_site): a call's callee, new's, a spread's operand (N_SPREAD), a
   for-of's value (N_FORIN), a declaration's initializer (N_DECL), an assignment's value
   (N_ASSIGN), from pos to d. num: where V8's errors place the node (v8_pos), but a number's, whose value it is and
   which has its place in pos */
typedef struct jnode { uint16_t k, op; uint32_t a, b, c, d, line, s, pos; double num; } jnode;

/* SC_EVAL: an eval's top-level lexical scope, its var and function declarations hoisted
   past it to the scope beneath */
enum { SC_SCRIPT, SC_FUNC, SC_BLOCK, SC_SELF, SC_EVAL };
/* dyn: a with's object or a sloppy function's eval vars, the cell's declaration (names
   passing the scope are looked for there first); synth: a scope of a direct eval's caller,
   its cells the caller's (the site's bindings); first and last: its declarations' list, in their order (decls'
   next) */
/* catchp: a catch clause's scope, 1 its parameter a name, 2 a pattern */
/* (dead: a for-in's or a for-of's scope of its names while they are dead, dead_names) */
typedef struct jscope { uint32_t parent, fn, kind, has_env, nenv, first, dyn, synth, last, catchp, dead; } jscope;
/* D_EV: a sloppy function's eval vars object; D_WITH: a with's object; D_EVALVAR: a var or
   function a sloppy direct eval's code declares in its caller's function (that object's) */
enum { D_VAR, D_LET, D_CONST, D_FUNC, D_PARAM, D_CLASS, D_SELF, D_ARGS, D_EV, D_WITH, D_EVALVAR,
       D_IMPORT,                         /* an imported name: param its binding (vm->mod_binds) */
       D_TDZ,                            /* a parameter (or a name in its pattern) that a parameter before it reads: checked, as a let is */
       D_DEAD,                           /* a loop's name as the value it iterates sees it (dead_names): a let never set, once read there */
       D_CATCH };                        /* a catch's parameter, a name, round a direct eval: a let whose name a var of the eval's may have (B.3.4) */
#define JS_SYNTH_FN 0xFFFFFFFFu            /* a synthetic declaration's function: none of this unit's */
/* priv: the private name (plus one) whose symbol the declaration holds */
typedef struct jdecl { uint32_t scope, atom, kind, captured, slot, next, fn, param, init, envslot, priv; } jdecl;
/* the scopes' names: the scope whose list holds a declaration, its name, the first such declaration (0: a free entry) */
typedef struct jdkey { uint32_t scope, atom, decl; } jdkey;
typedef struct jref { uint32_t scope, atom, decl, fn; } jref;
#define FN_EXPR 0x10000            /* a concise arrow's body: an expression */
#define FN_FIELDS 0x20000          /* a class's field initializer */
#define FN_DEFAULT_CTOR 0x40000    /* a class's constructor, not written */
#define FN_PARAMS 0x80000          /* its parameters being read: no yield or await there */
#define FN_STATIC 0x100000         /* a class's static initializer: its static fields and blocks in order, the class its this */
#define FN_BLOCK 0x200000          /* a class's static block: a method of its own, its body the block's statements */
#define FN_ANONYM 0x400000         /* the Function constructor's function, "anonymous" by name, nameless in a stack */
/* dup: a name two of its parameters bind (the first such), for the checks strict code, an arrow, a method and a
   non-simple list make */
typedef struct jfn {
    uint32_t params, nparams, body, scope, flags, name, line, src_start, src_end, parent, id, nslots, cls, args_decl, nformal;
    uint32_t dup;
    uint32_t begin;                   /* where V8 has it begin: its parameters' parenthesis, an arrow's first token */
    uint32_t brace;                   /* its body's closing brace (a class's constructor's text is the class's) */
    uint32_t infer;                   /* the name V8 infers for it: its place in vm->infer, plus one (0: none) */
    uint32_t pos;                     /* its positions' table in vm->pos, plus one (0: none) */
    uint32_t deep;                    /* how far past JS_NEST_MAX levels its source nests (nest_in) */
    uint32_t pref, pdecl;             /* a list of parameters not simple: the references and the declarations made up to its end
                                         (else 0): those of the parameters are before them */
} jfn;
/* a class: its name, heritage, constructor, members; its fields' function and its static initializer (0: none); its
   declaration's outer binding; its own scope, whose inner binding of its name is immutable */
/* h_first, h_end: the references its heritage made (refs h_first up to h_end), which see its scope's inner name but not
   its private names: the heritage is read in the enclosing class's private environment; pfirst and plast: its private
   names (each plus one), chained by their pnext */
typedef struct jclass { uint32_t name, extends, ctor, members, nmembers, fields_fn, line, decl, nfields, scope, inner, static_fn, h_first, h_end, pfirst, plast; } jclass;
/* a class's private name (#x): kind its PV_ flags (an accessor's getter and setter one name), its class (plus one), the
   binding of its class's scope that holds its symbol (a new one each time the class is made: decl, atom hidden), a
   method's or an accessor's functions' bindings, and for an instance's method or accessor the reads the fields function
   installs them by (ident nodes of that function) */
enum { PV_FIELD = 1, PV_METHOD = 2, PV_GET = 4, PV_SET = 8, PV_STATIC = 16 };
typedef struct jpriv {
    uint32_t name, cls, kind, decl, hidden, fn_decl, get_decl, set_decl, line;
    uint32_t isym, ifn, iget, iset;
    uint32_t pnext;                   /* its class's next private name, plus one (0: the last) */
} jpriv;

/* the code generator's open contexts, innermost last. A loop's label is 1 when its
   iterator is on the stack (for-in), 2 for a for-of's, whose CX_ITER is just below it:
   the handler that closes the iterator when an exception leaves the loop */
/* CX_PAT: an array pattern's elements, its value's iterator in the slot label */
enum { CX_ENV, CX_TRY, CX_FINALLY, CX_ITER, CX_LOOP, CX_SWITCH, CX_LABEL, CX_PAT };
typedef struct jctx { uint32_t kind, node, label, brk, cont, cont_pc, has_cont; } jctx;

/* a module's import (its request, the name imported, 0 the namespace; the local name's
   declaration) and export (JX_*, its name, the local name's atom or declaration, the
   request and the name imported there) as the parser reads them */
typedef struct jmimp { uint32_t req, name, decl; } jmimp;
typedef struct jmexp { uint32_t kind, name, local, req, import; } jmexp;
/* how V8 names a pattern's value in its errors (pat_name): as an object pattern's, as an array pattern's, its source;
   by: an object pattern that is a property's value in a pattern whose value is so named (kind that value's own name,
   key the property's, 0 none V8 says) */
typedef struct jpname { uint32_t okind, akind, start, end, key, kind, by; } jpname;
/* a value an iteration takes, its code being written: its place, its source, the iteration's words (JSS_AWAITED,
   JSS_INTERMEDIATE) */
typedef struct jiter { uint32_t place, start, end, kind; } jiter;

typedef struct js_cc {
    vector<jnode> nodes;
    vector<uint32_t> lists;
    vector<uint32_t> tmp;
    vector<jscope> scopes;
    vector<jdecl> decls;
    vector<jref> refs;
    vector<jfn> fns;
    vector<jclass> classes;
    vector<jpriv> privs;
    vector<jctx> ctx;
    vector<uint32_t> mreqs;           /* a module's requests' specifiers (strings), each once */
    vector<jmimp> mimps;
    vector<jmexp> mexps;
    vector<uint32_t> export_names;    /* the names an export's declaration declares */
    vector<uint32_t> plabels;         /* the labels the parser is inside: each its name, then its function */
    vector<uint32_t> pnames;          /* the names the parameters being read bind (those declared in pn_scope) */
    vector<uint8_t> paren;            /* paren[n]: node n was written in parentheses */
    /* the scopes a var passed through on its way to its function's (scope, name, its declaration): a lexical
       declaration of the name there after it is V8's redeclaration error. Apart from dkeys, which resolve names */
    vector<jdkey> vkeys;
    /* the indexes that keep the compile linear: the scopes' names (open addressing, at most half full: ndkeys of
       them held), each function's declarations in their order (fn_decl[f] its first, decl_next the next), each
       scope's class (plus one: the first whose scope it is) */
    vector<jdkey> dkeys;
    vector<uint32_t> fn_decl, decl_next, scope_cls;
    uint32_t ndkeys;
    jtok tok, prev;
    uint32_t pos, line, cur_fn, cur_scope, script, gen_fn, nslots, chain, in_class, in_fields;
    uint32_t mode;                    /* JS_CC_*: what is read */
    uint32_t ndyn;                    /* the dynamic scopes' count: names checked against them */
    uint32_t nsynth;                  /* a direct eval's synthetic scopes: 1..nsynth */
    uint32_t ev_atom, with_atom;      /* the cells' names, which no source can write */
    uint32_t default_atom;            /* a module's default export's binding */
    uint32_t exporting, tla;          /* an export's declaration being read; a module's top-level await */
    uint32_t completion;              /* an eval's completion value: its slot in function 0, plus one */
    uint32_t src_base;                /* where the source will be in vm->src (its sites' offsets are from there) */
    uint32_t url, nurl;               /* its sourceURL comment's name (lx_magic) */
    /* how the pattern gen_pattern begins next names its value in V8's errors (pat_name) */
    jpname pat;
    uint32_t pat_of;                  /* the loop whose target is written next a for-of */
    /* the values a for-of, an array's spread, an array pattern or a yield* iterates whose code is being written, the
       outermost first: V8 words an error at the place of one as that iteration's (site_put, iter_named) */
    vector<jiter> iters;
    uint32_t follow;                  /* the statements of a generator V8's printer reads after the one being written */
    /* js_site_text's: calls printed without (...); the place whose calls it tells of, and whether it met one */
    uint32_t pr_bare, pr_place, pr_call;
    uint32_t kw[KW_N];
    uint32_t kw_map[32];              /* a bit for each of them, by its atom's last ten bits: a name without one is no keyword */
    uint32_t depth;                   /* the parser's nesting (nest_in) */
    uint32_t held;                    /* the values of the calls and the arrays being written, on the stack (JS_HELD_MAX) */
    uint32_t too_deep;                /* the error is V8's RangeError: the C stack at its floor (cc_room) */
    uint32_t lex_oct;                 /* the escapes a string literal had (JL_*): the worst so far */
    uint32_t pn_scope;                /* the scope whose declarations go to pnames, plus one (0: none) */
    uint32_t arrow_end;               /* the arrow function p_primary just returned (no operator applies to it) */
    uint32_t ssc;                     /* the place of the statement p_stmt reads next (SS_*): what may not stand there */
    uint32_t nvkeys;
    uint32_t no_pow;                  /* the unary operand being read leaves ** to its operator (V8's early error) */
    uint32_t tpl_bad;                 /* a template part's escape no cooked string has (TB_*: 0 none) */
    vector<uint32_t> bfns;            /* sloppy code's functions declared in blocks (N_FUNCDECL nodes), for block_fn_vars */
    uint32_t in_heritage;             /* a class's heritage being read: strict code */
    uint32_t asn_start;               /* where the assignment expression being read begins: an arrow function is one whole */
    uint32_t noin;                    /* whether that expression leaves in to a for's head */
    uint32_t tail, nl_arrow;          /* the expression read next ends the one around it (an argument's: args_nl_arrow); one
                                         ended at an arrow on a line of its own */
    uint32_t await_head;              /* the error is of await where an async arrow's head makes it an operator */
    uint32_t sub_start, sub_rest;     /* a declared pattern's element read as an expression (its place, plus one); an object's
                                         rest element in an arrow's head is read next */
    /* V8's inference of nameless functions' names (inf_open): the names the expressions open now have passed (an atom
       twice, plus one for a variable's), the functions waiting for one, the open expressions' count, where the
       function being read began its own (the first name, the first function), that function (plus one: none), and the
       token a function begun at which V8 compiles with the code around it */
    vector<uint32_t> inf_names, inf_fns;
    uint32_t inf_depth, inf_nbase, inf_fbase, inf_in, likely;
    int err;
    uint32_t err_line;
    char errmsg[240];
} js_cc;

/* asn_start in a class's heritage: no arrow function is read there */
#define JS_NO_ARROW 0xFFFFFFFEu

/* every routine's context (__const for const: toolchain/REPORT.md, finding 45) */
#define CC js_vm *vm, __const char *src, uint32_t srcn, js_cc *cc
#define CCA vm, src, srcn, cc

static void cc_error(js_cc *cc, uint32_t line, const char *m) {
    if (cc->err) return;
    cc->err = 1;
    cc->err_line = line;
    cc->await_head = 0;
    snprintf(cc->errmsg, sizeof cc->errmsg, "%s", m);
}
/* the error found replaced by the one V8 has there */
static void cc_reword(js_cc *cc, const char *m) { snprintf(cc->errmsg, sizeof cc->errmsg, "%s", m); }
#define REST_BINDING "`...` must be followed by an identifier in declaration contexts"
#define BAD_TARGET "Invalid destructuring assignment target"
#define BAD_PROPERTY "Illegal property in declaration context"
/* is an arrow function's parameters' list being read? */
static int in_head(js_cc *cc) { return (cc->fns[cc->cur_fn].flags & (JF_ARROW | FN_PARAMS)) == (JF_ARROW | FN_PARAMS); }

/* ---- the lexer ---- */

/* an identifier's ASCII characters (a backslash begins an escape); beyond ASCII lx_id_at */
static int lx_idstart(uint8_t c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '$' || c == '_' || c == '\\'; }
static int lx_idchar(uint8_t c) { return lx_idstart(c) || (c >= '0' && c <= '9'); }
/* ... and is it a plain one, no escape's? */
static int lx_plain(uint8_t c) {
    uint8_t l = (uint8_t)(c | 32);
    return (l >= 'a' && l <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '$';
}
static int lx_hex(uint8_t c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }

static void lx_push_cp(vector<uint16_t> *u, uint32_t cp) {
    if (cp >= 0x10000) {
        push(u, (uint16_t)(0xD800 + ((cp - 0x10000) >> 10)));
        push(u, (uint16_t)(0xDC00 + ((cp - 0x10000) & 0x3FF)));
    } else push(u, (uint16_t)cp);
}
/* a code point as UTF-8 */
static void lx_put_utf8(vector<char> *b, uint32_t cp) {
    if (cp < 0x80) { push(b, (char)cp); return; }
    if (cp < 0x800) { push(b, (char)(0xC0 | cp >> 6)); push(b, (char)(0x80 | (cp & 0x3F))); return; }
    if (cp < 0x10000) { push(b, (char)(0xE0 | cp >> 12)); push(b, (char)(0x80 | (cp >> 6 & 0x3F))); push(b, (char)(0x80 | (cp & 0x3F))); return; }
    push(b, (char)(0xF0 | cp >> 18));
    push(b, (char)(0x80 | (cp >> 12 & 0x3F)));
    push(b, (char)(0x80 | (cp >> 6 & 0x3F)));
    push(b, (char)(0x80 | (cp & 0x3F)));
}

/* one UTF-8 character at src[i]: its code point, its length in *k */
static uint32_t lx_utf8(const char *src, uint32_t srcn, uint32_t i, uint32_t *k) {
    uint32_t c = (uint8_t)src[i];
    *k = 1;
    if (c < 0x80) return c;
    if (c >= 0xC2 && c <= 0xDF && i + 1 < srcn) { *k = 2; return (c & 0x1F) << 6 | ((uint8_t)src[i + 1] & 0x3F); }
    if (c >= 0xE0 && c <= 0xEF && i + 2 < srcn) { *k = 3; return (c & 0x0F) << 12 | ((uint8_t)src[i + 1] & 0x3F) << 6 | ((uint8_t)src[i + 2] & 0x3F); }
    if (c >= 0xF0 && c <= 0xF4 && i + 3 < srcn) {
        *k = 4;
        return (c & 0x07) << 18 | ((uint8_t)src[i + 1] & 0x3F) << 12 | ((uint8_t)src[i + 2] & 0x3F) << 6 | ((uint8_t)src[i + 3] & 0x3F);
    }
    return 0xFFFD;
}

/* WhiteSpace beyond ASCII: U+FEFF and the space separators (Zs, unchanged since Unicode 6.3) */
static int lx_space(uint32_t cp) {
    return cp == 0xA0 || cp == 0x1680 || (cp >= 0x2000 && cp <= 0x200A) || cp == 0x202F || cp == 0x205F || cp == 0x3000 || cp == 0xFEFF;
}
/* does an identifier begin (part: go on) with the character at src[i]? Beyond ASCII its code
   point's ID_Start (ID_Continue, ZWNJ, ZWJ), src/js/unicode.h's; *k its length */
static int lx_id_at(const char *src, uint32_t srcn, uint32_t i, int part, uint32_t *k) {
    uint8_t c = (uint8_t)src[i];
    *k = 1;
    if (c < 0x80) return part ? lx_idchar(c) : lx_idstart(c);
    uint32_t cp = lx_utf8(src, srcn, i, k);
    return part ? js_uni_id_part(cp) : js_uni_id_start(cp);
}

/* a template part's escape with no cooked string (V8's words, when the template has no tag) */
enum { TB_NONE, TB_OCTAL, TB_8_9, TB_UNICODE, TB_HEX, TB_CODEPOINT };
static const char *const js_tb_msgs[] = { 0, "Octal escape sequences are not allowed in template strings.",
    "\\8 and \\9 are not allowed in template strings.", "Invalid Unicode escape sequence",
    "Invalid hexadecimal escape sequence", "Undefined Unicode code-point" };
/* an escape's error: a template's kept for its parser (str 2), else the lexer's */
static void lx_esc_err(js_cc *cc, int str, uint32_t tb, const char *m) {
    if (str == 2) { if (!cc->tpl_bad) cc->tpl_bad = tb; }
    else cc_error(cc, cc->line, m);
}

/* an escape after a backslash at src[i] (the character after it): into u; the index after it. str: 0 a name's, 1 a
   string's (legacy octal), 2 a template's (its errors kept: lx_esc_err) */
static uint32_t lx_escape(CC, uint32_t i, vector<uint16_t> *u, int str) {
    if (i >= srcn) { cc_error(cc, cc->line, "Invalid or unexpected token"); return i; }
    char c = src[i];
    if (c == 'n') { push(u, (uint16_t)'\n'); return i + 1; }
    if (c == 't') { push(u, (uint16_t)'\t'); return i + 1; }
    if (c == 'r') { push(u, (uint16_t)'\r'); return i + 1; }
    if (c == 'b') { push(u, (uint16_t)'\b'); return i + 1; }
    if (c == 'f') { push(u, (uint16_t)'\f'); return i + 1; }
    if (c == 'v') { push(u, (uint16_t)0x0B); return i + 1; }
    if (c == '0' && !(i + 1 < srcn && src[i + 1] >= '0' && src[i + 1] <= '9')) { push(u, (uint16_t)0); return i + 1; }
    if (str == 2 && c >= '0' && c <= '9') {
        /* a template has no octal escape, nor \8 and \9 */
        lx_esc_err(cc, 2, c >= '8' ? TB_8_9 : TB_OCTAL, 0);
        push(u, (uint16_t)c);
        return i + 1;
    }
    if (str && c >= '0' && c <= '7') {
        /* a legacy octal escape: \0 to \377, up to three digits after a 0 to 3, two after a 4 to 7 */
        uint32_t v = (uint32_t)(c - '0'), j = i + 1, nd = 1, max = c <= '3' ? 3 : 2;
        while (nd < max && j < srcn && src[j] >= '0' && src[j] <= '7') { v = v * 8 + (uint32_t)(src[j] - '0'); j++; nd++; }
        push(u, (uint16_t)v);
        cc->lex_oct = JL_OCTAL_ESCAPE;
        return j;
    }
    if (str && (c == '8' || c == '9')) {
        push(u, (uint16_t)c);
        if (cc->lex_oct != JL_OCTAL_ESCAPE) cc->lex_oct = JL_8_9;
        return i + 1;
    }
    if (c == 'x') {
        int h1 = i + 1 < srcn ? lx_hex((uint8_t)src[i + 1]) : -1, h2 = i + 2 < srcn ? lx_hex((uint8_t)src[i + 2]) : -1;
        if (h1 < 0 || h2 < 0) { lx_esc_err(cc, str, TB_HEX, "Invalid hexadecimal escape sequence"); return i + 1; }
        push(u, (uint16_t)(h1 * 16 + h2));
        return i + 3;
    }
    if (c == 'u') {
        uint32_t cp = 0;
        if (i + 1 < srcn && src[i + 1] == '{') {
            /* V8's words: a digit missing, or no } before the end, an invalid sequence; past U+10FFFF none defined */
            uint32_t j = i + 2;
            while (j < srcn && src[j] != '}') {
                int h = lx_hex((uint8_t)src[j]);
                if (h < 0) { lx_esc_err(cc, str, TB_UNICODE, "Invalid Unicode escape sequence"); return j; }
                if (cp > 0x10FFFF) { lx_esc_err(cc, str, TB_CODEPOINT, "Undefined Unicode code-point"); return j; }
                cp = cp * 16 + (uint32_t)h;
                j++;
            }
            if (j >= srcn || j == i + 2) { lx_esc_err(cc, str, TB_UNICODE, "Invalid Unicode escape sequence"); return j; }
            if (cp > 0x10FFFF) { lx_esc_err(cc, str, TB_CODEPOINT, "Undefined Unicode code-point"); return j + 1; }
            lx_push_cp(u, cp);
            return j + 1;
        }
        for (uint32_t j = 1; j <= 4; j++) {
            int h = i + j < srcn ? lx_hex((uint8_t)src[i + j]) : -1;
            if (h < 0) { lx_esc_err(cc, str, TB_UNICODE, "Invalid Unicode escape sequence"); return i + j; }
            cp = cp * 16 + (uint32_t)h;
        }
        push(u, (uint16_t)cp);
        return i + 5;
    }
    if (c == '\r') { if (i + 1 < srcn && src[i + 1] == '\n') i++; cc->line++; return i + 1; }
    if (c == '\n') { cc->line++; return i + 1; }
    uint32_t k;
    uint32_t cp = lx_utf8(src, srcn, i, &k);
    if (cp == 0x2028 || cp == 0x2029) return i + k;
    lx_push_cp(u, cp);
    return i + k;
}

/* a line terminator at i (LF, CR, and U+2028 and U+2029 in UTF-8): one for automatic semicolons, a comment's end and
   a string's, as LF is */
static int lx_line_term(const char *src, uint32_t srcn, uint32_t i) {
    if (src[i] == '\n' || src[i] == '\r') return 1;
    return (uint8_t)src[i] == 0xE2 && i + 2 < srcn && (uint8_t)src[i + 1] == 0x80 && ((uint8_t)src[i + 2] == 0xA8 || (uint8_t)src[i + 2] == 0xA9);
}

/* a single-line comment's end from i: its line terminator's place (not past it) */
static uint32_t lx_line_end(const char *src, uint32_t srcn, uint32_t i) {
    while (i < srcn && !lx_line_term(src, srcn, i)) i++;
    return i;
}

/* a template's characters from i to its next ` or ${: the token's string; aux 1 when it ends the template */
static void lx_template(CC, uint32_t i) {
    jtok t;
    memset(&t, 0, sizeof t);
    t.type = T_TEMPLATE;
    t.start = i;
    t.line = cc->line;
    cc->tpl_bad = TB_NONE;
    vector<uint16_t> u;
    for (;;) {
        if (i >= srcn) { cc_error(cc, t.line, "Unexpected end of input"); break; }
        char c = src[i];
        if (c == '`') { t.aux = 1; i++; break; }
        if (c == '$' && i + 1 < srcn && src[i + 1] == '{') { t.aux = 0; i += 2; break; }
        if (c == '\\') { i = lx_escape(CCA, i + 1, &u, 2); continue; }
        if (c == '\r') { push(u, (uint16_t)'\n'); if (i + 1 < srcn && src[i + 1] == '\n') i++; cc->line++; i++; continue; }
        if (c == '\n') cc->line++;
        uint32_t k;
        uint32_t cp = lx_utf8(src, srcn, i, &k);
        lx_push_cp(&u, cp);
        i += k;
    }
    t.str = js_str_new(vm, data(u), len(u));
    t.oct = cc->tpl_bad;
    t.end = i;
    cc->prev = cc->tok;
    cc->tok = t;
    cc->pos = i;
}

/* the white space at i: its bytes, 0 for none */
static uint32_t lx_ws(const char *src, uint32_t srcn, uint32_t i) {
    uint8_t c = i < srcn ? (uint8_t)src[i] : 0;
    uint32_t k = 1;
    if (c == ' ' || c == '\t' || c == 0x0B || c == 0x0C) return 1;
    return c >= 0x80 && lx_space(lx_utf8(src, srcn, i, &k)) ? k : 0;
}
/* a comment after its "//#" or "//@", at i: " sourceURL=NAME" names the source for V8's errors (the last such comment's;
   one whose name has white space in it, or none, takes the name away) */
static void lx_magic(const char *src, uint32_t srcn, js_cc *cc, uint32_t i) {
    uint32_t end = lx_line_end(src, srcn, i), k = lx_ws(src, srcn, i);
    i += k;
    if (!k || i + 10 > end || memcmp(src + i, "sourceURL=", 10) != 0) return;
    i += 10;
    for (k = lx_ws(src, srcn, i); i < end && k; k = lx_ws(src, srcn, i)) i += k;
    uint32_t s = i;
    while (i < end && !lx_ws(src, srcn, i)) { lx_utf8(src, srcn, i, &k); i += k; }
    uint32_t e = i;
    for (k = lx_ws(src, srcn, i); i < end && k; k = lx_ws(src, srcn, i)) i += k;
    cc->url = s;
    cc->nurl = i < end ? 0 : e - s;
}

static void lx(CC) {
    cc->prev = cc->tok;
    jtok t;
    memset(&t, 0, sizeof t);
    uint32_t i = cc->pos;
    int nl = 0;
    while (i < srcn) {
        uint8_t c = (uint8_t)src[i];
        uint32_t k = 1;
        if (c == '\n') { nl = 1; cc->line++; i++; }
        else if (c == '\r') { nl = 1; cc->line++; i++; if (i < srcn && src[i] == '\n') i++; }
        else if (c == ' ' || c == '\t' || c == 0x0B || c == 0x0C) i++;
        else if (c == 0xE2 && lx_line_term(src, srcn, i)) { nl = 1; cc->line++; i += 3; }
        else if (c >= 0x80 && lx_space(lx_utf8(src, srcn, i, &k))) i += k;
        else if (c == '/' && i + 1 < srcn && src[i + 1] == '/') {
            if (i + 3 < srcn && (src[i + 2] == '#' || src[i + 2] == '@')) lx_magic(src, srcn, cc, i + 3);
            i = lx_line_end(src, srcn, i);
        }
        else if (c == '/' && i + 1 < srcn && src[i + 1] == '*') {
            /* a line terminator inside makes the comment one (CR LF one line) */
            i += 2;
            while (i + 1 < srcn && !(src[i] == '*' && src[i + 1] == '/')) {
                if (src[i] == '\n' || (src[i] == '\r' && src[i + 1] != '\n')) { nl = 1; cc->line++; }
                else if ((uint8_t)src[i] == 0xE2 && lx_line_term(src, srcn, i)) { nl = 1; cc->line++; i += 2; }
                i++;
            }
            if (i + 1 >= srcn) { cc_error(cc, cc->line, "Invalid or unexpected token"); i = srcn; break; }
            i += 2;
        } else if ((c == '<' && i + 3 < srcn && src[i + 1] == '!' && src[i + 2] == '-' && src[i + 3] == '-') ||
                   (c == '-' && (nl || cc->tok.type == T_EOF) && i + 2 < srcn && src[i + 1] == '-' && src[i + 2] == '>')) {
            if (cc->mode == JS_CC_MODULE) { cc_error(cc, cc->line, "HTML comments are not allowed in modules"); break; }
            i = lx_line_end(src, srcn, i);
        }
        else break;
    }
    t.start = i;
    t.line = cc->line;
    t.nl = (uint32_t)nl;
    if (i >= srcn || cc->err) {
        t.type = T_EOF;
        t.end = i;
        cc->tok = t;
        cc->pos = i;
        return;
    }
    uint8_t c = (uint8_t)src[i];
    uint32_t idk = 1;
    if ((c < 0x80 ? lx_idstart(c) : lx_id_at(src, srcn, i, 0, &idk)) || c == '#') {
        /* a plain ASCII name, as nearly all are: its atom looked for by the source's own characters */
        uint32_t i0 = i;
        if (c == '#') i++;
        if (i < srcn && lx_plain((uint8_t)src[i]) && !(src[i] >= '0' && src[i] <= '9')) {
            while (i < srcn && lx_plain((uint8_t)src[i])) i++;
            if (i >= srcn || ((uint8_t)src[i] < 0x80 && src[i] != '\\')) {
                t.type = T_NAME;
                t.str = js_atom_utf8(vm, src + i0, i - i0);
                t.end = i;
                cc->tok = t;
                cc->pos = i;
                return;
            }
        }
        i = i0;
        /* a name: its characters (escapes read) as UTF-8, then its atom. Each is an
           identifier's, escaped or not: ID_Start first, ID_Continue after (ASCII's here,
           the rest by lx_id_at) */
        vector<char> b;
        uint32_t nc = 0;
        if (c == '#') { push(b, '#'); i++; }
        while (i < srcn) {
            uint8_t ch = (uint8_t)src[i];
            if (ch < 0x80 && ch != '\\') {
                if (!(nc ? lx_idchar(ch) : lx_idstart(ch))) break;
                push(b, src[i]);
                i++;
                nc++;
                continue;
            }
            if (ch == '\\') {
                vector<uint16_t> u;
                if (i + 1 >= srcn || src[i + 1] != 'u') { cc_error(cc, cc->line, "Invalid or unexpected token"); break; }
                i = lx_escape(CCA, i + 1, &u, 0);
                if (cc->err) break;
                /* its code point (a pair whole) */
                uint32_t cp = len(u) ? at(u, 0) : 0;
                if (len(u) == 2) cp = 0x10000 + ((cp - 0xD800) << 10) + (at(u, 1) - 0xDC00u);
                int ok = cp < 0x80 ? cp != '\\' && (nc ? lx_idchar((uint8_t)cp) : lx_idstart((uint8_t)cp)) : nc ? js_uni_id_part(cp) : js_uni_id_start(cp);
                if (!ok) { cc_error(cc, cc->line, "Invalid or unexpected token"); break; }
                lx_put_utf8(&b, cp);
                nc++;
                t.aux = 1;
                continue;
            }
            uint32_t k = 1;
            if (!lx_id_at(src, srcn, i, nc > 0, &k)) break;
            for (uint32_t q = 0; q < k; q++) push(b, src[i + q]);
            i += k;
            nc++;
        }
        if (c == '#' && len(b) == 1) cc_error(cc, cc->line, "Invalid or unexpected token");
        t.type = T_NAME;
        t.str = js_atom(vm, js_str_utf8(vm, data(b), len(b)));
    } else if ((c >= '0' && c <= '9') || (c == '.' && i + 1 < srcn && src[i + 1] >= '0' && src[i + 1] <= '9')) {
        t.type = T_NUM;
        if (c == '0' && i + 1 < srcn && (src[i + 1] == 'x' || src[i + 1] == 'X' || src[i + 1] == 'o' || src[i + 1] == 'O' || src[i + 1] == 'b' || src[i + 1] == 'B')) {
            int base = src[i + 1] == 'x' || src[i + 1] == 'X' ? 16 : src[i + 1] == 'o' || src[i + 1] == 'O' ? 8 : 2;
            double v = 0;
            int digits = 0;
            i += 2;
            while (i < srcn) {
                if (src[i] == '_') {
                    int after = i + 1 < srcn && lx_hex((uint8_t)src[i + 1]) >= 0 && lx_hex((uint8_t)src[i + 1]) < base;
                    if (!digits) { cc_error(cc, cc->line, "Invalid or unexpected token"); break; }
                    if (i + 1 < srcn && src[i + 1] == '_') { cc_error(cc, cc->line, "Only one underscore is allowed as numeric separator"); break; }
                    if (!after) { cc_error(cc, cc->line, "Numeric separators are not allowed at the end of numeric literals"); break; }
                    i++;
                    continue;
                }
                int d = lx_hex((uint8_t)src[i]);
                if (d < 0 || d >= base) break;
                v = v * base + d;
                digits++;
                i++;
            }
            if (!digits) cc_error(cc, cc->line, "Invalid or unexpected token");
            t.num = v;
        } else {
            /* 0 then digits: a legacy octal literal when they are 0 to 7 (017: its value octal, never a fraction or
               an exponent, so 01.a is (01).a), else a decimal with a leading zero (018 is 18, 019.5 is 19.5); in
               neither a separator. Else a decimal literal, a separator between two digits alone */
            char nb[400];
            uint32_t k = 0;
            int lead0 = c == '0' && i + 1 < srcn && ((src[i + 1] >= '0' && src[i + 1] <= '9') || src[i + 1] == '_');
            int octal = 0;
            if (lead0) {
                if (src[i + 1] == '_') cc_error(cc, cc->line, "Numeric separator can not be used after leading 0.");
                octal = 1;
                for (uint32_t q = i + 1; q < srcn && src[q] >= '0' && src[q] <= '9'; q++) if (src[q] >= '8') octal = 0;
                t.oct = octal ? JL_OCTAL : JL_ZERO_DECIMAL;
            }
            if (octal) {
                double v = 0;
                i++;
                while (i < srcn && src[i] >= '0' && src[i] <= '7') { v = v * 8 + (src[i] - '0'); i++; }
                t.num = v;
                if (i < srcn && src[i] == '_') cc_error(cc, cc->line, "Invalid or unexpected token");
            } else {
                int dot = 0, expo = 0;
                while (i < srcn && k + 2 < sizeof nb) {
                    char d = src[i];
                    if (d == '_') {
                        int before = k > 0 && nb[k - 1] >= '0' && nb[k - 1] <= '9';
                        int after = i + 1 < srcn && src[i + 1] >= '0' && src[i + 1] <= '9';
                        if (i + 1 < srcn && src[i + 1] == '_') { cc_error(cc, cc->line, "Only one underscore is allowed as numeric separator"); break; }
                        if (!after) { cc_error(cc, cc->line, "Numeric separators are not allowed at the end of numeric literals"); break; }
                        if (!before || lead0) { cc_error(cc, cc->line, "Invalid or unexpected token"); break; }
                        i++;
                        continue;
                    }
                    if (d >= '0' && d <= '9') { nb[k++] = d; i++; continue; }
                    /* one point, before any exponent: 5..toString() is 5. then a member */
                    if (d == '.' && !dot && !expo) { dot = 1; nb[k++] = d; i++; continue; }
                    if ((d == 'e' || d == 'E') && !expo) {
                        /* an exponent's digits: none is V8's error (1.e, 3e-) */
                        uint32_t q = i + 1;
                        if (q < srcn && (src[q] == '+' || src[q] == '-')) q++;
                        if (!(q < srcn && src[q] >= '0' && src[q] <= '9')) { cc_error(cc, cc->line, "Invalid or unexpected token"); break; }
                        expo = 1;
                        nb[k++] = d;
                        i++;
                        if (i < srcn && (src[i] == '+' || src[i] == '-')) nb[k++] = src[i++];
                        continue;
                    }
                    break;
                }
                nb[k] = 0;
                t.num = strtod(nb, 0);
            }
        }
        if (i < srcn && src[i] == 'n') {
            /* a BigInt literal: integer digits in any radix, no fraction, exponent or legacy octal */
            int ok = 1;
            for (uint32_t q = t.start; q < i; q++) if (src[q] == '.' || ((src[q] == 'e' || src[q] == 'E') && !(i - t.start > 1 && (src[t.start + 1] == 'x' || src[t.start + 1] == 'X')))) ok = 0;
            if (src[t.start] == '0' && i - t.start > 1 && src[t.start + 1] >= '0' && src[t.start + 1] <= '9') ok = 0;
            if (!ok) cc_error(cc, cc->line, "Invalid or unexpected token");
            else {
                jv b = js_big_literal(vm, src + t.start, i - t.start);
                if (b == JV_HOLE) cc_error(cc, cc->line, "an invalid BigInt literal");
                else { t.aux = 1; t.str = jv_idx(b); }
            }
            i++;
            if (i < srcn && (lx_id_at(src, srcn, i, 0, &idk) || (src[i] >= '0' && src[i] <= '9'))) cc_error(cc, cc->line, "Invalid or unexpected token");
        } else if (i < srcn && (lx_id_at(src, srcn, i, 0, &idk) || (src[i] >= '0' && src[i] <= '9'))) cc_error(cc, cc->line, "Invalid or unexpected token");
    } else if (c == '"' || c == '\'') {
        vector<uint16_t> u;
        uint32_t j = i + 1;
        cc->lex_oct = JL_NONE;
        for (;;) {
            if (j >= srcn || src[j] == '\n' || src[j] == '\r') { cc_error(cc, cc->line, "Invalid or unexpected token"); break; }
            char d = src[j];
            if (d == (char)c) { j++; break; }
            if (d == '\\') { j = lx_escape(CCA, j + 1, &u, 1); continue; }
            uint32_t k;
            uint32_t cp = lx_utf8(src, srcn, j, &k);
            lx_push_cp(&u, cp);
            j += k;
        }
        t.type = T_STR;
        t.str = js_str_new(vm, data(u), len(u));
        t.oct = cc->lex_oct;
        i = j;
    } else if (c == '`') {
        cc->pos = i + 1;
        uint32_t ln = cc->line;
        lx_template(CCA, i + 1);
        cc->tok.nl = (uint32_t)nl;
        cc->tok.line = ln;
        return;
    } else {
        t.type = T_PUNCT;
        char c1 = i + 1 < srcn ? src[i + 1] : 0, c2 = i + 2 < srcn ? src[i + 2] : 0, c3 = i + 3 < srcn ? src[i + 3] : 0;
        uint32_t op = 0, n = 1;
        switch (c) {
        case '{': op = P_LBRACE; break;
        case '}': op = P_RBRACE; break;
        case '(': op = P_LPAREN; break;
        case ')': op = P_RPAREN; break;
        case '[': op = P_LBRACK; break;
        case ']': op = P_RBRACK; break;
        case ';': op = P_SEMI; break;
        case ',': op = P_COMMA; break;
        case ':': op = P_COLON; break;
        case '~': op = P_TILDE; break;
        case '.': if (c1 == '.' && c2 == '.') { op = P_ELLIPSIS; n = 3; } else op = P_DOT; break;
        case '<':
            if (c1 == '<' && c2 == '=') { op = P_SHL_ASSIGN; n = 3; } else if (c1 == '<') { op = P_SHL; n = 2; }
            else if (c1 == '=') { op = P_LE; n = 2; } else op = P_LT;
            break;
        case '>':
            if (c1 == '>' && c2 == '>' && c3 == '=') { op = P_SHR_ASSIGN; n = 4; } else if (c1 == '>' && c2 == '>') { op = P_SHR; n = 3; }
            else if (c1 == '>' && c2 == '=') { op = P_SAR_ASSIGN; n = 3; } else if (c1 == '>') { op = P_SAR; n = 2; }
            else if (c1 == '=') { op = P_GE; n = 2; } else op = P_GT;
            break;
        case '=':
            if (c1 == '=' && c2 == '=') { op = P_SEQ; n = 3; } else if (c1 == '=') { op = P_EQ; n = 2; }
            else if (c1 == '>') { op = P_ARROW; n = 2; } else op = P_ASSIGN;
            break;
        case '!': if (c1 == '=' && c2 == '=') { op = P_SNE; n = 3; } else if (c1 == '=') { op = P_NE; n = 2; } else op = P_BANG; break;
        case '+': if (c1 == '+') { op = P_INC; n = 2; } else if (c1 == '=') { op = P_ADD_ASSIGN; n = 2; } else op = P_PLUS; break;
        case '-': if (c1 == '-') { op = P_DEC; n = 2; } else if (c1 == '=') { op = P_SUB_ASSIGN; n = 2; } else op = P_MINUS; break;
        case '*':
            if (c1 == '*' && c2 == '=') { op = P_POW_ASSIGN; n = 3; } else if (c1 == '*') { op = P_POW; n = 2; }
            else if (c1 == '=') { op = P_MUL_ASSIGN; n = 2; } else op = P_STAR;
            break;
        case '/': if (c1 == '=') { op = P_DIV_ASSIGN; n = 2; } else op = P_SLASH; break;
        case '%': if (c1 == '=') { op = P_MOD_ASSIGN; n = 2; } else op = P_PERCENT; break;
        case '&': if (c1 == '&' && c2 == '=') { op = P_LAND_ASSIGN; n = 3; } else if (c1 == '&') { op = P_AND; n = 2; } else if (c1 == '=') { op = P_BAND_ASSIGN; n = 2; } else op = P_AMP; break;
        case '|': if (c1 == '|' && c2 == '=') { op = P_LOR_ASSIGN; n = 3; } else if (c1 == '|') { op = P_OR; n = 2; } else if (c1 == '=') { op = P_BOR_ASSIGN; n = 2; } else op = P_PIPE; break;
        case '^': if (c1 == '=') { op = P_BXOR_ASSIGN; n = 2; } else op = P_CARET; break;
        case '?':
            if (c1 == '?' && c2 == '=') { op = P_NULLISH_ASSIGN; n = 3; } else if (c1 == '?') { op = P_NULLISH; n = 2; }
            else if (c1 == '.' && !(c2 >= '0' && c2 <= '9')) { op = P_OPTCHAIN; n = 2; } else op = P_QUESTION;
            break;
        default: break;
        }
        if (!op) {
            /* a character no token begins with (@, a lone \, beyond ASCII one not ID_Start nor white space): V8's words */
            cc_error(cc, cc->line, "Invalid or unexpected token");
            t.type = T_EOF;
        }
        t.op = op;
        i += n;
    }
    t.end = i;
    cc->tok = t;
    cc->pos = i;
}

/* a regular expression literal, its slash at start: re-read as one (no line terminator in it) */

static void lx_regex(CC, uint32_t start) {
    uint32_t i = start + 1;
    int cls = 0;
    for (;;) {
        if (i >= srcn || lx_line_term(src, srcn, i)) { cc_error(cc, cc->line, "Invalid regular expression: missing /"); break; }
        char c = src[i];
        if (c == '\\') {
            if (i + 1 >= srcn || lx_line_term(src, srcn, i + 1)) { cc_error(cc, cc->line, "Invalid regular expression: missing /"); break; }
            i += 2;
            continue;
        }
        if (c == '[') cls = 1;
        else if (c == ']') cls = 0;
        else if (c == '/' && !cls) break;
        i++;
    }
    uint32_t pend = i;
    i++;
    uint32_t fstart = i;
    /* the flags: what an identifier goes on with (the engine refuses all but its letters) */
    uint32_t k = 1;
    while (i < srcn && lx_id_at(src, srcn, i, 1, &k)) i += k;
    jtok t = cc->tok;
    t.type = T_REGEX;
    t.str = js_str_utf8(vm, src + start + 1, pend > start + 1 ? pend - start - 1 : 0);
    t.aux = js_str_utf8(vm, src + fstart, i - fstart);
    t.end = i;
    cc->tok = t;
    cc->pos = i;
}

/* ---- the parser ---- */

static int is_p(js_cc *cc, uint32_t op) { return cc->tok.type == T_PUNCT && cc->tok.op == op; }
/* where the current token's text begins: a template's at its backquote (its token's start
   is after it) */
static uint32_t tok_start(js_cc *cc) { return cc->tok.type == T_TEMPLATE && cc->tok.start ? cc->tok.start - 1 : cc->tok.start; }
static int is_kw(js_cc *cc, uint32_t k) { return cc->tok.type == T_NAME && cc->tok.str == cc->kw[k] && !cc->tok.aux; }
/* the word, written with an escape or not: V8 reads some so, and then refuses the escape (KW_ESC) */
static int is_name(js_cc *cc, uint32_t k) { return cc->tok.type == T_NAME && cc->tok.str == cc->kw[k]; }
#define KW_ESC "Keyword must not contain escaped characters"

/* strict code: a strict function's, and a class's from its heritage on */
static int cc_strict(js_cc *cc) { return (cc->fns[cc->cur_fn].flags & JF_STRICT) || cc->in_class || cc->in_heritage; }

/* the keywords' atoms, and their map */
static void kw_intern(js_vm *vm, js_cc *cc) {
    for (int k = 0; k < KW_N; k++) {
        uint32_t a = js_atom_ascii(vm, js_kw_names[k]);
        cc->kw[k] = a;
        cc->kw_map[a >> 5 & 31] |= 1u << (a & 31);
    }
}
static int kw_maybe(js_cc *cc, uint32_t atom) { return (int)(cc->kw_map[atom >> 5 & 31] >> (atom & 31) & 1u); }

/* the words strict code reserves beside let, static and yield, which V8 names by no text of theirs */
static int kw_future_strict(js_cc *cc, uint32_t atom) {
    for (int k = K_IMPLEMENTS; k <= K_PUBLIC; k++) if (atom == cc->kw[k]) return 1;
    return 0;
}

/* a token the grammar does not take where it stands, reported as V8 reports it (ParserBase::ReportUnexpectedTokenAt):
   by its kind; a name by what it spells, a keyword as a token, a word strict code reserves as one in strict code;
   an escaped keyword as such */
static void unexpected_tok(CC, jtok t) {
    if (cc->err) return;
    const char *m = 0;
    if (t.type == T_EOF) m = "Unexpected end of input";
    else if (t.type == T_NUM) m = "Unexpected number";
    else if (t.type == T_STR) m = "Unexpected string";
    else if (t.type == T_TEMPLATE) m = "Unexpected template string";
    else if (t.type == T_REGEX) m = "Unexpected regular expression";
    if (m) { cc_error(cc, t.line, m); return; }
    vector<char> b;
    if (t.type == T_PUNCT) {
        append_range(b, "Unexpected token '", 18);
        append_range(b, src + t.start, t.end > t.start ? t.end - t.start : 0);
        push(b, '\'');
        push(b, 0);
        cc_error(cc, t.line, data(b));
        return;
    }
    vector<char> s;
    js_str_to_utf8(vm, t.str, &s);
    push(s, 0);
    const char *nm = data(s);
    int kw = 0;
    for (uint32_t i = 0; i < sizeof js_kw_reserved; i++) if (t.str == cc->kw[js_kw_reserved[i]]) kw = 1;
    int sr = t.str == cc->kw[K_LET] || t.str == cc->kw[K_STATIC] || t.str == cc->kw[K_YIELD];
    int fsr = kw_future_strict(cc, t.str);
    if (t.aux && (kw || (sr && t.str != cc->kw[K_YIELD]) || fsr)) m = KW_ESC;
    else if (t.str == cc->kw[K_ENUM] || t.str == cc->kw[K_AWAIT]) m = "Unexpected reserved word";
    else if ((sr || fsr) && cc_strict(cc)) m = "Unexpected strict mode reserved word";
    else if (fsr) m = "Unexpected identifier 'undefined'";
    if (m) {
        cc_error(cc, t.line, m);
        cc->await_head = t.str == cc->kw[K_AWAIT] && in_head(cc);
        return;
    }
    int ctx = kw || t.str == cc->kw[K_ASYNC] || t.str == cc->kw[K_GET] || t.str == cc->kw[K_SET] || t.str == cc->kw[K_OF] ||
              !strcmp(nm, "using");
    if (ctx && !sr) append_range(b, "Unexpected token '", 18);
    else append_range(b, "Unexpected identifier '", 23);
    append_range(b, nm, strlen(nm));
    push(b, '\'');
    push(b, 0);
    cc_error(cc, t.line, data(b));
}
static void unexpected(CC) { unexpected_tok(CCA, cc->tok); }

/* the token op, or V8's report of the one that stands there (what: the grammar's want, for the reader) */
static void expect_p(CC, uint32_t op, const char *what) {
    (void)what;
    if (is_p(cc, op)) { lx(CCA); return; }
    unexpected(CCA);
}

/* the end of a statement: a semicolon, or one the grammar supplies (ASI); V8's ExpectSemicolon, await read as a
   name where it is none (a script's top level, a function not async) named so */
static void semi(CC) {
    if (is_p(cc, P_SEMI)) { lx(CCA); return; }
    if (is_p(cc, P_RBRACE) || cc->tok.type == T_EOF || cc->tok.nl) return;
    if (cc->prev.type == T_NAME && cc->prev.str == cc->kw[K_AWAIT])
        cc_error(cc, cc->tok.line, "await is only valid in async functions and the top level bodies of modules");
    else unexpected(CCA);
}

static uint32_t node(js_cc *cc, uint32_t k, uint32_t line) {
    jnode n;
    memset(&n, 0, sizeof n);
    n.k = (uint16_t)k;
    n.line = line;
    n.num = tok_start(cc);
    push(cc->nodes, n);
    return (uint32_t)(len(cc->nodes) - 1);
}
/* where V8's errors place a node: at the current token when it was made, unless it says otherwise */
static void v8_at(js_cc *cc, uint32_t n, uint32_t pos) {
    if (cc->nodes[n].k == N_NUM) cc->nodes[n].pos = pos;
    else cc->nodes[n].num = pos;
}
static uint32_t v8_pos(js_cc *cc, uint32_t n) {
    return cc->nodes[n].k == N_NUM ? cc->nodes[n].pos : (uint32_t)cc->nodes[n].num;
}

/* ---- the names V8 infers for functions that have none (its FuncNameInferrer) ----
   An assignment expression, a declarator, a literal's property and a class's element each open a state; the names read
   in it are kept until it closes, and the functions read meanwhile wait: at an assignment's = (a declarator's, a
   property's end) each takes the names joined by dots. A function compiled when it is first called has a state of its
   own, which begins with its name when that is a constructor's (a capital first). */
static uint32_t inf_open(js_cc *cc) {
    cc->inf_depth++;
    return (uint32_t)len(cc->inf_names);
}
static void inf_close(js_cc *cc, uint32_t top) {
    resize(cc->inf_names, top);
    if (--cc->inf_depth == 0) resize(cc->inf_fns, cc->inf_fbase);
}
static void inf_push(js_cc *cc, uint32_t atom, uint32_t var) {
    if (cc->inf_depth) push(cc->inf_names, atom * 2 + var);
}
static void inf_member(js_cc *cc, uint32_t atom) { if (atom != A_PROTOTYPE) inf_push(cc, atom, 0); }
static void inf_add(js_cc *cc, uint32_t fi) { if (cc->inf_depth) push(cc->inf_fns, fi); }
static void inf_drop(js_cc *cc) { if (cc->inf_depth && len(cc->inf_fns) > cc->inf_fbase) resize(cc->inf_fns, len(cc->inf_fns) - 1); }
/* the waiting functions named: a count, the function whose name may come first (0: none), then the names (of variables'
   names one after the other, the last) */
static void inf_infer(js_vm *vm, js_cc *cc) {
    if (len(cc->inf_fns) <= cc->inf_fbase) return;
    if (cc->mode == JS_CC_SITE) { resize(cc->inf_fns, cc->inf_fbase); return; }
    uint32_t place = (uint32_t)len(vm->infer) + 1, n = 0;
    push(vm->infer, 0);
    push(vm->infer, cc->inf_in ? (uint32_t)len(vm->funcs) + cc->inf_in - 1 : 0);
    for (size_t i = cc->inf_nbase; i < len(cc->inf_names); i++) {
        uint32_t x = cc->inf_names[i];
        if ((x & 1) && i + 1 < len(cc->inf_names) && (cc->inf_names[i + 1] & 1)) continue;
        push(vm->infer, x >> 1);
        n++;
    }
    vm->infer[place - 1] = n;
    for (size_t i = cc->inf_fbase; i < len(cc->inf_fns); i++) {
        uint32_t fi = cc->inf_fns[i];
        cc->fns[fi].infer = place;
    }
    resize(cc->inf_fns, cc->inf_fbase);
}
/* a function's body begun with a state of its own (unless V8 compiles it with the code around it), and left */
typedef struct jinf { uint32_t on, depth, nbase, fbase, in; } jinf;
static jinf inf_enter(js_cc *cc, uint32_t fi) {
    jinf s = { 0, cc->inf_depth, cc->inf_nbase, cc->inf_fbase, cc->inf_in };
    if (cc->fns[fi].src_start == cc->likely) return s;
    s.on = 1;
    cc->inf_depth = 0;
    cc->inf_nbase = (uint32_t)len(cc->inf_names);
    cc->inf_fbase = (uint32_t)len(cc->inf_fns);
    cc->inf_in = fi + 1;
    return s;
}
static void inf_leave(js_cc *cc, jinf s) {
    if (!s.on) return;
    resize(cc->inf_names, cc->inf_nbase);
    resize(cc->inf_fns, cc->inf_fbase);
    cc->inf_depth = s.depth;
    cc->inf_nbase = s.nbase;
    cc->inf_fbase = s.fbase;
    cc->inf_in = s.in;
}

/* a list built on the scratch stack from mark: into the lists, (offset, count) */
/* the list a parse gathered in cc->tmp from mark on, moved into cc->lists: where it starts there and how long it is
   (returned, not written through pointers into cc's own stores, which a call that grows them may move) */
typedef struct jlist { uint32_t off, count; } jlist;
static jlist list_take(js_cc *cc, size_t mark) {
    jlist r = { (uint32_t)len(cc->lists), (uint32_t)(len(cc->tmp) - mark) };
    for (size_t i = mark; i < len(cc->tmp); i++) push(cc->lists, at(cc->tmp, i));
    resize(cc->tmp, mark);
    return r;
}

static uint32_t scope_new(js_cc *cc, uint32_t kind) {
    jscope s = { cc->cur_scope, cc->cur_fn, kind, 0, 0, 0, 0, 0, 0, 0, 0 };
    push(cc->scopes, s);
    return (uint32_t)(len(cc->scopes) - 1);
}

/* the scope a var goes to: the function's (or the script's) */
static uint32_t var_scope(js_cc *cc, uint32_t s) {
    while (cc->scopes[s].kind != SC_FUNC && cc->scopes[s].kind != SC_SCRIPT) s = cc->scopes[s].parent;
    return s;
}

/* the scopes' names indexed, so that a scope's first declaration of a name is found without walking its list (a
   function of 40,000 vars compiled in linear time): the table's place of a scope's name */
static uint32_t dk_hash(uint32_t sc, uint32_t atom) {
    uint32_t h = sc * 0x9E3779B1u ^ atom * 0x85EBCA77u;
    h ^= h >> 15;
    h *= 0x2C1B3C6Du;
    h ^= h >> 12;
    return h;
}
/* scope sc's first declaration of atom (0: none) */
static uint32_t scope_find(js_cc *cc, uint32_t sc, uint32_t atom) {
    size_t cap = len(cc->dkeys);
    if (!cap) return 0;
    size_t m = cap - 1;
    for (size_t i = dk_hash(sc, atom) & m;; i = (i + 1) & m) {
        jdkey k = cc->dkeys[i];
        if (!k.decl) return 0;
        if (k.scope == sc && k.atom == atom) return k.decl;
    }
}
static void dk_insert(js_cc *cc, jdkey k) {
    size_t m = len(cc->dkeys) - 1;
    for (size_t i = dk_hash(k.scope, k.atom) & m;; i = (i + 1) & m) {
        jdkey e = cc->dkeys[i];
        if (!e.decl) { cc->dkeys[i] = k; cc->ndkeys++; return; }
        if (e.scope == k.scope && e.atom == k.atom) return;     /* the scope's first declaration of the name stays */
    }
}
/* a var's passage through scope sc (the name, its declaration), indexed as dkeys are */
static uint32_t vk_find(js_cc *cc, uint32_t sc, uint32_t atom) {
    size_t cap = len(cc->vkeys);
    if (!cap) return 0;
    size_t m = cap - 1;
    for (size_t i = dk_hash(sc, atom) & m;; i = (i + 1) & m) {
        jdkey k = cc->vkeys[i];
        if (!k.decl) return 0;
        if (k.scope == sc && k.atom == atom) return k.decl;
    }
}
static void vk_put(js_cc *cc, jdkey k) {
    size_t m = len(cc->vkeys) - 1;
    for (size_t i = dk_hash(k.scope, k.atom) & m;; i = (i + 1) & m) {
        jdkey e = cc->vkeys[i];
        if (!e.decl) { cc->vkeys[i] = k; cc->nvkeys++; return; }
        if (e.scope == k.scope && e.atom == k.atom) return;
    }
}
static void vk_add(js_cc *cc, uint32_t sc, uint32_t atom, uint32_t id) {
    if ((size_t)cc->nvkeys * 2 + 2 > len(cc->vkeys)) {
        size_t cap = len(cc->vkeys) ? len(cc->vkeys) * 2 : 64;
        vector<jdkey> old;
        for (size_t i = 0; i < len(cc->vkeys); i++) if (cc->vkeys[i].decl) push(old, cc->vkeys[i]);
        clear(cc->vkeys);
        jdkey z = { 0, 0, 0 };
        for (size_t i = 0; i < cap; i++) push(cc->vkeys, z);
        cc->nvkeys = 0;
        for (size_t i = 0; i < len(old); i++) vk_put(cc, old[i]);
    }
    jdkey k = { sc, atom, id };
    vk_put(cc, k);
}

/* declaration id appended to scope sc's list (at its last), and indexed */
static void scope_append(js_cc *cc, uint32_t sc, uint32_t id) {
    cc->decls[id].next = 0;
    if (!cc->scopes[sc].first) cc->scopes[sc].first = id;
    else {
        uint32_t x = cc->scopes[sc].last;
        cc->decls[x].next = id;
    }
    cc->scopes[sc].last = id;
    if ((size_t)cc->ndkeys * 2 + 2 > len(cc->dkeys)) {
        /* the table doubled, its keys put again */
        size_t cap = len(cc->dkeys) ? len(cc->dkeys) * 2 : 64;
        vector<jdkey> old;
        for (size_t i = 0; i < len(cc->dkeys); i++) if (cc->dkeys[i].decl) push(old, cc->dkeys[i]);
        clear(cc->dkeys);
        jdkey z = { 0, 0, 0 };
        for (size_t i = 0; i < cap; i++) push(cc->dkeys, z);
        cc->ndkeys = 0;
        for (size_t i = 0; i < len(old); i++) dk_insert(cc, old[i]);
    }
    jdkey k = { sc, cc->decls[id].atom, id };
    dk_insert(cc, k);
}

/* the names a parameter binds, declared from d0 on, are set once its value (or its pattern's element's) is read: the
   references made up to now that reach one are read before (resolve). all: a default's end, what it holds before every
   name of its target; slot keeps the turn until the names have their slots */
static void param_turn(js_cc *cc, size_t d0, int all) {
    if (!cc->pn_scope) return;
    for (size_t d = d0; d < len(cc->decls); d++)
        if (cc->decls[d].scope == cc->pn_scope - 1 && (all || !cc->decls[d].slot)) cc->decls[d].slot = (uint32_t)len(cc->refs);
}
/* a scope's name from now on declaration id's: the body's own of a parameter's name */
static void dk_set(js_cc *cc, uint32_t sc, uint32_t atom, uint32_t id) {
    size_t m = len(cc->dkeys) - 1;
    for (size_t i = dk_hash(sc, atom) & m; cc->dkeys[i].decl; i = (i + 1) & m)
        if (cc->dkeys[i].scope == sc && cc->dkeys[i].atom == atom) { cc->dkeys[i].decl = id; return; }
}
/* the function whose own scope sc is: its declarations' count at its parameters' end, when they are not simple (else 0) */
static uint32_t params_end(js_cc *cc, uint32_t sc) {
    return cc->scopes[sc].kind == SC_FUNC && !cc->scopes[sc].synth ? cc->fns[cc->scopes[sc].fn].pdecl : 0;
}

static void redeclared(CC, uint32_t atom, uint32_t line) {
    vector<char> m;
    append_range(m, "Identifier '", 12);
    js_str_to_utf8(vm, atom, &m);
    append_range(m, "' has already been declared", 27);
    push(m, 0);
    cc_error(cc, line, data(m));
}
/* a declaration of its own in the scope sc, at its list's end */
static uint32_t decl_new(js_cc *cc, uint32_t sc, uint32_t atom, uint32_t kind) {
    jdecl d;
    memset(&d, 0, sizeof d);
    d.scope = sc;
    d.atom = atom;
    d.kind = kind;
    d.fn = cc->scopes[sc].fn;
    /* a parameter's: the reference its own name's node is about to be (param_turn) */
    if (cc->pn_scope && sc == cc->pn_scope - 1) d.envslot = (uint32_t)len(cc->refs);
    /* a sloppy direct eval's var (or function) its caller has no binding for: its caller's
       eval vars object's */
    if (cc->scopes[sc].synth) { d.kind = D_EVALVAR; d.fn = JS_SYNTH_FN; }
    push(cc->decls, d);
    uint32_t id = (uint32_t)(len(cc->decls) - 1);
    scope_append(cc, sc, id);
    return id;
}
static uint32_t declare(CC, uint32_t atom, uint32_t kind, uint32_t line) {
    uint32_t sc = kind == D_VAR || (kind == D_FUNC && cc->scopes[cc->cur_scope].kind == SC_EVAL) ? var_scope(cc, cc->cur_scope) : cc->cur_scope;
    if (cc->exporting && sc == 0) push(cc->export_names, atom);
    if (cc->pn_scope && sc == cc->pn_scope - 1) push(cc->pnames, atom);
    /* V8's redeclaration errors past one scope: a var (or an eval's function) hoisted through scopes that declare its
       name lexically (a catch's simple parameter excepted: Annex B), and a lexical declaration where a var passed, or
       in a catch's block of its parameter's name */
    int hoisted = sc != cc->cur_scope && (kind == D_VAR || kind == D_FUNC);
    if (hoisted) {
        for (uint32_t s = cc->cur_scope; s != sc; s = cc->scopes[s].parent) {
            uint32_t x = scope_find(cc, s, atom);
            if (!x || cc->decls[x].scope != s) continue;
            uint32_t xk = cc->decls[x].kind;
            if (xk != D_LET && xk != D_CONST && xk != D_CLASS && xk != D_FUNC) continue;
            if (xk == D_LET && cc->scopes[s].catchp == 1 && kind == D_VAR) continue;
            redeclared(CCA, atom, line);
            return x;
        }
    } else if (kind == D_LET || kind == D_CONST || kind == D_CLASS || (kind == D_FUNC && cc->scopes[sc].kind == SC_BLOCK)) {
        if (vk_find(cc, sc, atom)) { redeclared(CCA, atom, line); return 0; }
        uint32_t ps = cc->scopes[sc].kind == SC_BLOCK ? cc->scopes[sc].parent : sc;
        if (ps != sc && cc->scopes[ps].catchp) {
            uint32_t x = scope_find(cc, ps, atom);
            if (x && cc->decls[x].scope == ps) { redeclared(CCA, atom, line); return x; }
        }
    }
    /* a direct eval's var is its caller's binding of the name, the arguments object's too; a function expression's own
       name is no binding of its body's: the var is a new one, before it */
    uint32_t e = scope_find(cc, sc, atom);
    int theirs = cc->scopes[sc].synth;
    if (e && !(theirs && cc->decls[e].kind == D_SELF)) {
        uint32_t dk = cc->decls[e].kind;
        /* a block's function declared twice: Annex B lets sloppy code, not strict */
        int twice = kind == D_FUNC && dk == D_FUNC && cc->scopes[sc].kind == SC_BLOCK && cc_strict(cc);
        /* a module's functions at its top level are lexical: no var, nor another function, of their names */
        if (cc->mode == JS_CC_MODULE && sc == 0 && (kind == D_FUNC || dk == D_FUNC)) twice = 1;
        int same = dk == D_VAR || dk == D_FUNC || dk == D_PARAM || (theirs && (dk == D_ARGS || dk == D_EVALVAR));
        if (!twice && same && (kind == D_VAR || kind == D_FUNC)) {
            if (e < params_end(cc, sc)) {
                /* the body's own, beside parameters that are not simple: it begins as the parameter of its name is, which the
                   functions the parameters hold keep */
                uint32_t b = decl_new(cc, sc, atom, kind);
                cc->decls[b].param = e + 1;
                dk_set(cc, sc, atom, b);
                e = b;
            }
            else if (kind == D_FUNC && !theirs) cc->decls[e].kind = dk == D_PARAM ? D_PARAM : D_FUNC;
            if (hoisted) for (uint32_t s = cc->cur_scope; s != sc; s = cc->scopes[s].parent) vk_add(cc, s, atom, e);
            return e;
        }
        if (kind == D_PARAM && (dk == D_PARAM || (dk == D_VAR && cc->pn_scope))) return e;
        redeclared(CCA, atom, line);
        return e;
    }
    uint32_t id = decl_new(cc, sc, atom, kind);
    if (e) dk_set(cc, sc, atom, id);
    if (hoisted) for (uint32_t s = cc->cur_scope; s != sc; s = cc->scopes[s].parent) vk_add(cc, s, atom, id);
    return id;
}

/* a dynamic scope's cell, a declaration of its own in the scope, kept in its environment */
static uint32_t dyn_decl(js_cc *cc, uint32_t sc, uint32_t kind, uint32_t atom) {
    jdecl d;
    memset(&d, 0, sizeof d);
    d.scope = sc;
    d.atom = atom;
    d.kind = kind;
    d.fn = cc->scopes[sc].fn;
    d.captured = 1;
    push(cc->decls, d);
    uint32_t id = (uint32_t)(len(cc->decls) - 1);
    scope_append(cc, sc, id);
    cc->scopes[sc].dyn = id;
    cc->scopes[sc].has_env = 1;
    cc->ndyn++;
    return id;
}

static uint32_t ref_new(js_cc *cc, uint32_t atom) {
    jref r = { cc->cur_scope, atom, 0, cc->cur_fn };
    push(cc->refs, r);
    return (uint32_t)(len(cc->refs) - 1);
}

static uint32_t ident_node(CC, uint32_t atom, uint32_t line) {
    uint32_t n = node(cc, N_IDENT, line);
    cc->nodes[n].s = atom;
    cc->nodes[n].a = ref_new(cc, atom);
    cc->nodes[n].num = cc->prev.start;      /* the name is the token just read */
    return n;
}

/* ---- private names ---- */

/* a name the lexer read with its '#': a private name */
static int atom_priv(js_vm *vm, uint32_t a) {
    if (!a || js_key_is_sym(a)) return 0;
    js_str_flatten(vm, a);
    return vm->strs[a].len > 1 && vm->units[vm->strs[a].off] == '#';
}
/* the hidden binding's name a private name's symbol is held in (a space before it, no source can write it), and its
   functions' (" #m fn", " #g get", " #g set") */
static uint32_t priv_hidden(js_vm *vm, uint32_t name, const char *suffix) {
    uint32_t h = js_str_concat(vm, js_str_ascii(vm, " "), name);
    if (suffix) h = js_str_concat(vm, h, js_str_ascii(vm, suffix));
    return js_atom(vm, h);
}
static void priv_error(CC, uint32_t line, const char *a, uint32_t name, const char *b) {
    vector<char> m;
    append_range(m, a, strlen(a));
    js_str_to_utf8(vm, name, &m);
    append_range(m, b, strlen(b));
    push(m, 0);
    cc_error(cc, line, data(m));
}
/* a read of a private name's symbol where the source names it: resolved, as any name is, to the innermost class declaring it;
   no class around it (nor a direct eval's site, whose may): V8's early error at once */
static uint32_t priv_ident(CC, uint32_t name, uint32_t line) {
    if (!cc->in_class && cc->mode != JS_CC_DIRECT && cc->mode != JS_CC_SITE) priv_error(CCA, line, "Private field '", name, "' must be declared in an enclosing class");
    return ident_node(CCA, priv_hidden(vm, name, 0), line);
}
/* class ci's private name declared (its kind's): a getter and a setter of one name (both static or neither) one
   accessor; any other second declaration V8's early error */
static uint32_t priv_declare(CC, uint32_t ci, uint32_t name, uint32_t kind, int is_static, uint32_t line) {
    uint32_t st = is_static ? PV_STATIC : 0;
    for (uint32_t pi = cc->classes[ci].pfirst; pi; pi = cc->privs[pi - 1].pnext) {
        size_t i = pi - 1;
        jpriv *q = &cc->privs[i];
        if (q->name != name) continue;
        if ((kind == PV_GET || kind == PV_SET) && (q->kind & (PV_GET | PV_SET)) && !(q->kind & kind) && (q->kind & PV_STATIC) == st) {
            q->kind |= kind;
            uint32_t d = declare(CCA, priv_hidden(vm, name, kind == PV_GET ? " get" : " set"), D_CONST, line);
            if (kind == PV_GET) cc->privs[i].get_decl = d;
            else cc->privs[i].set_decl = d;
            return (uint32_t)i;
        }
        priv_error(CCA, line, "Identifier '", name, "' has already been declared");
        return (uint32_t)i;
    }
    jpriv p;
    memset(&p, 0, sizeof p);
    p.name = name;
    p.cls = ci + 1;
    p.kind = kind | st;
    p.line = line;
    p.hidden = priv_hidden(vm, name, 0);
    p.decl = declare(CCA, p.hidden, D_CONST, line);
    if (kind == PV_METHOD) p.fn_decl = declare(CCA, priv_hidden(vm, name, " fn"), D_CONST, line);
    if (kind == PV_GET) p.get_decl = declare(CCA, priv_hidden(vm, name, " get"), D_CONST, line);
    if (kind == PV_SET) p.set_decl = declare(CCA, priv_hidden(vm, name, " set"), D_CONST, line);
    push(cc->privs, p);
    uint32_t pi = (uint32_t)len(cc->privs);
    cc->decls[p.decl].priv = pi;
    /* the class's private names in their order */
    if (!cc->classes[ci].pfirst) cc->classes[ci].pfirst = pi;
    else {
        uint32_t x = cc->classes[ci].plast;
        cc->privs[x - 1].pnext = pi;
    }
    cc->classes[ci].plast = pi;
    return pi - 1;
}

static uint32_t p_expr(CC, int no_in);
static uint32_t p_assign(CC, int no_in);
static uint32_t p_stmt(CC);
static uint32_t p_function(CC, uint32_t name, uint32_t flags, int is_decl, uint32_t line, uint32_t start);
static uint32_t p_class(CC, int is_decl);
static uint32_t p_binding(CC, uint32_t kind);
static int cc_room(js_vm *vm, js_cc *cc);
static int nest_in(js_vm *vm, js_cc *cc);
static uint32_t nest_same(js_cc *cc);
static uint32_t p_unary(CC);
static uint32_t p_unary_in(CC);
static uint32_t p_call(CC);
static int name_refused(CC, jtok t, int strict);
static int simple_target(js_cc *cc, uint32_t e);
static void strict_literal(CC, jtok t);
static int kw_reserved(js_cc *cc, uint32_t atom);
static int strict_eval_name(CC, uint32_t atom, int strict, uint32_t line);
static uint32_t pnames_dup(js_cc *cc, size_t mark);
/* called before their definitions: each with its prototype, which cicilang checks a call against
   (toolchain/REPORT.md, finding 43) */
static int is_decl_start(CC);
static int in_generator(js_cc *cc);
static int in_async(js_cc *cc);
static int in_static_init(js_vm *vm, js_cc *cc);
static uint32_t site_rights(js_vm *vm, js_cc *cc, uint32_t f);
static int args_refused(CC, uint32_t atom, uint32_t line);
static uint32_t p_label(CC, uint32_t ss, uint32_t line);
static void gen_aclose(js_vm *vm, int quiet);
static uint32_t gen_test_jump(CC, uint32_t n, int when);

static int is_name_tok(js_cc *cc) { return cc->tok.type == T_NAME; }

/* a node written in parentheses ((a), ({}) ...), as a pattern's check reads it */
static void paren_mark(js_cc *cc, uint32_t n) {
    while (len(cc->paren) <= n) push(cc->paren, 0);
    cc->paren[n] = 1;
}
static int paren_is(js_cc *cc, uint32_t n) { return n < len(cc->paren) && cc->paren[n]; }

/* an accessor's parameters as V8 has them: a getter's none, a setter's one, not a rest */
static void accessor_params(CC, uint32_t fi, uint32_t kind, uint32_t line) {
    if (cc->err) return;
    uint32_t n = cc->fns[fi].nparams;
    if (kind == PK_GET && n != 0) cc_error(cc, line, "Getter must not have any formal parameters.");
    else if (kind == PK_SET && n != 1) cc_error(cc, line, "Setter must have exactly one formal parameter.");
    else if (kind == PK_SET && (cc->fns[fi].flags & JF_HAS_REST)) cc_error(cc, line, "Setter function argument must not be a rest parameter");
}

/* a getter's or a setter's name, as SetFunctionName gives it: "get x" */
static uint32_t accessor_name(js_vm *vm, uint32_t kind, uint32_t key) {
    return js_atom(vm, js_str_concat(vm, js_str_ascii(vm, kind == PK_GET ? "get " : "set "), key));
}

/* a property's name in a literal or a class: a node (N_STR of an atom, or an expression with *computed) */
static uint32_t p_prop_key(CC, int *computed) {
    *computed = 0;
    uint32_t line = cc->tok.line;
    if (is_p(cc, P_LBRACK)) {
        lx(CCA);
        uint32_t k = p_assign(CCA, 0);
        expect_p(CCA, P_RBRACK, "']'");
        *computed = 1;
        return k;
    }
    uint32_t n = node(cc, N_STR, line);
    if (cc->tok.type == T_NUM || cc->tok.type == T_STR) strict_literal(CCA, cc->tok);
    if (cc->tok.type == T_NAME || cc->tok.type == T_STR) cc->nodes[n].s = js_atom(vm, cc->tok.str);
    else if (cc->tok.type == T_NUM && cc->tok.aux == 1) cc->nodes[n].s = js_atom(vm, js_big_to_string(vm, jv_big(cc->tok.str), 10));
    else if (cc->tok.type == T_NUM) cc->nodes[n].s = js_atom(vm, js_num_to_str(vm, cc->tok.num));
    else { unexpected(CCA); return n; }
    lx(CCA);
    return n;
}

/* the parameters of a function, its scope current */
static void p_params(CC, uint32_t fi) {
    expect_p(CCA, P_LPAREN, "'(' before the parameters");
    cc->fns[fi].flags |= FN_PARAMS;
    size_t mark = len(cc->tmp);
    uint32_t formal = 0;
    int counting = 1;
    /* the names the parameters bind, gathered for the duplicates' check (a default's functions' own are theirs) */
    uint32_t pn0 = cc->pn_scope;
    size_t pmark = len(cc->pnames);
    cc->pn_scope = cc->fns[fi].scope + 1;
    while (!is_p(cc, P_RPAREN) && !cc->err) {
        uint32_t line = cc->tok.line;
        uint32_t p = node(cc, N_PARAM, line);
        int rest = is_p(cc, P_ELLIPSIS);
        if (rest) { lx(CCA); cc->nodes[p].op = NF_REST; cc->fns[fi].flags |= JF_HAS_REST | JF_NONSIMPLE; counting = 0; }
        uint32_t t;
        size_t d0 = len(cc->decls);
        if (is_name_tok(cc)) {
            uint32_t atom = cc->tok.str;
            /* an arrow's (yield) in a generator, (await x) in an async function: V8's cover grammar refuses the
               expression as a target; a bare await an operand short of one */
            if ((cc->fns[fi].flags & JF_ARROW) && atom == cc->kw[K_YIELD] && in_generator(cc)) {
                cc_error(cc, line, "Invalid destructuring assignment target");
                break;
            }
            if ((cc->fns[fi].flags & JF_ARROW) && atom == cc->kw[K_AWAIT] && in_async(cc)) {
                cc_error(cc, line, BAD_TARGET);
                cc->await_head = 1;
                break;
            }
            if (atom_priv(vm, atom)) { priv_error(CCA, line, "Unexpected identifier '", atom, "'"); break; }
            if (name_refused(CCA, cc->tok, 0)) { unexpected(CCA); break; }
            if (args_refused(CCA, atom, line) || strict_eval_name(CCA, atom, 0, line)) break;
            lx(CCA);
            uint32_t d = declare(CCA, atom, D_PARAM, line);
            cc->decls[d].param = (uint32_t)(len(cc->tmp) - mark) + 1;
            t = ident_node(CCA, atom, line);
        } else {
            t = p_binding(CCA, D_VAR);
            cc->fns[fi].flags |= JF_NONSIMPLE;
        }
        cc->nodes[p].a = t;
        param_turn(cc, d0, 0);
        if (rest && is_p(cc, P_ASSIGN)) { cc_error(cc, cc->tok.line, "Rest parameter may not have a default initializer"); break; }
        if (rest && !is_p(cc, P_RPAREN) && !cc->err) {
            if (is_p(cc, P_COMMA)) cc_error(cc, cc->tok.line, "Rest parameter must be last formal parameter");
            else unexpected(CCA);
            break;
        }
        if (is_p(cc, P_ASSIGN)) {
            lx(CCA);
            cc->nodes[p].b = p_assign(CCA, 0);
            counting = 0;
            cc->fns[fi].flags |= JF_NONSIMPLE;
            param_turn(cc, d0, 1);
        }
        if (counting) formal++;
        push(cc->tmp, p);
        if (!is_p(cc, P_RPAREN)) expect_p(CCA, P_COMMA, "',' between parameters");
    }
    /* a name bound twice: V8's early error in strict code, an arrow's, a method's and a list not simple (a sloppy
       function's simple list may; a 'use strict' in its body refuses it then: p_body) */
    cc->fns[fi].dup = cc->err ? 0 : pnames_dup(cc, pmark);
    resize(cc->pnames, pmark);
    cc->pn_scope = pn0;
    if (cc->fns[fi].dup && (cc->fns[fi].flags & (JF_STRICT | JF_ARROW | JF_METHOD | JF_NONSIMPLE | JF_CLASS_CTOR)))
        cc_error(cc, cc->tok.line, "Duplicate parameter name not allowed in this context");
    expect_p(CCA, P_RPAREN, "')' after the parameters");
    cc->fns[fi].flags &= ~(uint32_t)FN_PARAMS;
    jlist pl = list_take(cc, mark);
    cc->fns[fi].params = pl.off;
    cc->fns[fi].nparams = pl.count;
    cc->fns[fi].nformal = formal;
    if (cc->fns[fi].flags & JF_NONSIMPLE) { cc->fns[fi].pref = (uint32_t)len(cc->refs); cc->fns[fi].pdecl = (uint32_t)len(cc->decls); }
}

/* the function being read is a generator (yield an operator in it) or async (await
   one); 2 while its parameters are read, where neither may stand */
static int in_generator(js_cc *cc) {
    uint32_t f = cc->fns[cc->cur_fn].flags;
    return !(f & JF_GENERATOR) ? 0 : (f & FN_PARAMS) ? 2 : 1;
}
static int in_async(js_cc *cc) {
    uint32_t f = cc->fns[cc->cur_fn].flags;
    return !(f & JF_ASYNC) ? 0 : (f & FN_PARAMS) ? 2 : 1;
}
/* the code being read a static block's own (an arrow's parameters are the code's around it), for V8 12.4 a static field's
   initializer's too: await names nothing there */
static int in_static_init(js_vm *vm, js_cc *cc) {
    uint32_t f = cc->cur_fn;
    while (f && (cc->fns[f].flags & (JF_ARROW | FN_PARAMS)) == (JF_ARROW | FN_PARAMS)) f = cc->fns[f].parent;
    return (cc->fns[f].flags & (vm->host ? FN_BLOCK : FN_BLOCK | FN_STATIC)) != 0;
}
/* what code in function f may hold (JS_EVAL_*), the nearest function not an arrow says: a derived constructor super(), a
   method (a class's initializers are) super.x, every function new.target, a class's initializers no arguments. Past the
   last arrow of a direct eval's code, what its site said */
static uint32_t site_rights(js_vm *vm, js_cc *cc, uint32_t f) {
    while (f && (cc->fns[f].flags & JF_ARROW)) f = cc->fns[f].parent;
    if (!f && cc->mode == JS_CC_DIRECT)
        return vm->eval_sites[vm->eval_site].flags & (JS_EVAL_SUPERC | JS_EVAL_SUPER | JS_EVAL_NEWT | JS_EVAL_NOARGS);
    if (!f && cc->mode == JS_CC_SITE) return JS_EVAL_SUPERC | JS_EVAL_SUPER | JS_EVAL_NEWT;
    uint32_t ff = cc->fns[f].flags, r = f || cc->mode == JS_CC_HANDLER ? JS_EVAL_NEWT : 0;
    if ((ff & JF_CLASS_CTOR) && (ff & JF_DERIVED)) r |= JS_EVAL_SUPERC;
    if (ff & (JF_METHOD | JF_CLASS_CTOR)) r |= JS_EVAL_SUPER;
    if (ff & (FN_FIELDS | FN_STATIC | FN_BLOCK)) r |= JS_EVAL_NOARGS;
    return r;
}
/* the name arguments where a class's initializer reads or binds it: V8's early error */
static int args_refused(CC, uint32_t atom, uint32_t line) {
    if (atom != cc->kw[K_ARGUMENTS] || !(site_rights(vm, cc, cc->cur_fn) & JS_EVAL_NOARGS)) return 0;
    cc_error(cc, line, "'arguments' is not allowed in class field initializer or static initialization block");
    return 1;
}

/* a word that names nothing where it stands (V8's early errors; unexpected_tok says why): a reserved word, escaped
   or not; in strict code (strict: a class's name is) let, static, yield and the future reserved words; yield in a
   generator; await in an async function or a module */
static int name_refused_as(CC, jtok t, int strict, int gen, int asy) {
    if (t.type != T_NAME || !kw_maybe(cc, t.str)) return 0;
    if (kw_reserved(cc, t.str)) return 1;
    strict = strict || cc_strict(cc);
    if (t.str == cc->kw[K_YIELD]) return strict || gen;
    if (t.str == cc->kw[K_AWAIT]) return asy || cc->mode == JS_CC_MODULE;
    return strict && (t.str == cc->kw[K_LET] || t.str == cc->kw[K_STATIC] || kw_future_strict(cc, t.str));
}
static int name_refused(CC, jtok t, int strict) {
    if (t.type == T_NAME && t.str == cc->kw[K_AWAIT] && in_static_init(vm, cc)) return 1;
    return name_refused_as(CCA, t, strict, in_generator(cc) != 0, in_async(cc) != 0);
}

/* eval or arguments bound or assigned in strict code: V8's early error (strict: the code is, a class's name) */
static int strict_eval_name(CC, uint32_t atom, int strict, uint32_t line) {
    if (atom != cc->kw[K_EVAL] && atom != cc->kw[K_ARGUMENTS]) return 0;
    if (!strict && !cc_strict(cc)) return 0;
    cc_error(cc, line, "Unexpected eval or arguments in strict mode");
    return 1;
}

static int u32_cmp(const void *a, const void *b) {
    uint32_t x = *(const uint32_t *)a, y = *(const uint32_t *)b;
    return x < y ? -1 : x > y;
}
/* a name bound twice in pnames from mark on (0: none) */
static uint32_t pnames_dup(js_cc *cc, size_t mark) {
    size_t n = len(cc->pnames) - mark;
    if (n < 2) return 0;
    vector<uint32_t> v;
    for (size_t i = mark; i < len(cc->pnames); i++) push(v, cc->pnames[i]);
    qsort(data(v), n, sizeof(uint32_t), u32_cmp);
    for (size_t i = 1; i < n; i++) if (v[i] == v[i - 1]) return v[i];
    return 0;
}

/* statements to a closing brace (not taken): a list */
static void p_statements(CC, uint32_t *off, uint32_t *count) {
    size_t mark = len(cc->tmp);
    while (!is_p(cc, P_RBRACE) && cc->tok.type != T_EOF && !cc->err) push(cc->tmp, p_stmt(CCA));
    { jlist tl_ = list_take(cc, mark); *off = tl_.off; *count = tl_.count; }
}

/* a body's statements to its closing brace (not taken) or the script's end: a
   directive prologue's 'use strict' makes the function strict, and every function
   within it (fn_new) */
#define STRICT_LATE "Illegal 'use strict' directive in function with non-simple parameter list"
static void strict_after(CC, uint32_t fi, uint32_t oct, uint32_t line);
static void p_body(CC, uint32_t fi, uint32_t *off, uint32_t *count) {
    size_t mark = len(cc->tmp);
    int prologue = 1;
    uint32_t oct = 0;
    while (!is_p(cc, P_RBRACE) && cc->tok.type != T_EOF && !cc->err) {
        jtok t = cc->tok;
        uint32_t st = p_stmt(CCA);
        push(cc->tmp, st);
        if (!prologue) continue;
        jnode sn = cc->nodes[st];
        if (t.type != T_STR || sn.k != N_EXPR || cc->nodes[sn.a].k != N_STR) { prologue = 0; continue; }
        /* the directive as written: no escape, no parentheses */
        const char *ds = "use strict";
        int is_strict = t.end - t.start == 12;
        for (uint32_t i = 0; is_strict && i < 10; i++) if (src[t.start + 1 + i] != ds[i]) is_strict = 0;
        if (is_strict && !(cc->fns[fi].flags & JF_STRICT)) {
            cc->fns[fi].flags |= JF_STRICT;
            strict_after(CCA, fi, oct, t.line);
        } else if (is_strict && (cc->fns[fi].flags & JF_NONSIMPLE)) cc_error(cc, t.line, STRICT_LATE);
        if (t.oct && !oct) oct = t.oct;
    }
    { jlist tl_ = list_take(cc, mark); *off = tl_.off; *count = tl_.count; }
}

/* a function a 'use strict' directive in its body made strict: V8's early errors for what was read before it, as
   sloppy code -- a list of parameters not simple, a parameter or the function's name that strict code refuses (eval,
   arguments, the words it reserves), two parameters of one name, and an octal escape in a directive before it */
static void strict_after(CC, uint32_t fi, uint32_t oct, uint32_t line) {
    if (cc->fns[fi].flags & JF_NONSIMPLE) {
        cc_error(cc, line, STRICT_LATE);
        return;
    }
    for (uint32_t i = 0; i < cc->fns[fi].nparams && !cc->err; i++) {
        jnode pn = cc->nodes[cc->lists[cc->fns[fi].params + i]];
        if (!pn.a || cc->nodes[pn.a].k != N_IDENT) continue;
        jtok nt = cc->tok;
        nt.type = T_NAME;
        nt.str = cc->nodes[pn.a].s;
        nt.aux = 0;
        nt.line = pn.line;
        if (strict_eval_name(CCA, nt.str, 1, pn.line)) return;
        if (name_refused_as(CCA, nt, 1, 0, 0)) {
            uint32_t sin = cc->in_class;
            cc->in_class = 1;
            unexpected_tok(CCA, nt);
            cc->in_class = sin;
            return;
        }
    }
    if (cc->fns[fi].dup) { cc_error(cc, line, "Duplicate parameter name not allowed in this context"); return; }
    uint32_t nm = cc->fns[fi].name;
    if (nm && !(cc->fns[fi].flags & (JF_METHOD | JF_CLASS_CTOR | JF_ARROW))) {
        jtok nt = cc->tok;
        nt.type = T_NAME;
        nt.str = nm;
        nt.aux = 0;
        nt.line = cc->fns[fi].line;
        if (strict_eval_name(CCA, nm, 1, nt.line)) return;
        if (name_refused_as(CCA, nt, 1, 0, 0)) {
            uint32_t sin = cc->in_class;
            cc->in_class = 1;
            unexpected_tok(CCA, nt);
            cc->in_class = sin;
            return;
        }
    }
    if (oct) cc_error(cc, line, oct == JL_8_9 ? "\\8 and \\9 are not allowed in strict mode." : "Octal escape sequences are not allowed in strict mode.");
}

static uint32_t fn_new(js_cc *cc, uint32_t name, uint32_t flags, uint32_t line, uint32_t start) {
    jfn f;
    memset(&f, 0, sizeof f);
    f.name = name;
    f.flags = flags;
    if (cc_strict(cc)) f.flags |= JF_STRICT;
    f.line = line;
    f.src_start = start;
    f.begin = start;
    f.parent = cc->cur_fn;
    push(cc->fns, f);
    return (uint32_t)(len(cc->fns) - 1);
}

/* the arrow functions being read, up to the nearest function not one, take that function's call with them (JF_LEXCTX):
   its constructor and new.target for a super() or a new.target in them, a direct eval, and its this when that may be
   made after them (this_read: a derived constructor's; a direct eval's code may be in one) */
static void lex_ctx(js_cc *cc, int this_read) {
    uint32_t f = cc->cur_fn;
    while (f && (cc->fns[f].flags & JF_ARROW)) f = cc->fns[f].parent;
    if (this_read && !(cc->fns[f].flags & JF_DERIVED) && (f || cc->mode != JS_CC_DIRECT)) return;
    for (uint32_t g = cc->cur_fn; g != f; g = cc->fns[g].parent) cc->fns[g].flags |= JF_LEXCTX;
}

/* a function's parameters and body; the current token its '(' (or an arrow's first token) */
static uint32_t p_function(CC, uint32_t name, uint32_t flags, int is_decl, uint32_t line, uint32_t start) {
    uint32_t fi = fn_new(cc, name, flags, line, start);
    /* the Function constructor's own: its name in its text alone, no binding of it */
    if (cc->mode == JS_CC_FUNCTION && fi == 1) { cc->fns[fi].name = name = 0; cc->fns[fi].flags |= FN_ANONYM; }
    uint32_t saved_fn = cc->cur_fn, saved_scope = cc->cur_scope;
    cc->fns[fi].begin = cc->tok.start;
    jinf inf = inf_enter(cc, fi);
    /* a named function expression sees its own name, beneath its parameters */
    if (name && !is_decl && !(flags & (JF_ARROW | JF_METHOD))) {
        cc->cur_fn = fi;
        uint32_t ss = scope_new(cc, SC_SELF);
        cc->cur_scope = ss;
        declare(CCA, name, D_SELF, line);
    }
    cc->cur_fn = fi;
    uint32_t fs = scope_new(cc, SC_FUNC);
    cc->cur_scope = fs;
    cc->fns[fi].scope = fs;
    p_params(CCA, fi);
    if (!is_p(cc, P_LBRACE)) unexpected(CCA);
    lx(CCA);
    uint32_t b = node(cc, N_BLOCK, cc->tok.line);
    { uint32_t so, sn; p_body(CCA, fi, &so, &sn); cc->nodes[b].a = so; cc->nodes[b].b = sn; }
    cc->nodes[b].c = fs;
    cc->fns[fi].brace = cc->tok.start;
    cc->fns[fi].src_end = cc->tok.end;
    expect_p(CCA, P_RBRACE, "'}' after a function's body");
    cc->fns[fi].body = b;
    cc->cur_fn = saved_fn;
    cc->cur_scope = saved_scope;
    inf_leave(cc, inf);
    if (!name) inf_add(cc, fi);
    uint32_t n = node(cc, N_FUNC, line);
    cc->nodes[n].a = fi;
    v8_at(cc, n, start);
    return n;
}

/* an arrow function, its parameters already a list on the scratch stack or a single name */
static uint32_t p_arrow_body(CC, uint32_t fi, uint32_t line, jinf inf, uint32_t noin) {
    uint32_t saved_fn = cc->cur_fn, saved_scope = cc->cur_scope;
    /* an operand is none (V8 reads its parameters as an expression, and refuses the => after it); a class's heritage
       ends before its => */
    if (!cc->err && cc->fns[fi].src_start != cc->asn_start) {
        if (cc->asn_start == JS_NO_ARROW) unexpected(CCA);
        else cc_error(cc, line, "Malformed arrow function parameter list");
    }
    if (is_p(cc, P_ARROW) && cc->tok.nl && !cc->err) { unexpected(CCA); cc->nl_arrow = 1; }
    cc->cur_fn = fi;
    cc->cur_scope = cc->fns[fi].scope;
    expect_p(CCA, P_ARROW, "'=>'");
    if (is_p(cc, P_LBRACE)) {
        lx(CCA);
        uint32_t b = node(cc, N_BLOCK, line);
        { uint32_t so, sn; p_body(CCA, fi, &so, &sn); cc->nodes[b].a = so; cc->nodes[b].b = sn; }
        cc->nodes[b].c = cc->fns[fi].scope;
        cc->fns[fi].src_end = cc->tok.end;
        expect_p(CCA, P_RBRACE, "'}' after an arrow function's body");
        cc->fns[fi].body = b;
    } else {
        cc->tail = 1;
        cc->fns[fi].body = p_assign(CCA, (int)noin);
        cc->fns[fi].flags |= FN_EXPR;
        cc->fns[fi].src_end = cc->prev.end;
    }
    cc->cur_fn = saved_fn;
    cc->cur_scope = saved_scope;
    inf_leave(cc, inf);
    inf_add(cc, fi);
    uint32_t n = node(cc, N_FUNC, line);
    cc->nodes[n].a = fi;
    v8_at(cc, n, cc->fns[fi].src_start);
    /* an assignment expression whole: no member, call or operator after it takes it (V8: () => {}() is refused) */
    cc->arrow_end = n;
    return n;
}

static int no_binding(js_cc *cc);
static void args_nl_arrow(js_cc *cc);
/* the parentheses of arrow fi's head read as an expression, as V8 reads them first (an async arrow's as arguments): its own
   errors; a rest element the pattern it is in either */
static void p_cover(CC, uint32_t fi, int args) {
    lx(CCA);
    while (!is_p(cc, P_RPAREN) && !cc->err) {
        if (is_p(cc, P_ELLIPSIS) && !args) {
            jtok el = cc->tok;
            uint32_t saved_fn = cc->cur_fn, saved_scope = cc->cur_scope;
            lx(CCA);
            cc->cur_fn = fi;
            cc->cur_scope = cc->fns[fi].scope;
            p_binding(CCA, D_VAR);
            cc->cur_fn = saved_fn;
            cc->cur_scope = saved_scope;
            if (is_p(cc, P_ASSIGN)) cc_error(cc, cc->tok.line, "Rest parameter may not have a default initializer");
            else if (is_p(cc, P_COMMA)) cc_error(cc, cc->tok.line, "Rest parameter must be last formal parameter");
            else if (!is_p(cc, P_RPAREN)) unexpected_tok(CCA, el);
            return;
        }
        if (is_p(cc, P_ELLIPSIS)) lx(CCA);
        cc->tail = (uint32_t)args;
        p_assign(CCA, 0);
        if (args) args_nl_arrow(cc);
        if (cc->err || !is_p(cc, P_COMMA)) break;
        lx(CCA);
    }
    if (cc->err || is_p(cc, P_RPAREN)) return;
    if (args) cc_error(cc, cc->tok.line, "missing ) after argument list");
    else unexpected(CCA);
}
/* the head of arrow fi (flags its JF_ASYNC) refused: V8 reads it as an expression, in the grammar around it, and names what
   that lacks before what no parameters can be. The error is settled then (err 2): no head around it is read again for it,
   but an async arrow's for an await the head in it was refused for */
static void p_head_again(CC, uint32_t fi, uint32_t flags, jtok t0, jtok p0, uint32_t pos0, uint32_t line0) {
    char msg[240];
    uint32_t line = cc->err_line, aw = cc->await_head;
    if (aw && in_async(cc) == 2 && in_head(cc)) return;
    if (aw && (flags & JF_ASYNC) && !in_async(cc)) snprintf(msg, sizeof msg, "%s", "'await' is not a valid identifier name in an async function");
    else if (aw && !strcmp(cc->errmsg, "Unexpected reserved word")) snprintf(msg, sizeof msg, "%s", "Illegal await-expression in formal parameters of async function");
    else if (no_binding(cc)) snprintf(msg, sizeof msg, "%s", BAD_TARGET);
    else snprintf(msg, sizeof msg, "%s", cc->errmsg);
    cc->err = 0;
    cc->tok = t0; cc->prev = p0; cc->pos = pos0; cc->line = line0;
    p_cover(CCA, fi, (flags & JF_ASYNC) != 0);
    if (!cc->err) cc_error(cc, line, msg);
    if (!cc->await_head) cc->err = 2;
}
/* an arrow of parameters in parentheses (the current token their '('), flags its
   JF_ASYNC or none */
static uint32_t p_paren_arrow(CC, uint32_t flags, uint32_t line, uint32_t start) {
    uint32_t noin = cc->noin;
    uint32_t fi = fn_new(cc, 0, JF_ARROW | flags, line, start);
    uint32_t saved_fn = cc->cur_fn, saved_scope = cc->cur_scope;
    /* the parameters in the enclosing function's grammar: its yield and await no names there, nor operators (V8) */
    uint32_t pf = cc->fns[saved_fn].flags;
    uint32_t inh = ((pf & JF_GENERATOR) ? JF_GENERATOR : 0) | ((pf & JF_ASYNC) && !(flags & JF_ASYNC) ? JF_ASYNC : 0);
    cc->cur_fn = fi;
    uint32_t fs = scope_new(cc, SC_FUNC);
    cc->cur_scope = fs;
    cc->fns[fi].scope = fs;
    cc->fns[fi].flags |= inh;
    jinf inf = inf_enter(cc, fi);
    jtok t0 = cc->tok, p0 = cc->prev;
    uint32_t pos0 = cc->pos, line0 = cc->line;
    p_params(CCA, fi);
    cc->fns[fi].flags &= ~inh;
    cc->cur_fn = saved_fn;
    cc->cur_scope = saved_scope;
    if (cc->err == 1 && !cc->too_deep) p_head_again(CCA, fi, flags, t0, p0, pos0, line0);
    return p_arrow_body(CCA, fi, line, inf, noin);
}
/* an arrow of one parameter, its name a (the current token the '=>') */
static uint32_t p_name_arrow(CC, uint32_t a, uint32_t flags, uint32_t line, uint32_t start) {
    if (args_refused(CCA, a, line) || strict_eval_name(CCA, a, 0, line)) return node(cc, N_HOLE, line);
    uint32_t noin = cc->noin;
    uint32_t fi = fn_new(cc, 0, JF_ARROW | flags, line, start);
    uint32_t saved_fn = cc->cur_fn, saved_scope = cc->cur_scope;
    cc->cur_fn = fi;
    uint32_t fs = scope_new(cc, SC_FUNC);
    cc->cur_scope = fs;
    cc->fns[fi].scope = fs;
    uint32_t d = declare(CCA, a, D_PARAM, line);
    cc->decls[d].param = 1;
    uint32_t p = node(cc, N_PARAM, line);
    cc->nodes[p].a = ident_node(CCA, a, line);
    size_t mark = len(cc->tmp);
    push(cc->tmp, p);
    { jlist tl_ = list_take(cc, mark); cc->fns[fi].params = tl_.off; cc->fns[fi].nparams = tl_.count; }
    cc->fns[fi].nformal = 1;
    cc->cur_fn = saved_fn;
    cc->cur_scope = saved_scope;
    return p_arrow_body(CCA, fi, line, inf_enter(cc, fi), noin);
}

/* does the parenthesis at the current token close before an arrow? (read ahead, then
   put back: a template's substitutions read as the template's, and an error met on the
   way forgotten, the parse proper to find it) */
static int p_is_arrow(CC) {
    jtok t0 = cc->tok, p0 = cc->prev;
    uint32_t pos0 = cc->pos, line0 = cc->line;
    int err0 = cc->err;
    int depth = 0, r = 0, nt = 0;
    int tdepth[64];
    while (cc->tok.type != T_EOF && !cc->err) {
        if (cc->tok.type == T_PUNCT) {
            uint32_t op = cc->tok.op;
            if (op == P_LPAREN || op == P_LBRACK || op == P_LBRACE) depth++;
            else if (op == P_RBRACE && nt > 0 && tdepth[nt - 1] == depth - 1) {
                /* a substitution's end: the template goes on */
                depth--;
                nt--;
                lx_template(CCA, cc->tok.start + 1);
                if (cc->tok.type == T_TEMPLATE && cc->tok.aux == 0 && nt < 64) { tdepth[nt++] = depth; depth++; }
            } else if (op == P_RPAREN || op == P_RBRACK || op == P_RBRACE) {
                depth--;
                if (depth == 0) {
                    lx(CCA);
                    r = is_p(cc, P_ARROW);
                    break;
                }
            }
        } else if (cc->tok.type == T_TEMPLATE && cc->tok.aux == 0 && nt < 64) { tdepth[nt++] = depth; depth++; }
        lx(CCA);
    }
    cc->tok = t0;
    cc->prev = p0;
    cc->pos = pos0;
    cc->line = line0;
    if (!err0) cc->err = 0;
    return r;
}

/* does the parenthesis at the current token close at once? */
static int p_empty_parens(CC) {
    jtok t0 = cc->tok, p0 = cc->prev;
    uint32_t pos0 = cc->pos, line0 = cc->line;
    int err0 = cc->err;
    lx(CCA);
    int r = is_p(cc, P_RPAREN);
    cc->tok = t0; cc->prev = p0; cc->pos = pos0; cc->line = line0;
    if (!err0) cc->err = 0;
    return r;
}
/* is what follows the parenthesis at the current token surely no list of parameters? What begins it, or what comes
   after its first name, begins none (a program in parentheses is not read to its end for the arrow after it) */
static int p_no_params(CC) {
    jtok t0 = cc->tok, p0 = cc->prev;
    uint32_t pos0 = cc->pos, line0 = cc->line;
    int err0 = cc->err, r = 0;
    lx(CCA);
    if (is_p(cc, P_LPAREN)) r = 1;
    else if (cc->tok.type == T_NAME) {
        lx(CCA);
        r = !is_p(cc, P_COMMA) && !is_p(cc, P_RPAREN) && !is_p(cc, P_ASSIGN);
    }
    if (cc->err && !err0) { cc->err = 0; r = 0; }
    cc->tok = t0;
    cc->prev = p0;
    cc->pos = pos0;
    cc->line = line0;
    return r;
}

/* a template part's raw text, as written (a tag reads it): the source between its
   delimiters, CR LF and CR read as LF */
static uint32_t raw_part(CC, jtok t) {
    vector<uint16_t> u;
    uint32_t end = t.end - (t.aux ? 1 : 2);
    for (uint32_t i = t.start; i < end && i < srcn; ) {
        if (src[i] == '\r') { push(u, (uint16_t)'\n'); i += i + 1 < end && src[i + 1] == '\n' ? 2 : 1; continue; }
        uint32_t k;
        uint32_t cp = lx_utf8(src, srcn, i, &k);
        lx_push_cp(&u, cp);
        i += k;
    }
    return js_str_new(vm, data(u), len(u));
}

static uint32_t p_template(CC) {
    uint32_t line = cc->tok.line;
    uint32_t n = node(cc, N_TEMPLATE, line);
    v8_at(cc, n, cc->tok.start - 1);
    size_t mark = len(cc->tmp);
    for (;;) {
        uint32_t s = node(cc, N_STR, cc->tok.line);
        cc->nodes[s].s = cc->tok.str;
        cc->nodes[s].b = raw_part(CCA, cc->tok);
        cc->nodes[s].op = (uint16_t)cc->tok.oct;      /* an escape no cooked string has (TB_*): a tag's undefined */
        push(cc->tmp, s);
        if (cc->tok.aux) { lx(CCA); break; }
        lx(CCA);
        push(cc->tmp, p_expr(CCA, 0));
        if (!is_p(cc, P_RBRACE)) { cc_error(cc, cc->tok.line, "Missing } in template expression"); break; }
        lx_template(CCA, cc->tok.start + 1);
        if (cc->err) break;
    }
    { jlist tl_ = list_take(cc, mark); cc->nodes[n].a = tl_.off; cc->nodes[n].b = tl_.count; }
    return n;
}

static uint32_t p_array(CC) {
    uint32_t n = node(cc, N_ARRAY, cc->tok.line);
    lx(CCA);
    size_t mark = len(cc->tmp);
    while (!is_p(cc, P_RBRACK) && !cc->err) {
        if (is_p(cc, P_COMMA)) { lx(CCA); push(cc->tmp, node(cc, N_HOLE, cc->tok.line)); continue; }
        if (is_p(cc, P_ELLIPSIS)) {
            uint32_t s = node(cc, N_SPREAD, cc->tok.line);
            lx(CCA);
            cc->nodes[s].pos = tok_start(cc);
            cc->nodes[s].a = p_assign(CCA, 0);
            cc->nodes[s].d = cc->prev.end;
            push(cc->tmp, s);
        } else push(cc->tmp, p_assign(CCA, 0));
        if (!is_p(cc, P_RBRACK)) {
            expect_p(CCA, P_COMMA, "',' between array elements");
            if (is_p(cc, P_RBRACK)) cc->nodes[n].d |= NF_TRAIL;
        }
    }
    expect_p(CCA, P_RBRACK, "']'");
    { jlist tl_ = list_take(cc, mark); cc->nodes[n].a = tl_.off; cc->nodes[n].b = tl_.count; }
    return n;
}

/* get, set or async written with an escape where it would say what the member after it is (the current token, which stays):
   V8's early error */
static int esc_modifier(CC) {
    if (cc->tok.type != T_NAME || !cc->tok.aux) return 0;
    int as = is_name(cc, K_ASYNC);
    if (!as && !is_name(cc, K_GET) && !is_name(cc, K_SET)) return 0;
    jtok t0 = cc->tok, p0 = cc->prev;
    uint32_t pos0 = cc->pos, line0 = cc->line;
    lx(CCA);
    int own_name = is_p(cc, P_LPAREN) || is_p(cc, P_COMMA) || is_p(cc, P_COLON) || is_p(cc, P_RBRACE) || is_p(cc, P_ASSIGN) || is_p(cc, P_SEMI) ||
                   (as ? cc->tok.nl != 0 : is_p(cc, P_STAR));
    cc->tok = t0; cc->prev = p0; cc->pos = pos0; cc->line = line0;
    if (!own_name) cc_error(cc, t0.line, KW_ESC);
    return !own_name;
}
static uint32_t p_object(CC) {
    uint32_t n = node(cc, N_OBJECT, cc->tok.line);
    lx(CCA);
    size_t mark = len(cc->tmp);
    while (!is_p(cc, P_RBRACE) && !cc->err) {
        uint32_t line = cc->tok.line, start = cc->tok.start;
        uint32_t p = node(cc, N_PROP, line), it = inf_open(cc);
        if (is_p(cc, P_ELLIPSIS)) {
            lx(CCA);
            cc->nodes[p].op = PK_SPREAD;
            cc->nodes[p].b = p_assign(CCA, 0);
        } else {
            uint32_t kind = PK_INIT;
            if (esc_modifier(CCA)) break;
            if ((is_kw(cc, K_GET) || is_kw(cc, K_SET))) {
                uint32_t which = is_kw(cc, K_GET) ? PK_GET : PK_SET;
                jtok t0 = cc->tok, p0 = cc->prev;
                uint32_t pos0 = cc->pos, line0 = cc->line;
                lx(CCA);
                if (!is_p(cc, P_LPAREN) && !is_p(cc, P_COMMA) && !is_p(cc, P_COLON) && !is_p(cc, P_RBRACE) && !is_p(cc, P_ASSIGN)) kind = which;
                else { cc->tok = t0; cc->prev = p0; cc->pos = pos0; cc->line = line0; }
            }
            /* *m() a generator method; async m() an async one (async alone a key) */
            uint32_t mfl = 0;
            if (kind == PK_INIT && is_p(cc, P_STAR)) { lx(CCA); mfl = JF_GENERATOR; }
            else if (kind == PK_INIT && is_kw(cc, K_ASYNC)) {
                jtok t0 = cc->tok, p0 = cc->prev;
                uint32_t pos0 = cc->pos, line0 = cc->line;
                lx(CCA);
                if (!cc->tok.nl && !is_p(cc, P_LPAREN) && !is_p(cc, P_COMMA) && !is_p(cc, P_COLON) && !is_p(cc, P_RBRACE) && !is_p(cc, P_ASSIGN)) {
                    mfl = JF_ASYNC;
                    if (is_p(cc, P_STAR)) { lx(CCA); mfl = JF_ASYNC | JF_GENERATOR; }
                } else { cc->tok = t0; cc->prev = p0; cc->pos = pos0; cc->line = line0; }
            }
            int computed;
            int shorthand_ok = cc->tok.type == T_NAME;
            uint32_t atom_tok = cc->tok.str;
            jtok ktok = cc->tok;
            if (shorthand_ok && atom_priv(vm, atom_tok)) priv_error(CCA, line, "Unexpected identifier '", atom_tok, "'");
            uint32_t key = p_prop_key(CCA, &computed);
            cc->nodes[p].a = key;
            cc->nodes[p].d = computed ? NF_COMPUTED : 0;
            if (!computed) inf_member(cc, cc->nodes[key].s);
            if (kind == PK_GET || kind == PK_SET) {
                cc->nodes[p].op = (uint16_t)kind;
                cc->nodes[p].b = p_function(CCA, computed ? 0 : accessor_name(vm, kind, cc->nodes[key].s), JF_METHOD | (kind == PK_GET ? JF_GETTER : 0), 0, line, start);
                accessor_params(CCA, cc->nodes[cc->nodes[p].b].a, kind, line);
            } else if (is_p(cc, P_LPAREN)) {
                cc->nodes[p].op = PK_METHOD;
                cc->nodes[p].b = p_function(CCA, computed ? 0 : cc->nodes[key].s, JF_METHOD | mfl, 0, line, start);
            } else if (mfl) { unexpected(CCA); break;
            } else if (is_p(cc, P_COLON)) {
                lx(CCA);
                cc->nodes[p].op = PK_INIT;
                if (!computed && cc->nodes[key].s == js_atom_ascii(vm, "__proto__")) cc->nodes[p].d |= NF_PROTO;
                cc->nodes[p].b = p_assign(CCA, 0);
            } else if (shorthand_ok && !computed) {
                if (name_refused(CCA, ktok, 0)) { unexpected_tok(CCA, ktok); break; }
                if (args_refused(CCA, atom_tok, line)) break;
                cc->nodes[p].op = PK_INIT;
                cc->nodes[p].d |= NF_SHORT;
                uint32_t id = ident_node(CCA, atom_tok, line);
                inf_push(cc, atom_tok, 1);
                if (is_p(cc, P_ASSIGN)) {
                    /* {a = 1}: only a pattern's */
                    lx(CCA);
                    uint32_t as = node(cc, N_ASSIGN, line);
                    v8_at(cc, as, cc->prev.start);
                    cc->nodes[as].op = P_ASSIGN;
                    cc->nodes[as].a = id;
                    cc->nodes[as].pos = cc->tok.start;
                    cc->nodes[as].b = p_assign(CCA, 0);
                    cc->nodes[as].d = cc->prev.end;
                    cc->nodes[p].op = PK_COVER;
                    cc->nodes[p].b = as;
                } else cc->nodes[p].b = id;
            } else { unexpected(CCA); break; }
        }
        inf_infer(vm, cc);
        inf_close(cc, it);
        push(cc->tmp, p);
        if (!is_p(cc, P_RBRACE)) {
            expect_p(CCA, P_COMMA, "',' between properties");
            if (is_p(cc, P_RBRACE)) cc->nodes[n].d |= NF_TRAIL;
        }
    }
    expect_p(CCA, P_RBRACE, "'}'");
    { jlist tl_ = list_take(cc, mark); cc->nodes[n].a = tl_.off; cc->nodes[n].b = tl_.count; }
    return n;
}

/* an expression's node turned into an assignment's target pattern */
/* an element of an assignment pattern: no parenthesized pattern or default, nor in strict code eval or arguments (V8's
   words for each); then the pattern it is */
static uint32_t to_pattern(CC, uint32_t e);
static uint32_t to_pattern_el(CC, uint32_t e) {
    uint32_t k = cc->nodes[e].k;
    if (paren_is(cc, e) && (k == N_ASSIGN || k == N_ARRAY || k == N_OBJECT)) {
        cc_error(cc, cc->nodes[e].line, "Invalid destructuring assignment target");
        return e;
    }
    if (k == N_IDENT && cc_strict(cc) && (cc->nodes[e].s == cc->kw[K_EVAL] || cc->nodes[e].s == cc->kw[K_ARGUMENTS])) {
        cc_error(cc, cc->nodes[e].line, "Invalid destructuring assignment target");
        return e;
    }
    return to_pattern(CCA, e);
}
static uint32_t to_pattern(CC, uint32_t e) {
    uint32_t k = cc->nodes[e].k;
    if (k == N_IDENT) strict_eval_name(CCA, cc->nodes[e].s, 0, cc->nodes[e].line);
    if (k == N_IDENT || k == N_MEMBER || k == N_SUPER_MEMBER) return e;
    if (k == N_ASSIGN && cc->nodes[e].op == P_ASSIGN) {
        uint32_t pe = node(cc, N_PELEM, cc->nodes[e].line);
        v8_at(cc, pe, v8_pos(cc, e));
        cc->nodes[pe].a = to_pattern_el(CCA, cc->nodes[e].a);
        cc->nodes[pe].b = cc->nodes[e].b;
        cc->nodes[pe].pos = cc->nodes[e].pos;
        cc->nodes[pe].d = cc->nodes[e].d;
        return pe;
    }
    if (k == N_ARRAY) {
        uint32_t p = node(cc, N_PATTERN_ARR, cc->nodes[e].line);
        v8_at(cc, p, v8_pos(cc, e));
        size_t mark = len(cc->tmp);
        uint32_t off = cc->nodes[e].a, n = cc->nodes[e].b;
        uint32_t trail = cc->nodes[e].d & NF_TRAIL;
        for (uint32_t i = 0; i < n; i++) {
            uint32_t el = cc->lists[off + i];
            uint32_t pe = node(cc, N_PELEM, cc->nodes[el].line);
            v8_at(cc, pe, v8_pos(cc, el));
            if (cc->nodes[el].k == N_HOLE) cc->nodes[pe].a = 0;
            else if (cc->nodes[el].k == N_SPREAD) {
                /* a rest element: the last, with no comma after it, and no default */
                if (i + 1 < n || trail) { cc_error(cc, cc->nodes[el].line, "Rest element must be last element"); break; }
                uint32_t ra = cc->nodes[el].a;
                if (cc->nodes[ra].k == N_ASSIGN) { cc_error(cc, cc->nodes[el].line, "Invalid destructuring assignment target"); break; }
                cc->nodes[pe].op = NF_REST;
                cc->nodes[pe].a = to_pattern_el(CCA, ra);
            }
            else {
                uint32_t t = to_pattern_el(CCA, el);
                if (cc->nodes[t].k == N_PELEM) pe = t;
                else cc->nodes[pe].a = t;
            }
            push(cc->tmp, pe);
        }
        { jlist tl_ = list_take(cc, mark); cc->nodes[p].a = tl_.off; cc->nodes[p].b = tl_.count; }
        return p;
    }
    if (k == N_OBJECT) {
        uint32_t p = node(cc, N_PATTERN_OBJ, cc->nodes[e].line);
        v8_at(cc, p, v8_pos(cc, e));
        size_t mark = len(cc->tmp);
        uint32_t off = cc->nodes[e].a, n = cc->nodes[e].b;
        uint32_t trail = cc->nodes[e].d & NF_TRAIL;
        for (uint32_t i = 0; i < n; i++) {
            uint32_t pr = cc->lists[off + i];
            uint32_t pe = node(cc, N_PELEM, cc->nodes[pr].line);
            v8_at(cc, pe, v8_pos(cc, pr));
            if (cc->nodes[pr].op == PK_SPREAD) {
                /* a rest property: the last, with no comma after it, its target a name or a member */
                if (i + 1 < n || trail) { cc_error(cc, cc->nodes[pr].line, "Rest element must be last element"); break; }
                uint32_t rb = cc->nodes[pr].b;
                if (!simple_target(cc, rb)) { cc_error(cc, cc->nodes[pr].line, "`...` must be followed by an assignable reference in assignment contexts"); break; }
                cc->nodes[pe].op = NF_REST;
                cc->nodes[pe].a = to_pattern_el(CCA, rb);
            }
            else if (cc->nodes[pr].op == PK_INIT || cc->nodes[pr].op == PK_COVER) {
                cc->nodes[pe].c = cc->nodes[pr].a;
                cc->nodes[pe].op = (uint16_t)(cc->nodes[pr].d & NF_COMPUTED);
                uint32_t v = cc->nodes[pr].b;
                if (!(cc->nodes[pr].d & NF_SHORT) && paren_is(cc, v) && cc->nodes[v].k != N_IDENT && cc->nodes[v].k != N_MEMBER) {
                    cc_error(cc, cc->nodes[pr].line, "Invalid destructuring assignment target");
                    break;
                }
                /* a shorthand's name in strict code: eval and arguments V8's binding error */
                if ((cc->nodes[pr].d & NF_SHORT) && cc_strict(cc)) {
                    uint32_t vn = cc->nodes[v].k == N_ASSIGN ? cc->nodes[v].a : v;
                    if (cc->nodes[vn].k == N_IDENT && strict_eval_name(CCA, cc->nodes[vn].s, 0, cc->nodes[pr].line)) break;
                }
                if (cc->nodes[v].k == N_ASSIGN && cc->nodes[v].op == P_ASSIGN) {
                    cc->nodes[pe].a = (cc->nodes[pr].d & NF_SHORT) ? to_pattern(CCA, cc->nodes[v].a) : to_pattern_el(CCA, cc->nodes[v].a);
                    cc->nodes[pe].b = cc->nodes[v].b;
                    cc->nodes[pe].pos = cc->nodes[v].pos;
                    cc->nodes[pe].d = cc->nodes[v].d;
                } else cc->nodes[pe].a = (cc->nodes[pr].d & NF_SHORT) ? to_pattern(CCA, v) : to_pattern_el(CCA, v);
            } else cc_error(cc, cc->nodes[pr].line, "Invalid destructuring assignment target");
            push(cc->tmp, pe);
        }
        { jlist tl_ = list_take(cc, mark); cc->nodes[p].a = tl_.off; cc->nodes[p].b = tl_.count; }
        return p;
    }
    if (k == N_PATTERN_ARR || k == N_PATTERN_OBJ || k == N_PELEM) return e;
    cc_error(cc, cc->nodes[e].line, "Invalid destructuring assignment target");
    return e;
}

/* a binding: a name declared as kind, or a pattern of them */

/* a pattern's element's default, the current token its =: the expression, and its source (V8's name for a value) */
static void p_el_default(CC, uint32_t pe) {
    lx(CCA);
    uint32_t at0 = tok_start(cc);
    uint32_t v = p_assign(CCA, 0);
    cc->nodes[pe].b = v;
    cc->nodes[pe].pos = at0;
    cc->nodes[pe].d = cc->prev.end;
}

/* the parser's error is of a list of bindings that is none: an expression to V8, whose own errors come first */
static int no_binding(js_cc *cc) {
    return cc->err == 1 && !strncmp(cc->errmsg, "Unexpected ", 11) && !strstr(cc->errmsg, " strict mode") && strcmp(cc->errmsg, "Unexpected reserved word") != 0;
}
static uint32_t p_binding_in(CC, uint32_t kind);
static uint32_t p_binding(CC, uint32_t kind) {
    if (!nest_in(vm, cc)) return node(cc, N_HOLE, cc->tok.line);
    uint32_t r = p_binding_in(CCA, kind);
    cc->depth--;
    return r;
}
/* why V8 refuses expression e as a declared pattern's target: a member (Illegal property), but in a declaration one whose
   key it reads as a target first and refuses (index); a name alone in no parentheses it takes (0) */
enum { TG_NAME, TG_MEMBER, TG_NONE };
static int target_kind(js_cc *cc, uint32_t e, int index) {
    if (cc->nodes[e].k == N_ASSIGN && cc->nodes[e].op == P_ASSIGN && !paren_is(cc, e)) e = cc->nodes[e].a;
    if (cc->nodes[e].k == N_IDENT) return paren_is(cc, e) ? TG_NONE : TG_NAME;
    if (cc->nodes[e].k != N_MEMBER && cc->nodes[e].k != N_SUPER_MEMBER) return TG_NONE;
    for (uint32_t m = e; index && !paren_is(cc, m) && cc->nodes[m].k == N_MEMBER; m = cc->nodes[m].a) {
        jnode n = cc->nodes[m];
        if (!(n.op & NF_COMPUTED) || (n.op & NF_PRIVATE)) continue;
        uint32_t k = cc->nodes[n.b].k;
        if (paren_is(cc, n.b) || (k != N_IDENT && k != N_ARRAY && k != N_OBJECT && k != N_ASSIGN)) return TG_NONE;
    }
    return TG_MEMBER;
}
/* a pattern's element in a declaration (arrow: in an arrow function's parameters): a binding; what is none read as the
   expression V8 reads there and refused in its words */
static uint32_t p_sub(CC, uint32_t kind) {
    jtok t0 = cc->tok, p0 = cc->prev;
    uint32_t pos0 = cc->pos, line0 = cc->line, line = cc->tok.line, b = 0;
    int name = cc->tok.type == T_NAME && !atom_priv(vm, cc->tok.str), head = in_head(cc);
    uint32_t rest = cc->sub_rest;
    cc->sub_rest = 0;
    if (name || is_p(cc, P_LBRACK) || is_p(cc, P_LBRACE)) {
        b = p_binding(CCA, kind);
        if (cc->err ? !name || !no_binding(cc) : is_p(cc, P_COMMA) || is_p(cc, P_RBRACK) || is_p(cc, P_RBRACE) || is_p(cc, P_ASSIGN)) {
            /* (a literal no rest element can be, whatever is in it) */
            if (rest && cc->err == 1 && (!strcmp(cc->errmsg, BAD_TARGET) || !strcmp(cc->errmsg, BAD_PROPERTY))) cc_reword(cc, REST_BINDING);
            return b;
        }
    }
    cc->err = 0;
    cc->tok = t0; cc->prev = p0; cc->pos = pos0; cc->line = line0;
    cc->sub_start = head ? 0 : cc->tok.start + 1;
    uint32_t e = p_assign(CCA, 0);
    if (cc->err) return node(cc, N_HOLE, line);
    uint32_t ek = cc->nodes[e].k;
    if (rest && ek != N_IDENT && ek != N_MEMBER && ek != N_SUPER_MEMBER) { cc_error(cc, line, REST_BINDING); return node(cc, N_HOLE, line); }
    int why = target_kind(cc, e, !head);
    if (why == TG_NAME) return b ? b : node(cc, N_HOLE, line);
    if (why == TG_MEMBER) cc_error(cc, line, BAD_PROPERTY);
    else cc_error(cc, line, BAD_TARGET);
    return node(cc, N_HOLE, line);
}
static uint32_t p_binding_in(CC, uint32_t kind) {
    uint32_t line = cc->tok.line;
    if (cc->tok.type == T_NAME) {
        uint32_t atom = cc->tok.str;
        if (atom_priv(vm, atom)) { priv_error(CCA, line, "Unexpected identifier '", atom, "'"); lx(CCA); return node(cc, N_HOLE, line); }
        if (name_refused(CCA, cc->tok, 0)) { unexpected(CCA); lx(CCA); return node(cc, N_HOLE, line); }
        if (args_refused(CCA, atom, line) || strict_eval_name(CCA, atom, 0, line)) { lx(CCA); return node(cc, N_HOLE, line); }
        if (atom == cc->kw[K_LET] && (kind == D_LET || kind == D_CONST)) cc_error(cc, line, "let is disallowed as a lexically bound name");
        lx(CCA);
        declare(CCA, atom, kind, line);
        inf_push(cc, atom, 1);
        return ident_node(CCA, atom, line);
    }
    if (is_p(cc, P_LBRACK)) {
        uint32_t p = node(cc, N_PATTERN_ARR, line);
        lx(CCA);
        size_t mark = len(cc->tmp);
        while (!is_p(cc, P_RBRACK) && !cc->err) {
            uint32_t pe = node(cc, N_PELEM, cc->tok.line);
            if (is_p(cc, P_COMMA)) { lx(CCA); push(cc->tmp, pe); continue; }
            int rest = is_p(cc, P_ELLIPSIS);
            if (rest) { lx(CCA); cc->nodes[pe].op = NF_REST; }
            uint32_t it = inf_open(cc);
            size_t d0 = len(cc->decls);
            cc->nodes[pe].a = p_sub(CCA, kind);
            param_turn(cc, d0, 0);
            if (rest && is_p(cc, P_ASSIGN)) { cc_error(cc, cc->tok.line, "Invalid destructuring assignment target"); break; }
            if (rest && is_p(cc, P_COMMA)) { cc_error(cc, cc->tok.line, "Rest element must be last element"); break; }
            if (is_p(cc, P_ASSIGN)) { p_el_default(CCA, pe); param_turn(cc, d0, 1); inf_infer(vm, cc); }
            inf_close(cc, it);
            push(cc->tmp, pe);
            if (!is_p(cc, P_RBRACK)) expect_p(CCA, P_COMMA, "',' in an array pattern");
        }
        expect_p(CCA, P_RBRACK, "']'");
        { jlist tl_ = list_take(cc, mark); cc->nodes[p].a = tl_.off; cc->nodes[p].b = tl_.count; }
        return p;
    }
    if (is_p(cc, P_LBRACE)) {
        uint32_t p = node(cc, N_PATTERN_OBJ, line);
        lx(CCA);
        size_t mark = len(cc->tmp);
        while (!is_p(cc, P_RBRACE) && !cc->err) {
            uint32_t pe = node(cc, N_PELEM, cc->tok.line);
            if (is_p(cc, P_ELLIPSIS)) {
                lx(CCA);
                cc->nodes[pe].op = NF_REST;
                cc->sub_rest = (uint32_t)in_head(cc);
                cc->nodes[pe].a = p_sub(CCA, kind);
                if (cc->nodes[cc->nodes[pe].a].k != N_IDENT || is_p(cc, P_ASSIGN)) { cc_error(cc, cc->prev.line, REST_BINDING); break; }
                if (!is_p(cc, P_RBRACE) && !cc->err) { cc_error(cc, cc->tok.line, "Rest element must be last element"); break; }
            } else {
                int computed;
                int shorthand = cc->tok.type == T_NAME;
                uint32_t atom = cc->tok.str, kline = cc->tok.line;
                jtok ktok = cc->tok;
                uint32_t it = inf_open(cc);
                size_t d0 = len(cc->decls);
                if (shorthand && atom_priv(vm, atom)) { priv_error(CCA, kline, "Unexpected identifier '", atom, "'"); break; }
                uint32_t key = p_prop_key(CCA, &computed);
                cc->nodes[pe].c = key;
                cc->nodes[pe].op = computed ? NF_COMPUTED : 0;
                if (!computed) inf_member(cc, cc->nodes[key].s);
                /* a method or an accessor there: a literal's, no pattern's */
                if (!cc->err && (is_p(cc, P_LPAREN) || (shorthand && !computed && !cc->tok.nl && (cc->tok.type == T_NAME || cc->tok.type == T_STR || cc->tok.type == T_NUM || is_p(cc, P_LBRACK)) &&
                                                       (atom == cc->kw[K_GET] || atom == cc->kw[K_SET] || atom == cc->kw[K_ASYNC])))) {
                    cc_error(cc, kline, "Invalid destructuring assignment target");
                    break;
                }
                if (is_p(cc, P_COLON)) { lx(CCA); cc->nodes[pe].a = p_sub(CCA, kind); }
                else if (shorthand && !computed) {
                    if (name_refused(CCA, ktok, 0)) { unexpected_tok(CCA, ktok); break; }
                    if (args_refused(CCA, atom, kline) || strict_eval_name(CCA, atom, 0, kline)) break;
                    if (atom == cc->kw[K_LET] && (kind == D_LET || kind == D_CONST)) cc_error(cc, kline, "let is disallowed as a lexically bound name");
                    declare(CCA, atom, kind, kline);
                    inf_push(cc, atom, 1);
                    cc->nodes[pe].a = ident_node(CCA, atom, kline);
                } else unexpected(CCA);
                param_turn(cc, d0, 0);
                if (is_p(cc, P_ASSIGN)) { p_el_default(CCA, pe); param_turn(cc, d0, 1); inf_infer(vm, cc); }
                inf_close(cc, it);
            }
            push(cc->tmp, pe);
            if (!is_p(cc, P_RBRACE)) expect_p(CCA, P_COMMA, "',' in an object pattern");
        }
        expect_p(CCA, P_RBRACE, "'}'");
        { jlist tl_ = list_take(cc, mark); cc->nodes[p].a = tl_.off; cc->nodes[p].b = tl_.count; }
        return p;
    }
    unexpected(CCA);
    lx(CCA);
    return node(cc, N_HOLE, line);
}

/* an argument that ended at an arrow on a line of its own (nl_arrow): V8's words for a list that does not end */
static void args_nl_arrow(js_cc *cc) {
    if (cc->nl_arrow && cc->err) cc_reword(cc, "missing ) after argument list");
    cc->nl_arrow = 0;
}
static uint32_t p_args(CC, uint32_t n) {
    /* the current token is '(' */
    lx(CCA);
    size_t mark = len(cc->tmp);
    while (!is_p(cc, P_RPAREN) && !cc->err) {
        if (is_p(cc, P_ELLIPSIS)) {
            uint32_t s = node(cc, N_SPREAD, cc->tok.line);
            lx(CCA);
            cc->nodes[s].pos = tok_start(cc);
            cc->tail = 1;
            cc->nodes[s].a = p_assign(CCA, 0);
            cc->nodes[s].d = cc->prev.end;
            push(cc->tmp, s);
        } else {
            cc->tail = 1;
            push(cc->tmp, p_assign(CCA, 0));
        }
        if (cc->nl_arrow) args_nl_arrow(cc);
        /* after an argument a comma or the ), else V8's own words for it (ParseArguments) */
        if (is_p(cc, P_RPAREN) || cc->err) break;
        if (!is_p(cc, P_COMMA)) { cc_error(cc, cc->tok.line, "missing ) after argument list"); break; }
        lx(CCA);
    }
    expect_p(CCA, P_RPAREN, "')' after the arguments");
    { jlist tl_ = list_take(cc, mark); cc->nodes[n].b = tl_.off; cc->nodes[n].c = tl_.count; }
    return n;
}

/* a number's or a string's form strict code refuses, as V8 words it */
static void strict_literal(CC, jtok t) {
    if (!t.oct || !(cc->fns[cc->cur_fn].flags & JF_STRICT)) return;
    cc_error(cc, t.line, t.oct == JL_OCTAL ? "Octal literals are not allowed in strict mode." :
                         t.oct == JL_ZERO_DECIMAL ? "Decimals with leading zeros are not allowed in strict mode." :
                         t.oct == JL_OCTAL_ESCAPE ? "Octal escape sequences are not allowed in strict mode." :
                         "\\8 and \\9 are not allowed in strict mode.");
}

/* does a call written after a token take its place in V8's errors (Token::IsCallable)? A name's, super's and a word's that
   can be a name; not a reserved word's, nor a private name's: the parenthesis has the call then */
static int tok_callable(__const char *src, js_cc *cc, jtok t) {
    if (t.type != T_NAME || src[t.start] == '#') return 0;
    if (!kw_maybe(cc, t.str)) return 1;
    for (uint32_t i = 0; i < sizeof js_kw_reserved; i++)
        if (t.str == cc->kw[js_kw_reserved[i]]) return js_kw_reserved[i] == K_SUPER;
    return 1;
}
/* ... and is it a plain name's (Token::IDENTIFIER), a tagged template's place? */
static int tok_plain(__const char *src, js_cc *cc, jtok t) {
    if (!tok_callable(src, cc, t)) return 0;
    static const uint8_t words[] = { K_SUPER, K_GET, K_SET, K_OF, K_ASYNC, K_AWAIT, K_YIELD, K_LET, K_STATIC };
    if (!kw_maybe(cc, t.str)) return 1;
    for (uint32_t i = 0; i < sizeof words; i++) if (t.str == cc->kw[words[i]]) return 0;
    return 1;
}
/* a computed member's name in V8's inference: a string's that is no index, else "<computed>" */
static void inf_key(js_vm *vm, js_cc *cc, uint32_t n) {
    if (!cc->inf_depth) return;
    uint32_t ix;
    if (cc->nodes[n].k == N_STR) {
        uint32_t a = js_atom(vm, cc->nodes[n].s);
        if (!js_atom_index(vm, a, &ix)) { inf_member(cc, a); return; }
    }
    inf_push(cc, js_atom_ascii(vm, "<computed>"), 0);
}
/* null, true or false (op 1, 2, 3), its word at start */
static uint32_t word_node(js_cc *cc, uint32_t line, uint32_t start, uint32_t op) {
    uint32_t n = node(cc, N_NUM, line);
    cc->nodes[n].num = 0;
    cc->nodes[n].op = (uint16_t)op;
    cc->nodes[n].pos = start;
    return n;
}

/* a tagged template: the tag, which starts at start, called with the strings (op 1: one frozen array for this place in
   the source, its raw strings beside) and the substitutions */
static uint32_t p_tagged(CC, uint32_t tag, uint32_t start) {
    uint32_t line = cc->tok.line, tend = cc->prev.end, tpos = cc->tok.start - 1;
    uint32_t t = p_template(CCA);
    cc->nodes[t].op = 1;
    uint32_t n = node(cc, N_CALL, line);
    v8_at(cc, n, tpos);
    cc->nodes[n].a = tag;
    cc->nodes[n].pos = start;
    cc->nodes[n].d = tend;
    size_t mark = len(cc->tmp);
    push(cc->tmp, t);
    for (uint32_t i = 1; i < cc->nodes[t].b; i += 2) push(cc->tmp, cc->lists[cc->nodes[t].a + i]);
    { jlist tl_ = list_take(cc, mark); cc->nodes[n].b = tl_.off; cc->nodes[n].c = tl_.count; }
    return n;
}
static uint32_t p_primary(CC) {
    uint32_t line = cc->tok.line, start = cc->tok.start;
    jtok t = cc->tok;
    strict_literal(CCA, t);
    if (t.type == T_NUM) {
        uint32_t n = node(cc, N_NUM, line);
        cc->nodes[n].num = t.num;
        cc->nodes[n].pos = start;
        if (t.aux == 1) { cc->nodes[n].op = 4; cc->nodes[n].s = t.str; }     /* a BigInt: its record */
        lx(CCA);
        return n;
    }
    if (t.type == T_STR) { uint32_t n = node(cc, N_STR, line); cc->nodes[n].s = t.str; lx(CCA); return n; }
    if (t.type == T_TEMPLATE) {
        /* a template with no tag: an escape no cooked string has is V8's error */
        uint32_t n = p_template(CCA);
        for (uint32_t i = 0; i < cc->nodes[n].b && !cc->err; i += 2) {
            uint32_t tb = cc->nodes[cc->lists[cc->nodes[n].a + i]].op;
            if (tb) cc_error(cc, line, js_tb_msgs[tb]);
        }
        if (cc->nodes[n].b == 1) {
            /* with no substitution a string to V8 */
            cc->nodes[n].k = N_STR;
            cc->nodes[n].s = cc->nodes[cc->lists[cc->nodes[n].a]].s;
        }
        return n;
    }
    if (t.type == T_PUNCT && (t.op == P_SLASH || t.op == P_DIV_ASSIGN)) {
        lx_regex(CCA, t.start);
        uint32_t n = node(cc, N_REGEX, line);
        v8_at(cc, n, start);
        cc->nodes[n].s = cc->tok.str;
        cc->nodes[n].a = cc->tok.aux;
        {
            /* a literal's pattern is compiled with the script: its errors are early ones */
            vector<char> rerr;
            uint32_t re = 0;
            if (!cc->err && js_re_check(vm, cc->tok.str, cc->tok.aux, &re, &rerr)) {
                push(rerr, 0);
                cc_error(cc, line, data(rerr));
            }
            cc->nodes[n].b = re;
        }
        lx(CCA);
        return n;
    }
    if (t.type == T_PUNCT && t.op == P_LPAREN) {
        if (!p_no_params(CCA) && p_is_arrow(CCA)) return p_paren_arrow(CCA, 0, line, start);
        jtok p0 = cc->prev;
        uint32_t pos0 = cc->pos, line0 = cc->line;
        lx(CCA);
        cc->likely = cc->tok.start;           /* a function here is called next, V8 thinks: compiled at once */
        uint32_t e = p_expr(CCA, 0);
        expect_p(CCA, P_RPAREN, "')'");
        if (is_p(cc, P_ARROW) && !cc->err) {
            /* an arrow after what is no list of parameters, or on the line below one: read again as one, for its error */
            cc->tok = t; cc->prev = p0; cc->pos = pos0; cc->line = line0;
            return p_paren_arrow(CCA, 0, line, start);
        }
        paren_mark(cc, e);
        cc->arrow_end = 0;
        return e;
    }
    if (t.type == T_PUNCT && t.op == P_LBRACK) return p_array(CCA);
    if (t.type == T_PUNCT && t.op == P_LBRACE) return p_object(CCA);
    if (t.type == T_NAME) {
        uint32_t a = t.str;
        if (!t.aux) {
            if (a == cc->kw[K_THIS]) { uint32_t n = node(cc, N_THIS, line); lex_ctx(cc, 1); lx(CCA); return n; }
            if (a == cc->kw[K_NULL]) { lx(CCA); return word_node(cc, line, start, 1); }
            if (a == cc->kw[K_TRUE] || a == cc->kw[K_FALSE]) { lx(CCA); return word_node(cc, line, start, a == cc->kw[K_TRUE] ? 2 : 3); }
            if (a == cc->kw[K_FUNCTION]) {
                lx(CCA);
                uint32_t fl = 0;
                if (is_p(cc, P_STAR)) { lx(CCA); fl = JF_GENERATOR; }
                uint32_t name = 0;
                if (cc->tok.type == T_NAME) {
                    /* the name is the function's own, read as its code reads: yield a name in a function, not in a
                       generator */
                    if (name_refused_as(CCA, cc->tok, 0, (fl & JF_GENERATOR) != 0, 0)) { unexpected(CCA); return node(cc, N_HOLE, line); }
                    if (strict_eval_name(CCA, cc->tok.str, 0, line)) return node(cc, N_HOLE, line);
                    name = cc->tok.str;
                    lx(CCA);
                }
                return p_function(CCA, name, fl, 0, line, start);
            }
            if (a == cc->kw[K_CLASS]) return p_class(CCA, 0);
            if (a == cc->kw[K_ASYNC]) {
                /* async function, async (..) =>, async x =>; else async is a name */
                jtok t0 = cc->tok, p0 = cc->prev;
                uint32_t pos0 = cc->pos, line0 = cc->line;
                lx(CCA);
                if (!cc->tok.nl && is_kw(cc, K_FUNCTION)) {
                    lx(CCA);
                    uint32_t fl = JF_ASYNC;
                    if (is_p(cc, P_STAR)) { lx(CCA); fl |= JF_GENERATOR; }
                    uint32_t name = 0;
                    if (cc->tok.type == T_NAME) {
                        if (name_refused_as(CCA, cc->tok, 0, (fl & JF_GENERATOR) != 0, 1)) { unexpected(CCA); return node(cc, N_HOLE, line); }
                        if (strict_eval_name(CCA, cc->tok.str, 0, line)) return node(cc, N_HOLE, line);
                        name = cc->tok.str;
                        lx(CCA);
                    }
                    return p_function(CCA, name, fl, 0, line, start);
                }
                if (!cc->tok.nl && is_p(cc, P_LPAREN) && p_is_arrow(CCA)) return p_paren_arrow(CCA, JF_ASYNC, line, start);
                if (!cc->tok.nl && cc->tok.type == T_NAME) {
                    uint32_t pa = cc->tok.str;
                    jtok pt = cc->tok;
                    lx(CCA);
                    if (is_p(cc, P_ARROW)) {
                        if (name_refused(CCA, pt, 0)) { unexpected_tok(CCA, pt); return node(cc, N_HOLE, line); }
                        if (pa == cc->kw[K_AWAIT]) { cc_error(cc, line, "'await' is not a valid identifier name in an async function"); return node(cc, N_HOLE, line); }
                        if (cc->tok.nl) { unexpected(CCA); cc->nl_arrow = 1; return node(cc, N_HOLE, line); }
                        return p_name_arrow(CCA, pa, JF_ASYNC, line, start);
                    }
                }
                cc->tok = t0; cc->prev = p0; cc->pos = pos0; cc->line = line0;
            }
            if (a == cc->kw[K_SUPER]) {
                lx(CCA);
                /* where super stands, V8's early error before what follows it: its function the nearest not an
                   arrow; super() a derived class's constructor's, super.x and super[x] a method's (a class's
                   field initializers and static blocks are); a direct eval's code takes its site's word for it */
                int call = is_p(cc, P_LPAREN);
                int ok = (site_rights(vm, cc, cc->cur_fn) & (call ? JS_EVAL_SUPERC : JS_EVAL_SUPER)) != 0;
                if (!ok || !(call || is_p(cc, P_DOT) || is_p(cc, P_LBRACK))) {
                    cc_error(cc, line, "'super' keyword unexpected here");
                    return node(cc, N_HOLE, line);
                }
                if (call) {
                    uint32_t n = node(cc, N_SUPER_CALL, line);
                    v8_at(cc, n, start);
                    lex_ctx(cc, 0);
                    return p_args(CCA, n);
                }
                uint32_t n = node(cc, N_SUPER_MEMBER, line);     /* (V8's place: the name, or the bracket) */
                lex_ctx(cc, 1);
                if (is_p(cc, P_DOT)) {
                    lx(CCA);
                    v8_at(cc, n, cc->tok.start);
                    if (cc->tok.type != T_NAME) unexpected(CCA);
                    else if (atom_priv(vm, cc->tok.str)) cc_error(cc, line, "Unexpected private field");
                    cc->nodes[n].s = cc->tok.str;
                    inf_member(cc, cc->tok.str);
                    lx(CCA);
                } else {
                    lx(CCA);
                    cc->nodes[n].b = p_expr(CCA, 0);
                    cc->nodes[n].op = NF_COMPUTED;
                    inf_key(vm, cc, cc->nodes[n].b);
                    expect_p(CCA, P_RBRACK, "']'");
                }
                return n;
            }
            if (a == cc->kw[K_NEW]) {
                lx(CCA);
                if (is_p(cc, P_DOT)) {
                    lx(CCA);
                    if (!is_name(cc, K_TARGET)) { unexpected(CCA); return node(cc, N_HOLE, line); }
                    if (cc->tok.aux) { cc_error(cc, line, "'new.target' must not contain escaped characters"); return node(cc, N_HOLE, line); }
                    /* in a function (an arrow's its function's); a direct eval's code where its site is */
                    if (!(site_rights(vm, cc, cc->cur_fn) & JS_EVAL_NEWT)) {
                        cc_error(cc, line, "new.target expression is not allowed here");
                        return node(cc, N_HOLE, line);
                    }
                    lx(CCA);
                    lex_ctx(cc, 0);
                    return node(cc, N_NEW_TARGET, line);
                }
                uint32_t n = node(cc, N_NEW, line);
                v8_at(cc, n, start);
                if (is_kw(cc, K_SUPER)) {
                    jtok t0 = cc->tok, p0 = cc->prev;
                    uint32_t pos0 = cc->pos, line0 = cc->line;
                    lx(CCA);
                    int call = is_p(cc, P_LPAREN);
                    cc->tok = t0; cc->prev = p0; cc->pos = pos0; cc->line = line0;
                    if (call) { cc_error(cc, line, "'super' keyword unexpected here"); return n; }
                }
                if (is_kw(cc, K_IMPORT)) {
                    jtok t0 = cc->tok, p0 = cc->prev;
                    uint32_t pos0 = cc->pos, line0 = cc->line;
                    lx(CCA);
                    int call = is_p(cc, P_LPAREN);
                    cc->tok = t0; cc->prev = p0; cc->pos = pos0; cc->line = line0;
                    if (call) { cc_error(cc, line, "Cannot use new with import"); return n; }
                }
                /* the callee: a member expression, a tagged template its only call, its source pos to d */
                uint32_t cstart = tok_start(cc);
                if (!nest_in(vm, cc)) return n;
                uint32_t callee = p_primary(CCA);
                cc->depth--;
                for (;;) {
                    if (is_p(cc, P_DOT)) {
                        lx(CCA);
                        uint32_t m = node(cc, N_MEMBER, cc->tok.line);
                        cc->nodes[m].a = callee;
                        cc->nodes[m].s = cc->tok.str;
                        if (cc->tok.type != T_NAME) unexpected(CCA);
                        else if (atom_priv(vm, cc->tok.str)) { cc->nodes[m].op = NF_COMPUTED | NF_PRIVATE; cc->nodes[m].b = priv_ident(CCA, cc->tok.str, cc->tok.line); }
                        inf_member(cc, cc->tok.str);
                        lx(CCA);
                        callee = m;
                    } else if (is_p(cc, P_LBRACK)) {
                        lx(CCA);
                        uint32_t m = node(cc, N_MEMBER, cc->tok.line);
                        v8_at(cc, m, cc->prev.start);
                        cc->nodes[m].a = callee;
                        cc->nodes[m].b = p_expr(CCA, 0);
                        cc->nodes[m].op = NF_COMPUTED;
                        inf_key(vm, cc, cc->nodes[m].b);
                        expect_p(CCA, P_RBRACK, "']'");
                        callee = m;
                    } else if (is_p(cc, P_OPTCHAIN)) {
                        cc_error(cc, cc->tok.line, "Invalid optional chain from new expression");
                        break;
                    } else if (cc->tok.type == T_TEMPLATE) callee = p_tagged(CCA, callee, cstart);
                    else break;
                }
                cc->nodes[n].a = callee;
                cc->nodes[n].pos = cstart;
                cc->nodes[n].d = cc->prev.end;
                if (is_p(cc, P_LPAREN)) p_args(CCA, n);
                return n;
            }
            /* yield and await: names outside generators and async functions; in one,
               an operator only where an assignment (a unary for await) may stand */
            if (a == cc->kw[K_YIELD] && in_generator(cc)) { unexpected(CCA); lx(CCA); return node(cc, N_HOLE, line); }
            if (a == cc->kw[K_IMPORT]) {
                /* import(specifier[, options]): a module loaded, its namespace's promise;
                   import.meta: a module's own */
                lx(CCA);
                if (is_p(cc, P_DOT)) {
                    lx(CCA);
                    if (!is_name(cc, K_META)) { unexpected(CCA); return node(cc, N_HOLE, line); }
                    if (cc->tok.aux) { cc_error(cc, line, "'import.meta' must not contain escaped characters"); return node(cc, N_HOLE, line); }
                    if (cc->mode != JS_CC_MODULE) { cc_error(cc, line, "Cannot use 'import.meta' outside a module"); return node(cc, N_HOLE, line); }
                    lx(CCA);
                    return node(cc, N_IMPORT_META, line);
                }
                uint32_t n = node(cc, N_IMPORT_CALL, line);
                v8_at(cc, n, start);
                expect_p(CCA, P_LPAREN, "'(' after import");
                if (is_p(cc, P_RPAREN)) { cc_error(cc, line, "import() requires a specifier"); return n; }
                cc->nodes[n].a = p_assign(CCA, 0);
                if (is_p(cc, P_COMMA)) {
                    lx(CCA);
                    if (!is_p(cc, P_RPAREN)) {
                        cc->nodes[n].b = p_assign(CCA, 0);
                        if (is_p(cc, P_COMMA)) lx(CCA);
                    }
                }
                expect_p(CCA, P_RPAREN, "')' after import's specifier");
                return n;
            }
        }
        /* a reference: no reserved word (if, enum), nor in strict code a word it reserves */
        if (name_refused(CCA, t, 0)) { unexpected_tok(CCA, t); lx(CCA); return node(cc, N_HOLE, line); }
        if (args_refused(CCA, a, line)) { lx(CCA); return node(cc, N_HOLE, line); }
        if (atom_priv(vm, a)) {
            if (cc->in_class) priv_error(CCA, line, "Unexpected identifier '", a, "'");
            else priv_error(CCA, line, "Private field '", a, "' must be declared in an enclosing class");
            lx(CCA);
            return node(cc, N_HOLE, line);
        }
        lx(CCA);
        if (is_p(cc, P_ARROW) && !cc->tok.nl) return p_name_arrow(CCA, a, 0, line, start);
        inf_push(cc, a, 1);
        return ident_node(CCA, a, line);
    }
    unexpected_tok(CCA, t);
    lx(CCA);
    return node(cc, N_HOLE, line);
}

/* member accesses, calls and optional chains after a primary */
static uint32_t p_call(CC) {
    /* each call's callee is the source from here to its last token (pos, d) */
    uint32_t start = tok_start(cc);
    uint32_t e = p_primary(CCA);
    if (e && e == cc->arrow_end) return e;
    /* called: past a call or a ?. a member's place in V8's errors is its dot, not its name */
    int chain = 0, called = 0;
    while (!cc->err) {
        uint32_t line = cc->tok.line;
        if (is_p(cc, P_DOT) || is_p(cc, P_OPTCHAIN)) {
            int opt = is_p(cc, P_OPTCHAIN);
            uint32_t cend = cc->prev.end, dot = cc->tok.start;
            lx(CCA);
            if (opt) { chain = 1; called = 1; }
            if (opt && is_p(cc, P_LPAREN)) {
                uint32_t n = node(cc, N_CALL, line);
                cc->nodes[n].a = e;
                cc->nodes[n].op = NF_OPTIONAL;
                cc->nodes[n].pos = start;
                cc->nodes[n].d = cend;
                e = p_args(CCA, n);
                inf_drop(cc);
                continue;
            }
            if (opt && is_p(cc, P_LBRACK)) {
                lx(CCA);
                uint32_t m = node(cc, N_MEMBER, line);
                v8_at(cc, m, cc->prev.start);
                cc->nodes[m].a = e;
                cc->nodes[m].b = p_expr(CCA, 0);
                cc->nodes[m].op = NF_COMPUTED | NF_OPTIONAL;
                inf_key(vm, cc, cc->nodes[m].b);
                expect_p(CCA, P_RBRACK, "']'");
                e = m;
                continue;
            }
            if (cc->tok.type == T_TEMPLATE && opt) { cc_error(cc, line, "Invalid tagged template on optional chain"); break; }
            if (cc->tok.type != T_NAME) { unexpected(CCA); break; }
            uint32_t m = node(cc, N_MEMBER, line);
            if (called) v8_at(cc, m, dot);
            cc->nodes[m].pos = dot;
            cc->nodes[m].a = e;
            cc->nodes[m].s = cc->tok.str;
            inf_member(cc, cc->tok.str);
            cc->nodes[m].op = opt ? NF_OPTIONAL : 0;
            if (atom_priv(vm, cc->tok.str)) { cc->nodes[m].op |= NF_COMPUTED | NF_PRIVATE; cc->nodes[m].b = priv_ident(CCA, cc->tok.str, line); }
            lx(CCA);
            e = m;
        } else if (is_p(cc, P_LBRACK)) {
            lx(CCA);
            uint32_t m = node(cc, N_MEMBER, line);
            v8_at(cc, m, cc->prev.start);
            cc->nodes[m].a = e;
            cc->nodes[m].b = p_expr(CCA, 0);
            cc->nodes[m].op = NF_COMPUTED;
            inf_key(vm, cc, cc->nodes[m].b);
            expect_p(CCA, P_RBRACK, "']'");
            e = m;
        } else if (is_p(cc, P_LPAREN)) {
            uint32_t n = node(cc, N_CALL, line);
            if (tok_callable(src, cc, cc->prev)) v8_at(cc, n, cc->prev.start);
            called = 1;
            cc->nodes[n].a = e;
            cc->nodes[n].pos = start;
            cc->nodes[n].d = cc->prev.end;
            if (!chain && cc->nodes[e].k == N_IDENT && cc->nodes[e].s == cc->kw[K_EVAL]) {
                cc->nodes[n].op |= NF_EVAL;
                cc->nodes[n].s = cc->cur_scope;
                lex_ctx(cc, 0);
            }
            e = p_args(CCA, n);
            inf_drop(cc);
        } else if (cc->tok.type == T_TEMPLATE) {
            /* (none in an optional chain: V8's early error) */
            if (chain) { cc_error(cc, line, "Invalid tagged template on optional chain"); break; }
            e = p_tagged(CCA, e, start);
        } else break;
    }
    if (chain) {
        uint32_t c = node(cc, N_CHAIN, cc->nodes[e].line);
        v8_at(cc, c, 0);                      /* (V8 gives an optional chain's own node none: the source's start) */
        cc->nodes[c].a = e;
        e = c;
    }
    return e;
}

/* an update's or an assignment's simple target: a name, a member (none in an optional chain), super's */
static int simple_target(js_cc *cc, uint32_t e) {
    uint32_t k = cc->nodes[e].k;
    return k == N_IDENT || k == N_MEMBER || k == N_SUPER_MEMBER;
}

/* a call where a target stands: a ReferenceError when it runs, for old pages' sake, no early error (a tagged
   template's is one; in strict code too since V8 13: a page's) */
static int call_target(js_vm *vm, js_cc *cc, uint32_t e) {
    jnode c = cc->nodes[e];
    if (c.k != N_CALL || (c.op & NF_OPTIONAL) || (vm->host && cc_strict(cc))) return 0;
    return !(c.c && cc->nodes[cc->lists[c.b]].k == N_TEMPLATE && cc->nodes[cc->lists[c.b]].op == 1);
}

static uint32_t p_postfix(CC) {
    uint32_t e = p_call(CCA);
    if (e && e == cc->arrow_end) return e;
    if ((is_p(cc, P_INC) || is_p(cc, P_DEC)) && !cc->tok.nl) {
        if (!simple_target(cc, e) && !call_target(vm, cc, e)) { cc_error(cc, cc->tok.line, "Invalid left-hand side expression in postfix operation"); return e; }
        if (cc->nodes[e].k == N_IDENT && strict_eval_name(CCA, cc->nodes[e].s, 0, cc->tok.line)) return e;
        uint32_t n = node(cc, N_UPDATE, cc->tok.line);
        cc->nodes[n].op = (uint16_t)cc->tok.op;
        cc->nodes[n].a = e;
        lx(CCA);
        return n;
    }
    return e;
}

/* a number literal */
static int is_num_lit(js_cc *cc, uint32_t n) { return cc->nodes[n].k == N_NUM && cc->nodes[n].op == 0; }
/* the number V8's parser makes of an operator between two number literals: 1 when it does */
static int fold_num(uint32_t op, double x, double y, double *v) {
    int32_t ix = js_to_int32(x), iy = js_to_int32(y);
    switch (op) {
    case P_PLUS: *v = x + y; return 1;
    case P_MINUS: *v = x - y; return 1;
    case P_STAR: *v = x * y; return 1;
    case P_SLASH: *v = x / y; return 1;
    case P_PERCENT: *v = y == 0 || x != x || y != y || x == INFINITY || x == -INFINITY ? NAN : y == INFINITY || y == -INFINITY ? x : fmod(x, y); return 1;
    case P_POW: *v = y != y ? NAN : y == 0 ? 1 : (x == 1 || x == -1) && (y == INFINITY || y == -INFINITY) ? NAN : pow(x, y); return 1;
    case P_PIPE: *v = (double)(ix | iy); return 1;
    case P_AMP: *v = (double)(ix & iy); return 1;
    case P_CARET: *v = (double)(ix ^ iy); return 1;
    case P_SHL: *v = (double)(int32_t)((uint32_t)ix << (iy & 31)); return 1;
    case P_SAR: *v = (double)(ix >> (iy & 31)); return 1;
    case P_SHR: *v = (double)((uint32_t)ix >> (iy & 31)); return 1;
    default: return 0;
    }
}
/* a node a number literal, its place at (V8's: the operator's) */
static void num_lit(js_cc *cc, uint32_t n, uint32_t kind, double v, uint32_t place) {
    jnode e = cc->nodes[n];
    e.k = N_NUM;
    e.op = (uint16_t)kind;
    e.num = v;
    e.pos = place;
    e.a = e.b = e.s = 0;
    cc->nodes[n] = e;
}
/* a unary operator on a literal, which V8's parser makes a literal at the operator's place: a number's sign and
   complement (+5 is the 5, where it stands), !'s truth value */
static void fold_unary(js_vm *vm, js_cc *cc, uint32_t n) {
    jnode e = cc->nodes[n], o = cc->nodes[e.a];
    uint32_t place = (uint32_t)e.num;
    if (e.op == P_BANG) {
        int truth;
        if (o.k == N_STR) truth = vm->strs[o.s].len > 0;
        else if (o.k != N_NUM) return;
        else if (o.op == 4) truth = !js_big_is_zero(vm, jv_big(o.s));
        else truth = o.op ? o.op == 2 : o.num == o.num && o.num != 0;
        num_lit(cc, n, truth ? 3 : 2, 0, place);
    } else if (is_num_lit(cc, e.a))
        num_lit(cc, n, 0, e.op == P_MINUS ? -o.num : e.op == P_PLUS ? o.num : (double)~js_to_int32(o.num), e.op == P_PLUS ? o.pos : place);
}

/* e, or e ** the power after it */
static uint32_t p_pow(CC, uint32_t e, uint32_t line) {
    if (!is_p(cc, P_POW)) return e;
    lx(CCA);
    uint32_t n = node(cc, N_BINARY, line);
    v8_at(cc, n, cc->prev.start);
    cc->nodes[n].pos = cc->prev.start;
    cc->nodes[n].op = P_POW;
    cc->nodes[n].a = e;
    uint32_t r = p_unary(CCA);
    cc->nodes[n].b = r;
    double v;
    if (is_num_lit(cc, e) && is_num_lit(cc, r) && fold_num(P_POW, cc->nodes[e].num, cc->nodes[r].num, &v)) num_lit(cc, n, 0, v, cc->nodes[n].pos);
    return n;
}

#define POW_UNARY "Unary operator used immediately before exponentiation expression. Parenthesis must be used to disambiguate operator precedence"
static uint32_t p_unary_in(CC) {
    uint32_t line = cc->tok.line;
    /* the operand of a unary operator: its ** the operator's error (the flag this level's alone) */
    int no_pow = cc->no_pow != 0;
    cc->no_pow = 0;
    if (cc->tok.type == T_PUNCT) {
        uint32_t op = cc->tok.op;
        if (op == P_INC || op == P_DEC) {
            lx(CCA);
            /* ++() => x: nothing between the parentheses, no target */
            if (is_p(cc, P_LPAREN) && p_empty_parens(CCA)) { cc_error(cc, line, "Invalid left-hand side expression in prefix operation"); return node(cc, N_HOLE, line); }
            uint32_t n = node(cc, N_UPDATE, line);
            cc->nodes[n].op = (uint16_t)op;
            cc->nodes[n].d = NF_PREFIX;
            cc->no_pow = 1;                       /* (++x ** 2 is (++x) ** 2) */
            cc->nodes[n].a = p_unary(CCA);
            v8_at(cc, n, cc->prev.start);         /* (V8's place: the operand's last token) */
            if (!simple_target(cc, cc->nodes[n].a) && !call_target(vm, cc, cc->nodes[n].a)) cc_error(cc, line, "Invalid left-hand side expression in prefix operation");
            else if (cc->nodes[cc->nodes[n].a].k == N_IDENT) strict_eval_name(CCA, cc->nodes[cc->nodes[n].a].s, 0, line);
            return no_pow ? n : p_pow(CCA, n, line);
        }
        if (op == P_PLUS || op == P_MINUS || op == P_BANG || op == P_TILDE) {
            lx(CCA);
            uint32_t n = node(cc, N_UNARY, line);
            v8_at(cc, n, cc->prev.start);
            if (op == P_BANG) cc->likely = cc->tok.start;      /* !function () {}(): compiled at once */
            cc->nodes[n].op = (uint16_t)op;
            cc->no_pow = 1;
            cc->nodes[n].a = p_unary(CCA);
            if (is_p(cc, P_POW)) cc_error(cc, cc->tok.line, POW_UNARY);
            fold_unary(vm, cc, n);
            return n;
        }
    }
    if (is_kw(cc, K_TYPEOF) || is_kw(cc, K_VOID) || is_kw(cc, K_DELETE)) {
        uint32_t which = is_kw(cc, K_TYPEOF) ? 1000 : is_kw(cc, K_VOID) ? 1001 : 1002;
        lx(CCA);
        uint32_t n = node(cc, N_UNARY, line);
        v8_at(cc, n, cc->prev.start);
        cc->nodes[n].op = (uint16_t)which;
        cc->no_pow = 1;
        cc->nodes[n].a = p_unary(CCA);
        uint32_t gone = cc->nodes[n].a;
        if (cc->nodes[gone].k == N_CHAIN) gone = cc->nodes[gone].a;
        if (which == 1002 && cc->nodes[gone].k == N_MEMBER && (cc->nodes[gone].op & NF_PRIVATE))
            cc_error(cc, line, "Private fields can not be deleted");
        if (which == 1002 && cc->nodes[cc->nodes[n].a].k == N_IDENT && cc_strict(cc))
            cc_error(cc, line, "Delete of an unqualified identifier in strict mode.");
        if (is_p(cc, P_POW)) cc_error(cc, cc->tok.line, POW_UNARY);
        return n;
    }
    if (is_name(cc, K_AWAIT) && in_async(cc)) {
        /* await in an async function (outside one, a name) */
        if (in_async(cc) == 2) {
            int e0 = cc->err;
            cc_error(cc, line, "Illegal await-expression in formal parameters of async function");
            if (!e0) cc->await_head = (uint32_t)in_head(cc);
            return node(cc, N_HOLE, line);
        }
        if (cc->tok.aux) { cc_error(cc, line, KW_ESC); return node(cc, N_HOLE, line); }
        lx(CCA);
        uint32_t n = node(cc, N_AWAIT, line);
        v8_at(cc, n, cc->prev.start);
        if (cc->cur_fn == 0) cc->tla = 1;
        cc->no_pow = 1;
        cc->nodes[n].a = p_unary(CCA);
        if (is_p(cc, P_POW)) cc_error(cc, cc->tok.line, POW_UNARY);
        return n;
    }
    uint32_t e = p_postfix(CCA);
    return no_pow ? e : p_pow(CCA, e, line);
}

static int binop_prec(js_cc *cc, int no_in, uint32_t *op) {
    if (cc->tok.type == T_NAME && !cc->tok.aux) {
        if (cc->tok.str == cc->kw[K_INSTANCEOF]) { *op = P_INSTANCEOF; return 8; }
        if (cc->tok.str == cc->kw[K_IN] && !no_in) { *op = P_IN; return 8; }
        return 0;
    }
    if (cc->tok.type != T_PUNCT) return 0;
    *op = cc->tok.op;
    switch (cc->tok.op) {
    case P_NULLISH: return 1;
    case P_OR: return 2;
    case P_AND: return 3;
    case P_PIPE: return 4;
    case P_CARET: return 5;
    case P_AMP: return 6;
    case P_EQ: case P_NE: case P_SEQ: case P_SNE: return 7;
    case P_LT: case P_GT: case P_LE: case P_GE: return 8;
    case P_SHL: case P_SAR: case P_SHR: return 9;
    case P_PLUS: case P_MINUS: return 10;
    case P_STAR: case P_SLASH: case P_PERCENT: return 11;
    default: return 0;
    }
}

/* a logical node that op may not join without parentheses: ?? with || or && */
static int nullish_mix(js_cc *cc, uint32_t n, uint32_t op) {
    if (op != P_NULLISH && op != P_OR && op != P_AND) return 0;
    jnode e = cc->nodes[n];
    if (e.k != N_LOGICAL || paren_is(cc, n)) return 0;
    return op == P_NULLISH ? e.op != P_NULLISH : e.op == P_NULLISH;
}

/* a binary node's own place: its operator's, but of a chain of one operator (a + b + c, a && b && c: V8's nary
   operation, parentheses or not) its first operand's */
static uint32_t nary_pos(js_cc *cc, uint32_t left, uint32_t op, uint32_t at_op) {
    jnode l = cc->nodes[left];
    if ((l.k != N_BINARY && l.k != N_LOGICAL) || l.op != op) return at_op;
    if (op == P_POW || op == P_IN || op == P_INSTANCEOF || (op >= P_LT && op <= P_SNE)) return at_op;
    return (uint32_t)l.num != l.pos ? (uint32_t)l.num : v8_pos(cc, l.a);
}

static uint32_t p_binary(CC, int min_prec, int no_in) {
    uint32_t left;
    if (min_prec <= 8 && cc->tok.type == T_NAME && atom_priv(vm, cc->tok.str)) {
        /* #x in o: the private name before in, else none */
        uint32_t line = cc->tok.line, nm = cc->tok.str;
        left = node(cc, N_PRIV_NAME, line);
        cc->nodes[left].s = nm;
        cc->nodes[left].a = priv_ident(CCA, nm, line);
        lx(CCA);
        if (no_in || !is_kw(cc, K_IN)) {
            if (cc->in_class) priv_error(CCA, line, "Unexpected identifier '", nm, "'");
            else priv_error(CCA, line, "Private field '", nm, "' must be declared in an enclosing class");
            return left;
        }
    } else left = p_unary(CCA);
    for (;;) {
        uint32_t op = 0;
        if (left && left == cc->arrow_end) break;
        int prec = binop_prec(cc, no_in, &op);
        if (!prec || prec < min_prec || cc->err) break;
        uint32_t line = cc->tok.line, opos = cc->tok.start;
        /* ?? beside || or && unparenthesized: V8 names the operator that joins them */
        if (nullish_mix(cc, left, op)) { unexpected(CCA); break; }
        lx(CCA);
        if (op == P_NULLISH) opos = tok_start(cc);      /* (V8's place: its right operand's first token) */
        uint32_t right = p_binary(CCA, prec + 1, no_in);
        if (!cc->err && nullish_mix(cc, right, op)) {
            jnode rn = cc->nodes[right];
            cc_error(cc, line, rn.op == P_NULLISH ? "Unexpected token '?\?'" : rn.op == P_OR ? "Unexpected token '||'" : "Unexpected token '&&'");
            break;
        }
        double v;
        if (is_num_lit(cc, left) && is_num_lit(cc, right) && fold_num(op, cc->nodes[left].num, cc->nodes[right].num, &v)) {
            left = node(cc, N_NUM, line);
            num_lit(cc, left, 0, v, opos);
            continue;
        }
        uint32_t n = node(cc, op == P_AND || op == P_OR || op == P_NULLISH ? N_LOGICAL : N_BINARY, line);
        v8_at(cc, n, nary_pos(cc, left, op, opos));
        cc->nodes[n].pos = opos;
        cc->nodes[n].op = (uint16_t)op;
        cc->nodes[n].a = left;
        cc->nodes[n].b = right;
        left = n;
    }
    return left;
}

static uint32_t p_cond(CC, int no_in) {
    uint32_t place = tok_start(cc), c = p_binary(CCA, 1, no_in);
    if (c && c == cc->arrow_end) return c;
    if (is_p(cc, P_QUESTION)) {
        uint32_t n = node(cc, N_COND, cc->tok.line);
        v8_at(cc, n, place);                  /* (V8's: the condition's first token) */
        lx(CCA);
        cc->nodes[n].a = c;
        cc->nodes[n].b = p_assign(CCA, 0);
        expect_p(CCA, P_COLON, "':' in a conditional expression");
        uint32_t d = nest_same(cc);
        cc->tail = 1;
        cc->nodes[n].c = p_assign(CCA, no_in);
        cc->depth = d;
        return n;
    }
    return c;
}

static int is_assign_op(uint32_t op) {
    return op == P_ASSIGN || op == P_ADD_ASSIGN || op == P_SUB_ASSIGN || op == P_MUL_ASSIGN || op == P_DIV_ASSIGN || op == P_MOD_ASSIGN ||
           op == P_POW_ASSIGN || op == P_SHL_ASSIGN || op == P_SAR_ASSIGN || op == P_SHR_ASSIGN || op == P_BAND_ASSIGN ||
           op == P_BOR_ASSIGN || op == P_BXOR_ASSIGN || op == P_LAND_ASSIGN || op == P_LOR_ASSIGN || op == P_NULLISH_ASSIGN;
}

/* how deep a source nests: as far as the C stack goes, then V8's RangeError (cc_room). A level holds JS_LEVEL_HOLDS
   values at most on the value stack, and the calls' and the arrays' own JS_HELD_MAX in all: JS_NEST_MAX levels are
   within that stack's margin (JS_STACK_MARGIN), and a function whose source goes deeper has room for the rest in its
   frame (gen_function) */
#define JS_NEST_MAX 400
#define JS_LEVEL_HOLDS 8u
#define JS_HELD_MAX 8000u
static uint32_t p_assign_in(CC, int no_in);
static uint32_t p_unary_in(CC);
static uint32_t p_stmt_in(CC);
static int cc_room(js_vm *vm, js_cc *cc) {
    if (!js_c_low(vm)) return 1;
    if (!cc->err) cc->too_deep = 1;
    cc_error(cc, cc->tok.line, "Maximum call stack size exceeded");
    return 0;
}
static int nest_in(js_vm *vm, js_cc *cc) {
    if (!cc_room(vm, cc)) return 0;
    if (++cc->depth > JS_NEST_MAX && cc->depth - JS_NEST_MAX > cc->fns[cc->cur_fn].deep) cc->fns[cc->cur_fn].deep = cc->depth - JS_NEST_MAX;
    return 1;
}
/* the last branch of a chain (a ? b : c ? d : ..., else if ... else if ...): no level deeper, for nothing is held */
static uint32_t nest_same(js_cc *cc) {
    uint32_t d = cc->depth;
    if (d) cc->depth = d - 1;
    return d;
}
static uint32_t p_assign(CC, int no_in) {
    uint32_t tail = cc->tail;
    cc->tail = 0;
    if (!nest_in(vm, cc)) return 0;
    uint32_t it = inf_open(cc), as0 = cc->asn_start;
    cc->asn_start = cc->tok.start;
    cc->noin = (uint32_t)no_in;
    uint32_t r = p_assign_in(CCA, no_in);
    if (!tail) cc->nl_arrow = 0;
    cc->asn_start = as0;
    inf_close(cc, it);
    cc->depth--;
    return r;
}
/* the functions waiting for a name at an assignment's (a declarator's) value: named, but when the value is a call (it is
   not the value then) */
static void inf_value(js_vm *vm, js_cc *cc, uint32_t v) {
    if (cc->nodes[v].k == N_CALL || cc->nodes[v].k == N_NEW) inf_drop(cc);
    else inf_infer(vm, cc);
}
static uint32_t p_unary(CC) {
    if (!nest_in(vm, cc)) return 0;
    uint32_t r = p_unary_in(CCA);
    cc->depth--;
    return r;
}
static uint32_t p_stmt(CC) {
    if (!nest_in(vm, cc)) return 0;
    uint32_t start = cc->tok.start;
    uint32_t r = p_stmt_in(CCA);
    uint32_t k = cc->nodes[r].k;
    if ((k >= N_IF && k <= N_SWITCH) || k == N_WITH) v8_at(cc, r, start);      /* its keyword's place */
    cc->depth--;
    return r;
}

/* a yield's operand left out: what follows cannot begin one */
static int yield_bare(js_cc *cc) {
    if (cc->tok.nl || cc->tok.type == T_EOF) return 1;
    if (cc->tok.type == T_NAME) return !cc->tok.aux && (cc->tok.str == cc->kw[K_IN] || cc->tok.str == cc->kw[K_OF]);
    if (cc->tok.type != T_PUNCT) return 0;
    uint32_t op = cc->tok.op;
    return op == P_RPAREN || op == P_RBRACK || op == P_RBRACE || op == P_COMMA || op == P_SEMI || op == P_COLON || op == P_QUESTION;
}

static uint32_t p_assign_in(CC, int no_in) {
    if (is_name(cc, K_YIELD) && in_generator(cc)) {
        uint32_t line = cc->tok.line;
        if (in_generator(cc) == 2) { cc_error(cc, line, "Yield expression not allowed in formal parameter"); return node(cc, N_HOLE, line); }
        if (cc->tok.aux) { cc_error(cc, line, KW_ESC); return node(cc, N_HOLE, line); }
        lx(CCA);
        uint32_t n = node(cc, N_YIELD, line);
        v8_at(cc, n, cc->prev.start);
        cc->tail = 1;
        if (!cc->tok.nl && is_p(cc, P_STAR)) { lx(CCA); cc->nodes[n].op = 1; cc->nodes[n].a = p_assign(CCA, no_in); }
        else if (!yield_bare(cc)) cc->nodes[n].a = p_assign(CCA, no_in);
        cc->tail = 0;
        return n;
    }
    uint32_t left = p_cond(CCA, no_in);
    if (left && left == cc->arrow_end) return left;
    if (is_p(cc, P_ARROW) && !cc->err) {
        /* no parameters before it: what V8 would take for them, and a line's end between, named apart */
        if (paren_is(cc, left) || cc->nodes[left].k == N_IDENT) { unexpected(CCA); cc->nl_arrow = (uint32_t)cc->tok.nl; }
        else cc_error(cc, cc->tok.line, "Malformed arrow function parameter list");
        return left;
    }
    if (cc->tok.type == T_PUNCT && is_assign_op(cc->tok.op)) {
        uint32_t op = cc->tok.op, line = cc->tok.line;
        lx(CCA);
        uint32_t n = node(cc, N_ASSIGN, line);
        v8_at(cc, n, cc->prev.start);
        cc->nodes[n].op = (uint16_t)op;
        uint32_t lk = cc->nodes[left].k;
        if ((lk == N_ARRAY || lk == N_OBJECT) && paren_is(cc, left)) {
            if (cc->sub_start == cc->asn_start + 1) cc_error(cc, line, BAD_TARGET);
            else cc_error(cc, line, "Invalid left-hand side in assignment");
        }
        else if (op == P_ASSIGN && (lk == N_ARRAY || lk == N_OBJECT)) left = to_pattern(CCA, left);
        else if (!simple_target(cc, left) && (op == P_LAND_ASSIGN || op == P_LOR_ASSIGN || op == P_NULLISH_ASSIGN || !call_target(vm, cc, left)))
            cc_error(cc, line, "Invalid left-hand side in assignment");
        else if (lk == N_IDENT) strict_eval_name(CCA, cc->nodes[left].s, 0, line);
        cc->nodes[n].a = left;
        cc->nodes[n].pos = tok_start(cc);
        cc->tail = 1;
        cc->nodes[n].b = p_assign(CCA, no_in);
        cc->nodes[n].d = cc->prev.end;
        if (op == P_ASSIGN || op == P_LAND_ASSIGN || op == P_LOR_ASSIGN || op == P_NULLISH_ASSIGN) inf_value(vm, cc, cc->nodes[n].b);
        else inf_drop(cc);
        return n;
    }
    return left;
}

static uint32_t p_expr(CC, int no_in) {
    uint32_t e = p_assign(CCA, no_in), first = e, k = 0;
    while (is_p(cc, P_COMMA) && !cc->err) {
        uint32_t n = node(cc, N_SEQ, cc->tok.line);
        lx(CCA);
        cc->nodes[n].a = e;
        cc->nodes[n].b = p_assign(CCA, no_in);
        /* V8's place: two expressions' the second's, more the first's */
        v8_at(cc, n, v8_pos(cc, k++ ? first : cc->nodes[n].b));
        e = n;
    }
    return e;
}

/* ---- classes ---- */

/* a class's fields function (FN_FIELDS) or static initializer (FN_STATIC): a method of the class, its scope under the
   class's */
static uint32_t class_init_fn(CC, uint32_t ci, uint32_t kind, uint32_t line, uint32_t start) {
    uint32_t f = fn_new(cc, 0, JF_METHOD | JF_STRICT | kind, line, start);
    uint32_t saved_fn = cc->cur_fn, saved_scope = cc->cur_scope;
    cc->cur_fn = f;
    cc->fns[f].scope = scope_new(cc, SC_FUNC);
    cc->fns[f].cls = ci + 1;
    cc->cur_fn = saved_fn;
    cc->cur_scope = saved_scope;
    return f;
}

static uint32_t p_class(CC, int is_decl) {
    uint32_t line = cc->tok.line, cstart = cc->tok.start;
    lx(CCA);
    uint32_t name = 0;
    if (cc->tok.type == T_NAME && !is_kw(cc, K_EXTENDS)) {
        if (name_refused(CCA, cc->tok, 0)) { unexpected(CCA); return node(cc, N_HOLE, line); }
        if (args_refused(CCA, cc->tok.str, line)) return node(cc, N_HOLE, line);
        if (name_refused(CCA, cc->tok, 1)) {
            /* a class's name is strict code's, and named so */
            uint32_t sin = cc->in_class;
            cc->in_class = 1;
            unexpected_tok(CCA, cc->tok);
            cc->in_class = sin;
            return node(cc, N_HOLE, line);
        }
        if (strict_eval_name(CCA, cc->tok.str, 1, line)) return node(cc, N_HOLE, line);
        name = cc->tok.str;
        lx(CCA);
    }
    else if (is_decl) unexpected(CCA);
    jclass k;
    memset(&k, 0, sizeof k);
    k.name = name;
    k.line = line;
    if (is_decl && name) k.decl = declare(CCA, name, D_CLASS, line);
    /* the class's own scope: its name's inner binding (immutable, in its dead zone until the class is made) and its
       fields' computed keys; the heritage and every element are read in it */
    uint32_t outer_scope = cc->cur_scope;
    cc->cur_scope = scope_new(cc, SC_BLOCK);
    k.scope = cc->cur_scope;
    if (name) k.inner = declare(CCA, name, D_CONST, line);
    if (is_kw(cc, K_EXTENDS)) {
        lx(CCA);
        k.h_first = (uint32_t)len(cc->refs);
        uint32_t hin = cc->in_heritage, as0 = cc->asn_start;
        cc->in_heritage = 1;
        cc->asn_start = JS_NO_ARROW;
        k.extends = p_call(CCA);
        cc->in_heritage = hin;
        cc->asn_start = as0;
        k.h_end = (uint32_t)len(cc->refs);
    }
    push(cc->classes, k);
    uint32_t ci = (uint32_t)(len(cc->classes) - 1), body0 = cc->tok.start;
    expect_p(CCA, P_LBRACE, "'{' before a class's body");
    uint32_t saved_in = cc->in_class;
    cc->in_class = 1;
    size_t mark = len(cc->tmp);
    uint32_t fields_fn = 0, static_fn = 0;
    uint32_t nfields = 0, nkeys = 0;
    while (!is_p(cc, P_RBRACE) && !cc->err) {
        if (is_p(cc, P_SEMI)) { lx(CCA); continue; }
        uint32_t mline = cc->tok.line, mstart = cc->tok.start;
        uint32_t p = node(cc, N_PROP, mline);
        uint32_t flags = 0;
        if (is_kw(cc, K_STATIC)) {
            jtok t0 = cc->tok, p0 = cc->prev;
            uint32_t pos0 = cc->pos, line0 = cc->line;
            lx(CCA);
            if (is_p(cc, P_LPAREN) || is_p(cc, P_ASSIGN) || is_p(cc, P_SEMI) || is_p(cc, P_RBRACE)) { cc->tok = t0; cc->prev = p0; cc->pos = pos0; cc->line = line0; }
            else { flags |= NF_STATIC; mstart = cc->tok.start; }   /* a static method's text begins after static */
            if ((flags & NF_STATIC) && is_p(cc, P_LBRACE)) {
                /* a static block: a method of its own in the static initializer, its body the block's statements */
                if (!static_fn) static_fn = class_init_fn(CCA, ci, FN_STATIC, mline, body0);
                uint32_t saved_fn = cc->cur_fn, saved_scope = cc->cur_scope;
                cc->cur_fn = static_fn;
                cc->cur_scope = cc->fns[static_fn].scope;
                uint32_t bf = fn_new(cc, 0, JF_METHOD | JF_STRICT | FN_BLOCK, mline, body0);   /* (V8's: the initializer's place) */
                cc->cur_fn = bf;
                cc->fns[bf].scope = scope_new(cc, SC_FUNC);
                cc->cur_scope = cc->fns[bf].scope;
                uint32_t body = node(cc, N_BLOCK, mline);
                expect_p(CCA, P_LBRACE, "'{'");
                { uint32_t so, sn; p_statements(CCA, &so, &sn); cc->nodes[body].a = so; cc->nodes[body].b = sn; }
                expect_p(CCA, P_RBRACE, "'}' after a static block");
                cc->fns[bf].body = body;
                cc->cur_fn = saved_fn;
                cc->cur_scope = saved_scope;
                cc->nodes[p].op = PK_BLOCK;
                cc->nodes[p].d = flags;
                cc->nodes[p].b = bf;
                push(cc->tmp, p);
                continue;
            }
        }
        uint32_t kind = PK_METHOD, it = inf_open(cc);
        if (esc_modifier(CCA)) break;
        if (is_kw(cc, K_GET) || is_kw(cc, K_SET)) {
            uint32_t which = is_kw(cc, K_GET) ? PK_GET : PK_SET;
            jtok t0 = cc->tok, p0 = cc->prev;
            uint32_t pos0 = cc->pos, line0 = cc->line;
            lx(CCA);
            if (!is_p(cc, P_LPAREN) && !is_p(cc, P_ASSIGN) && !is_p(cc, P_SEMI) && !is_p(cc, P_RBRACE) && !is_p(cc, P_STAR)) kind = which;
            else { cc->tok = t0; cc->prev = p0; cc->pos = pos0; cc->line = line0; }
        }
        /* *m() a generator method; async m() an async one (async alone a member's name) */
        uint32_t mfl = 0;
        if (kind == PK_METHOD && is_p(cc, P_STAR)) { lx(CCA); mfl = JF_GENERATOR; }
        else if (kind == PK_METHOD && is_kw(cc, K_ASYNC)) {
            jtok t0 = cc->tok, p0 = cc->prev;
            uint32_t pos0 = cc->pos, line0 = cc->line;
            lx(CCA);
            if (!cc->tok.nl && !is_p(cc, P_LPAREN) && !is_p(cc, P_ASSIGN) && !is_p(cc, P_SEMI) && !is_p(cc, P_RBRACE)) {
                mfl = JF_ASYNC;
                if (is_p(cc, P_STAR)) { lx(CCA); mfl = JF_ASYNC | JF_GENERATOR; }
            } else { cc->tok = t0; cc->prev = p0; cc->pos = pos0; cc->line = line0; }
        }
        int computed;
        uint32_t key = p_prop_key(CCA, &computed);
        cc->nodes[p].a = key;
        cc->nodes[p].d = flags | (computed ? NF_COMPUTED : 0);
        if (!computed) inf_member(cc, cc->nodes[key].s);
        if ((mfl || kind == PK_GET || kind == PK_SET) && !is_p(cc, P_LPAREN)) { unexpected(CCA); break; }
        /* V8's early errors for a class's element names */
        uint32_t kname = computed ? 0 : cc->nodes[key].s;
        int priv = atom_priv(vm, kname);
        if ((flags & NF_STATIC) && kname == A_PROTOTYPE) { cc_error(cc, mline, "Classes may not have a static property named 'prototype'"); break; }
        if (priv && is_p(cc, P_LPAREN) && kname == js_atom_ascii(vm, "#constructor")) { cc_error(cc, mline, "Class constructor may not be a private method"); break; }
        if (!is_p(cc, P_LPAREN) && (kname == cc->kw[K_CONSTRUCTOR] || kname == js_atom_ascii(vm, "#constructor"))) {
            cc_error(cc, mline, "Classes may not have a field named 'constructor'");
            break;
        }
        if (!(flags & NF_STATIC) && kname == cc->kw[K_CONSTRUCTOR] && is_p(cc, P_LPAREN)) {
            if (kind != PK_METHOD) { cc_error(cc, mline, "Class constructor may not be an accessor"); break; }
            if (mfl & JF_ASYNC) { cc_error(cc, mline, "Class constructor may not be an async method"); break; }
            if (mfl & JF_GENERATOR) { cc_error(cc, mline, "Class constructor may not be a generator"); break; }
            if (cc->classes[ci].ctor) { cc_error(cc, mline, "A class may only have one constructor"); break; }
        }
        if (is_p(cc, P_LPAREN)) {
            int ctor = !computed && !(flags & NF_STATIC) && kind == PK_METHOD && cc->nodes[key].s == cc->kw[K_CONSTRUCTOR];
            uint32_t ff = JF_METHOD | JF_STRICT | (kind == PK_GET ? JF_GETTER : 0) | mfl;
            if (ctor) ff = JF_CLASS_CTOR | JF_STRICT | (cc->classes[ci].extends ? JF_DERIVED : 0);
            uint32_t fname = computed ? 0 : kind == PK_GET || kind == PK_SET ? accessor_name(vm, kind, cc->nodes[key].s) : cc->nodes[key].s;
            uint32_t f = p_function(CCA, fname, ff, 0, mline, mstart);
            if (kind == PK_GET || kind == PK_SET) accessor_params(CCA, cc->nodes[f].a, kind, mline);
            if (ctor) {
                cc->classes[ci].ctor = cc->nodes[f].a;
                cc->fns[cc->nodes[f].a].name = name;
                cc->fns[cc->nodes[f].a].cls = ci + 1;
                inf_close(cc, it);
                continue;
            }
            cc->nodes[p].op = (uint16_t)kind;
            cc->nodes[p].b = f;
            if (priv) {
                /* a private method or accessor: its function kept in a binding of the class's scope, an instance's
                   installed on each instance by the fields function (made for it), a static one's on the class */
                uint32_t pi = priv_declare(CCA, ci, kname, kind == PK_GET ? PV_GET : kind == PK_SET ? PV_SET : PV_METHOD, (flags & NF_STATIC) != 0, mline);
                cc->nodes[p].d |= NF_PRIVATE;
                cc->nodes[p].c = pi + 1;
                if (!(flags & NF_STATIC) && !fields_fn) fields_fn = class_init_fn(CCA, ci, FN_FIELDS, mline, body0);
            }
        } else {
            /* a field: its initializer is read in a function of its own, the instances' fields function (run on each
               new instance) or the static initializer (run once, the class its this). A computed key is read when the
               class is made, into a hidden binding of the class's scope: c its store, s its read in that function */
            cc->nodes[p].op = PK_FIELD;
            uint32_t ff;
            if (flags & NF_STATIC) {
                if (!static_fn) static_fn = class_init_fn(CCA, ci, FN_STATIC, mline, body0);
                ff = static_fn;
            } else {
                if (!fields_fn) fields_fn = class_init_fn(CCA, ci, FN_FIELDS, mline, body0);
                ff = fields_fn;
                nfields++;
            }
            uint32_t hidden = 0;
            if (priv) {
                uint32_t pi = priv_declare(CCA, ci, kname, PV_FIELD, (flags & NF_STATIC) != 0, mline);
                cc->nodes[p].d |= NF_PRIVATE;
                cc->nodes[p].c = pi + 1;
                hidden = cc->privs[pi].hidden;
            }
            if (computed) {
                char hn[48];
                snprintf(hn, sizeof hn, " class %u key %u", ci, nkeys++);
                hidden = js_atom_ascii(vm, hn);
                declare(CCA, hidden, D_LET, mline);
                cc->nodes[p].c = ident_node(CCA, hidden, mline);
            }
            uint32_t saved_fn = cc->cur_fn, saved_scope = cc->cur_scope;
            cc->cur_fn = ff;
            cc->cur_scope = cc->fns[ff].scope;
            if (computed || priv) cc->nodes[p].s = ident_node(CCA, hidden, mline);
            if (is_p(cc, P_ASSIGN)) {
                lx(CCA);
                cc->nodes[p].b = p_assign(CCA, 0);
            }
            cc->cur_fn = saved_fn;
            cc->cur_scope = saved_scope;
            semi(CCA);
        }
        inf_infer(vm, cc);
        inf_close(cc, it);
        push(cc->tmp, p);
    }
    uint32_t cend = cc->tok.end;
    expect_p(CCA, P_RBRACE, "'}' after a class's body");
    cc->in_class = saved_in;
    { jlist tl_ = list_take(cc, mark); cc->classes[ci].members = tl_.off; cc->classes[ci].nmembers = tl_.count; }
    cc->classes[ci].fields_fn = fields_fn;
    cc->classes[ci].static_fn = static_fn;
    cc->classes[ci].nfields = nfields;
    /* an instance's private methods and accessors: the fields function's reads of their symbols and functions */
    if (fields_fn) {
        uint32_t saved_fn = cc->cur_fn, saved_scope = cc->cur_scope;
        cc->cur_fn = fields_fn;
        cc->cur_scope = cc->fns[fields_fn].scope;
        for (uint32_t pi = cc->classes[ci].pfirst; pi; pi = cc->privs[pi - 1].pnext) {
            size_t i = pi - 1;
            jpriv q = cc->privs[i];
            if (q.kind & (PV_FIELD | PV_STATIC)) continue;
            uint32_t isym = ident_node(CCA, q.hidden, q.line), ifn = 0, iget = 0, iset = 0;
            if (q.kind & PV_METHOD) ifn = ident_node(CCA, priv_hidden(vm, q.name, " fn"), q.line);
            if (q.kind & PV_GET) iget = ident_node(CCA, priv_hidden(vm, q.name, " get"), q.line);
            if (q.kind & PV_SET) iset = ident_node(CCA, priv_hidden(vm, q.name, " set"), q.line);
            cc->privs[i].isym = isym;
            cc->privs[i].ifn = ifn;
            cc->privs[i].iget = iget;
            cc->privs[i].iset = iset;
        }
        cc->cur_fn = saved_fn;
        cc->cur_scope = saved_scope;
    }
    if (!cc->classes[ci].ctor) {
        /* the constructor not written: an empty one, or super(...args) */
        uint32_t f = fn_new(cc, name, JF_CLASS_CTOR | JF_STRICT | FN_DEFAULT_CTOR | (cc->classes[ci].extends ? JF_DERIVED | JF_HAS_REST : 0), line, cstart);
        uint32_t saved_fn = cc->cur_fn, saved_scope = cc->cur_scope;
        cc->cur_fn = f;
        cc->fns[f].scope = scope_new(cc, SC_FUNC);
        cc->fns[f].cls = ci + 1;
        cc->cur_fn = saved_fn;
        cc->cur_scope = saved_scope;
        cc->classes[ci].ctor = f;
    }
    /* the constructor's text is the class's own, as toString gives it */
    cc->fns[cc->classes[ci].ctor].src_start = cstart;
    cc->fns[cc->classes[ci].ctor].src_end = cend;
    inf_add(cc, cc->classes[ci].ctor);
    cc->cur_scope = outer_scope;
    uint32_t n = node(cc, is_decl ? N_CLASSDECL : N_CLASS, line);
    v8_at(cc, n, cstart);
    cc->nodes[n].a = ci;
    return n;
}

/* ---- statements ---- */

static uint32_t p_var(CC, uint32_t kind, int no_in, int need_init) {
    uint32_t n = node(cc, N_VAR, cc->tok.line);
    cc->nodes[n].op = (uint16_t)kind;
    lx(CCA);
    size_t mark = len(cc->tmp);
    for (;;) {
        uint32_t d = node(cc, N_DECL, cc->tok.line), it = inf_open(cc);
        cc->nodes[d].a = p_binding(CCA, kind);
        v8_at(cc, n, cc->prev.start);          /* a for-in's or a for-of's declaration: its last token */
        if (is_p(cc, P_ASSIGN)) {
            lx(CCA);
            cc->nodes[d].pos = tok_start(cc);
            cc->nodes[d].b = p_assign(CCA, no_in);
            cc->nodes[d].d = cc->prev.end;
            inf_value(vm, cc, cc->nodes[d].b);
        }
        else if ((need_init || !(is_kw(cc, K_OF) || is_kw(cc, K_IN))) && (kind == D_CONST || cc->nodes[cc->nodes[d].a].k != N_IDENT))
            cc_error(cc, cc->tok.line, cc->nodes[cc->nodes[d].a].k != N_IDENT ? "Missing initializer in destructuring declaration" :
                                                                               "Missing initializer in const declaration");
        inf_close(cc, it);
        push(cc->tmp, d);
        if (!is_p(cc, P_COMMA) || cc->err) break;
        lx(CCA);
    }
    { jlist tl_ = list_take(cc, mark); cc->nodes[n].a = tl_.off; cc->nodes[n].b = tl_.count; }
    return n;
}

static uint32_t p_block(CC) {
    uint32_t n = node(cc, N_BLOCK, cc->tok.line);
    expect_p(CCA, P_LBRACE, "'{'");
    uint32_t saved = cc->cur_scope;
    cc->cur_scope = scope_new(cc, SC_BLOCK);
    cc->nodes[n].c = cc->cur_scope;
    { uint32_t so, sn; p_statements(CCA, &so, &sn); cc->nodes[n].a = so; cc->nodes[n].b = sn; }
    expect_p(CCA, P_RBRACE, "'}'");
    cc->cur_scope = saved;
    return n;
}

/* the names a for-in's or a for-of's head declares (its scope sc's) are dead in the value it iterates, V8's ReferenceError:
   where a reference made there (from r0, n0 and s0 on: the first reference, node and scope of the value) has one of the
   names, a scope of its own is put around the value, with those names in it, never set. Its index (0: none needed) */
static uint32_t dead_names(js_cc *cc, uint32_t sc, size_t r0, size_t n0, size_t s0) {
    uint32_t from = cc->cur_scope, hit = 0;
    for (size_t r = r0; r < len(cc->refs) && !hit; r++) hit = scope_find(cc, sc, cc->refs[r].atom);
    for (size_t n = n0; n < len(cc->nodes) && !hit; n++) hit = cc->nodes[n].k == N_CALL && (cc->nodes[n].op & NF_EVAL) && cc->nodes[n].s == from;
    if (!hit) return 0;
    uint32_t dead = scope_new(cc, SC_BLOCK);
    for (size_t r = r0; r < len(cc->refs); r++) if (cc->refs[r].scope == from) cc->refs[r].scope = dead;
    for (size_t n = n0; n < len(cc->nodes); n++)
        if (cc->nodes[n].k == N_CALL && (cc->nodes[n].op & NF_EVAL) && cc->nodes[n].s == from) cc->nodes[n].s = dead;
    for (size_t s = s0; s < dead; s++) if (cc->scopes[s].parent == from) cc->scopes[s].parent = dead;
    for (uint32_t d = cc->scopes[sc].first; d; d = cc->decls[d].next) {
        uint32_t atom = cc->decls[d].atom;
        decl_new(cc, dead, atom, D_DEAD);
    }
    return dead;
}
/* whether the value reads one of them (or holds code that may): the scope is entered then */
static int dead_read(js_cc *cc, uint32_t dead) {
    if (!dead) return 0;
    if (cc->scopes[dead].has_env) return 1;
    for (uint32_t d = cc->scopes[dead].first; d; d = cc->decls[d].next) if (cc->decls[d].kind != D_DEAD) return 1;
    return 0;
}

/* a block's function declaration a plain function's, which Annex B lets sloppy code write twice */
static int block_fn_plain(js_cc *cc, uint32_t d) {
    uint32_t f = cc->decls[d].init;
    return cc->decls[d].kind == D_FUNC && !(f && (cc->fns[f - 1].flags & (JF_GENERATOR | JF_ASYNC)));
}

/* a function declaration, its function keyword read (and async before it: flags) */
static uint32_t p_func_decl(CC, uint32_t flags, uint32_t line, uint32_t start) {
    if (is_p(cc, P_STAR)) {
        lx(CCA);
        flags |= JF_GENERATOR;
    }
    if (cc->tok.type != T_NAME) {
        if (is_p(cc, P_LPAREN)) cc_error(cc, line, "Function statements require a function name");
        else unexpected(CCA);
        return node(cc, N_EMPTY, line);
    }
    if (name_refused(CCA, cc->tok, 0)) { unexpected(CCA); return node(cc, N_EMPTY, line); }
    if (strict_eval_name(CCA, cc->tok.str, 0, line)) return node(cc, N_EMPTY, line);
    uint32_t name = cc->tok.str;
    lx(CCA);
    int block = cc->scopes[cc->cur_scope].kind == SC_BLOCK;
    uint32_t had = block ? scope_find(cc, cc->cur_scope, name) : 0;
    if (had && cc->decls[had].scope == cc->cur_scope && (flags || !block_fn_plain(cc, had))) { redeclared(CCA, name, line); return node(cc, N_EMPTY, line); }
    uint32_t d = declare(CCA, name, D_FUNC, line);
    uint32_t f = p_function(CCA, name, flags, 1, line, start);
    cc->decls[d].init = cc->nodes[f].a + 1;
    uint32_t n = node(cc, N_FUNCDECL, line);
    cc->nodes[n].a = cc->nodes[f].a;
    cc->nodes[n].b = d;
    cc->nodes[n].s = name;
    if (block && !flags && !cc_strict(cc)) push(cc->bfns, n);
    return n;
}

/* sloppy code's functions in blocks are vars of the function around too, set where their declarations stand (Annex
   B.3.3, as V8's HoistSloppyBlockFunctions has it), once every name of the source is known: not one with a
   parameter's name, nor where a let, a const, a class or a pattern of a catch's stands between; another such
   function (unless it is round the direct eval whose code this is), or a catch's simple parameter, is in no one's way */
static void block_fn_vars(js_cc *cc) {
    for (size_t i = 0; i < len(cc->bfns); i++) {
        uint32_t n = cc->bfns[i], atom = cc->nodes[n].s, s = cc->scopes[cc->decls[cc->nodes[n].b].scope].parent;
        uint32_t vs = var_scope(cc, s), v = 0;
        int clash = 0;
        for (;; s = cc->scopes[s].parent) {
            uint32_t x = scope_find(cc, s, atom);
            if (x && cc->decls[x].scope == s) {
                uint32_t k = cc->decls[x].kind;
                int theirs = cc->decls[x].fn == JS_SYNTH_FN;
                if (s == vs && !(theirs && k == D_SELF)) {
                    v = x;
                    clash = !(theirs && k == D_PARAM) &&
                            ((k != D_VAR && k != D_FUNC && k != D_EVALVAR && k != D_ARGS) || x < params_end(cc, s) || cc->decls[x].param);
                }
                else if (s != vs) clash = !(k == D_FUNC && !theirs && block_fn_plain(cc, x)) && !(k == D_LET && cc->scopes[s].catchp == 1) && k != D_CATCH;
            }
            if (clash || s == vs) break;
        }
        if (clash) continue;
        if (!v) { v = decl_new(cc, vs, atom, D_VAR); dk_set(cc, vs, atom, v); }
        cc->nodes[n].c = v;
    }
}

/* ---- a module's import and export declarations (its top level alone) ---- */

/* a request: its specifier (a string) added once, its index */
static uint32_t mod_request(CC, uint32_t spec) {
    for (size_t i = 0; i < len(cc->mreqs); i++) if (js_str_eq(vm, cc->mreqs[i], spec)) return (uint32_t)i;
    push(cc->mreqs, spec);
    return (uint32_t)(len(cc->mreqs) - 1);
}

/* a specifier, then its import attributes (with { type: 'json' }), read and passed over */
static uint32_t p_specifier(CC) {
    if (cc->tok.type != T_STR) { unexpected(CCA); return 0; }
    uint32_t r = mod_request(CCA, cc->tok.str);
    lx(CCA);
    if ((is_kw(cc, K_WITH) || is_name(cc, K_ASSERT)) && !cc->tok.nl) {
        lx(CCA);
        expect_p(CCA, P_LBRACE, "'{' after with");
        while (!is_p(cc, P_RBRACE) && cc->tok.type != T_EOF && !cc->err) lx(CCA);
        expect_p(CCA, P_RBRACE, "'}'");
    }
    return r;
}
static uint32_t p_from(CC) {
    if (!is_name(cc, K_FROM)) { unexpected(CCA); return 0; }
    if (cc->tok.aux) { cc_error(cc, cc->tok.line, "'from' must not contain escaped characters"); return 0; }
    lx(CCA);
    return p_specifier(CCA);
}

/* whether string s holds no half of a surrogate pair by itself */
static int str_whole(js_vm *vm, uint32_t s) {
    js_str_flatten(vm, s);
    uint32_t n = vm->strs[s].len, off = vm->strs[s].off;
    for (uint32_t i = 0; i < n; i++) {
        uint16_t u = vm->units[off + i];
        if (u < 0xD800 || u > 0xDFFF) continue;
        if (u > 0xDBFF || i + 1 >= n || (vm->units[off + i + 1] & 0xFC00) != 0xDC00) return 0;
        i++;
    }
    return 1;
}

/* a ModuleExportName: any name (a keyword too) or a string's atom */
static uint32_t p_export_name(CC) {
    uint32_t a = 0;
    if (cc->tok.type == T_NAME) a = cc->tok.str;
    else if (cc->tok.type == T_STR) {
        a = js_atom(vm, cc->tok.str);
        if (!str_whole(vm, a)) { cc_error(cc, cc->tok.line, "Invalid module export name: contains unpaired surrogate"); return 0; }
    } else { unexpected(CCA); return 0; }
    lx(CCA);
    return a;
}

/* an import's local name: an immutable binding to the export (a namespace: a const its own) */
static void mod_import_binding(CC, uint32_t local, uint32_t name, uint32_t line) {
    jmimp e = { 0, name, 0 };
    if (!name) e.decl = declare(CCA, local, D_CONST, line);
    else {
        e.decl = declare(CCA, local, D_IMPORT, line);
        js_modbind b = { 0, 0 };
        cc->decls[e.decl].param = (uint32_t)len(vm->mod_binds);
        push(vm->mod_binds, b);
    }
    push(cc->mimps, e);
}

/* an import's local name t that strict code refuses, in V8's words: in its braces (spec) a reserved word is only that */
static int import_refused(CC, jtok t, int spec) {
    if (name_refused(CCA, t, 1)) {
        if (spec) cc_error(cc, t.line, "Unexpected reserved word");
        else unexpected_tok(CCA, t);
        return 1;
    }
    return strict_eval_name(CCA, t.str, 1, t.line);
}

static uint32_t p_import_decl(CC, uint32_t line) {
    lx(CCA);
    if (cc->tok.type == T_STR) { p_specifier(CCA); semi(CCA); return node(cc, N_EMPTY, line); }
    size_t mark = len(cc->mimps);
    int more = 1, comma = 0;
    if (cc->tok.type == T_NAME) {
        /* the default export's local name */
        uint32_t local = cc->tok.str;
        if (import_refused(CCA, cc->tok, 0)) return node(cc, N_EMPTY, line);
        lx(CCA);
        mod_import_binding(CCA, local, cc->kw[K_DEFAULT], line);
        if (is_p(cc, P_COMMA)) { lx(CCA); comma = 1; }
        else more = 0;
    }
    if (more && is_p(cc, P_STAR)) {
        lx(CCA);
        if (!is_name(cc, K_AS)) { unexpected(CCA); return node(cc, N_EMPTY, line); }
        if (cc->tok.aux) { cc_error(cc, line, "'as' must not contain escaped characters"); return node(cc, N_EMPTY, line); }
        lx(CCA);
        if (cc->tok.type != T_NAME) { unexpected(CCA); return node(cc, N_EMPTY, line); }
        uint32_t local = cc->tok.str;
        if (import_refused(CCA, cc->tok, 0)) return node(cc, N_EMPTY, line);
        lx(CCA);
        mod_import_binding(CCA, local, 0, line);
    } else if (more && is_p(cc, P_LBRACE)) {
        lx(CCA);
        while (!is_p(cc, P_RBRACE) && !cc->err) {
            int str = cc->tok.type == T_STR;
            jtok lt = cc->tok;
            uint32_t name = p_export_name(CCA), local = name;
            if (is_kw(cc, K_AS)) {
                lx(CCA);
                if (cc->tok.type != T_NAME) { unexpected(CCA); break; }
                local = cc->tok.str;
                lt = cc->tok;
                lx(CCA);
            } else if (str) { cc_error(cc, line, "Unexpected reserved word"); break; }
            if (cc->err || import_refused(CCA, lt, 1)) break;
            mod_import_binding(CCA, local, name, line);
            if (!is_p(cc, P_COMMA)) break;
            lx(CCA);
        }
        expect_p(CCA, P_RBRACE, "'}'");
    } else if (more) {
        /* V8 names the comma after a default's name, else what stands there */
        if (comma) cc_error(cc, line, "Unexpected token ','");
        else unexpected(CCA);
        return node(cc, N_EMPTY, line);
    }
    uint32_t req = p_from(CCA);
    for (size_t i = mark; i < len(cc->mimps); i++) cc->mimps[i].req = req;
    semi(CCA);
    return node(cc, N_EMPTY, line);
}

static void mod_export(js_cc *cc, uint32_t kind, uint32_t name, uint32_t local, uint32_t req, uint32_t import) {
    jmexp e = { kind, name, local, req, import };
    push(cc->mexps, e);
}

static uint32_t p_func_decl(CC, uint32_t flags, uint32_t line, uint32_t start);
static uint32_t p_export_decl(CC, uint32_t line, uint32_t start) {
    lx(CCA);
    if (is_p(cc, P_STAR)) {
        /* export * from, export * as name from */
        lx(CCA);
        uint32_t name = 0;
        if (is_kw(cc, K_AS)) { lx(CCA); name = p_export_name(CCA); }
        uint32_t req = p_from(CCA);
        if (name) mod_export(cc, JX_INDIRECT, name, 0, req, 0);
        else mod_export(cc, JX_STAR, 0, 0, req, 0);
        semi(CCA);
        return node(cc, N_EMPTY, line);
    }
    if (is_p(cc, P_LBRACE)) {
        /* export { a, b as c } [from], each a local name's (or, from a module, its export's) */
        lx(CCA);
        size_t mark = len(cc->mexps);
        int words = 0, strs = 0;      /* a local name that is a reserved word, or a string: a module's to import */
        while (!is_p(cc, P_RBRACE) && !cc->err) {
            if (cc->tok.type == T_STR) strs = 1;
            else if (name_refused(CCA, cc->tok, 1)) words = 1;
            uint32_t local = p_export_name(CCA), name = local;
            if (is_kw(cc, K_AS)) { lx(CCA); name = p_export_name(CCA); }
            mod_export(cc, JX_LOCAL, name, local, 0, 0);
            if (!is_p(cc, P_COMMA)) break;
            lx(CCA);
        }
        expect_p(CCA, P_RBRACE, "'}'");
        if (is_kw(cc, K_FROM)) {
            uint32_t req = p_from(CCA);
            for (size_t i = mark; i < len(cc->mexps); i++) {
                cc->mexps[i].kind = JX_INDIRECT;
                cc->mexps[i].req = req;
                cc->mexps[i].import = cc->mexps[i].local;
                cc->mexps[i].local = 0;
            }
        } else if (words) cc_error(cc, line, "Unexpected reserved word");
        else if (strs) cc_error(cc, line, "String literal module export names must be followed by a 'from' clause");
        semi(CCA);
        return node(cc, N_EMPTY, line);
    }
    if (is_kw(cc, K_DEFAULT)) {
        lx(CCA);
        uint32_t fstart = cc->tok.start;
        int is_fn = is_kw(cc, K_FUNCTION), is_async = 0;
        if (is_name(cc, K_ASYNC)) {
            jtok t0 = cc->tok, p0 = cc->prev;
            uint32_t pos0 = cc->pos, line0 = cc->line;
            lx(CCA);
            if (!cc->tok.nl && is_kw(cc, K_FUNCTION)) { is_fn = 1; is_async = 1; }
            if (is_async && t0.aux) { cc_error(cc, line, KW_ESC); return node(cc, N_EMPTY, line); }
            cc->tok = t0; cc->prev = p0; cc->pos = pos0; cc->line = line0;
        }
        if (is_fn || is_kw(cc, K_CLASS)) {
            /* a function or a class: named, a declaration exported as default; nameless,
               the default binding's (a function hoisted, named default) */
            jtok t0 = cc->tok, p0 = cc->prev;
            uint32_t pos0 = cc->pos, line0 = cc->line;
            uint32_t fl = 0;
            if (is_async) { lx(CCA); fl = JF_ASYNC; }
            lx(CCA);
            if (is_fn && is_p(cc, P_STAR)) { lx(CCA); fl |= JF_GENERATOR; }
            int named = cc->tok.type == T_NAME && !is_kw(cc, K_EXTENDS);
            if (named) {
                cc->tok = t0; cc->prev = p0; cc->pos = pos0; cc->line = line0;
                size_t mark = len(cc->export_names);
                cc->exporting = 1;
                uint32_t n = p_stmt(CCA);
                cc->exporting = 0;
                if (len(cc->export_names) > mark) mod_export(cc, JX_LOCAL, cc->kw[K_DEFAULT], cc->export_names[mark], 0, 0);
                resize(cc->export_names, mark);
                return n;
            }
            if (is_fn) {
                if (scope_find(cc, 0, cc->default_atom)) { cc_error(cc, line, "Duplicate export of 'default'"); return node(cc, N_EMPTY, line); }
                uint32_t d = declare(CCA, cc->default_atom, D_FUNC, line);
                uint32_t f = p_function(CCA, cc->kw[K_DEFAULT], fl, 1, line, fstart);
                cc->decls[d].init = cc->nodes[f].a + 1;
                mod_export(cc, JX_LOCAL, cc->kw[K_DEFAULT], cc->default_atom, 0, 0);
                return node(cc, N_EMPTY, line);
            }
            cc->tok = t0; cc->prev = p0; cc->pos = pos0; cc->line = line0;
        }
        /* an expression (a nameless class's too): the default binding set where it stands */
        uint32_t n = node(cc, N_EXPORT_DEFAULT, line);
        if (scope_find(cc, 0, cc->default_atom)) { cc_error(cc, line, "Duplicate export of 'default'"); return n; }
        cc->nodes[n].b = declare(CCA, cc->default_atom, D_CONST, line);
        int cls = is_kw(cc, K_CLASS);
        cc->nodes[n].a = cls ? p_class(CCA, 0) : p_assign(CCA, 0);
        if (!cls) semi(CCA);
        mod_export(cc, JX_LOCAL, cc->kw[K_DEFAULT], cc->default_atom, 0, 0);
        return n;
    }
    /* a declaration: each name it declares exported as itself */
    if (is_name(cc, K_ASYNC)) {
        /* async and no function after it on its line: V8 has read async, and names it */
        jtok t0 = cc->tok, p0 = cc->prev;
        uint32_t pos0 = cc->pos, line0 = cc->line;
        lx(CCA);
        if (cc->tok.nl || !is_kw(cc, K_FUNCTION)) { cc_error(cc, line, "Unexpected token 'async'"); return node(cc, N_EMPTY, line); }
        if (t0.aux) { cc_error(cc, line, KW_ESC); return node(cc, N_EMPTY, line); }
        cc->tok = t0; cc->prev = p0; cc->pos = pos0; cc->line = line0;
    }
    if (!is_decl_start(CCA) && !is_kw(cc, K_FUNCTION) && !is_kw(cc, K_ASYNC) && !is_kw(cc, K_CLASS)) {
        /* V8 names the export (its parser's current token), not what follows it */
        cc_error(cc, line, "Unexpected token 'export'");
        return node(cc, N_EMPTY, line);
    }
    (void)start;
    size_t mark = len(cc->export_names);
    cc->exporting = 1;
    uint32_t n = p_stmt(CCA);
    cc->exporting = 0;
    for (size_t i = mark; i < len(cc->export_names); i++) mod_export(cc, JX_LOCAL, cc->export_names[i], cc->export_names[i], 0, 0);
    resize(cc->export_names, mark);
    return n;
}

/* a reserved word (never a binding's name, even in sloppy code) */
static int kw_reserved(js_cc *cc, uint32_t atom) {
    if (!kw_maybe(cc, atom)) return 0;
    for (uint32_t i = 0; i < sizeof js_kw_reserved; i++) if (atom == cc->kw[js_kw_reserved[i]]) return 1;
    return 0;
}

/* let at a statement's start (or a for's head) begins a lexical declaration where a binding follows it: [, {, a name
   that is no reserved word (in strict code none it reserves), as V8's IsNextLetKeyword reads it. Else it is the name
   let (let = 1, let.x, let(), for (let in o)), which strict code refuses */
static int let_decl(CC) {
    int strict = cc_strict(cc);
    jtok t0 = cc->tok, p0 = cc->prev;
    uint32_t pos0 = cc->pos, line0 = cc->line;
    lx(CCA);
    int d = is_p(cc, P_LBRACK) || is_p(cc, P_LBRACE);
    if (!d && cc->tok.type == T_NAME && !kw_reserved(cc, cc->tok.str)) d = !strict || !kw_future_strict(cc, cc->tok.str);
    cc->tok = t0; cc->prev = p0; cc->pos = pos0; cc->line = line0;
    return d;
}

static int is_decl_start(CC) {
    return is_kw(cc, K_VAR) || is_kw(cc, K_CONST) || (is_kw(cc, K_LET) && let_decl(CCA));
}

/* a label and its statement, the current token its name (0: none there. None of a refused word: the statement then reads
   it, and V8's words follow) */
static uint32_t p_label(CC, uint32_t ss, uint32_t line) {
    jtok t0 = cc->tok, p0 = cc->prev;
    uint32_t pos0 = cc->pos, line0 = cc->line, a = t0.str;
    lx(CCA);
    /* (async written with an escape before a function's declaration: V8's early error too) */
    if (t0.aux && a == cc->kw[K_ASYNC] && !cc->tok.nl && is_kw(cc, K_FUNCTION)) { cc_error(cc, line, KW_ESC); return node(cc, N_EMPTY, line); }
    if (!is_p(cc, P_COLON) || name_refused(CCA, t0, 0)) {
        cc->tok = t0; cc->prev = p0; cc->pos = pos0; cc->line = line0;
        return 0;
    }
    if (args_refused(CCA, a, line)) return node(cc, N_EMPTY, line);
    for (size_t q = 0; q + 1 < len(cc->plabels); q += 2)
        if (cc->plabels[q] == a && cc->plabels[q + 1] == cc->cur_fn) { priv_error(CCA, line, "Label '", a, "' has already been declared"); return node(cc, N_EMPTY, line); }
    lx(CCA);
    uint32_t n = node(cc, N_LABEL, line);
    cc->nodes[n].s = a;
    size_t lmark = len(cc->plabels);
    push(cc->plabels, a);
    push(cc->plabels, cc->cur_fn);
    cc->ssc = ss == SS_NONE || ss == SS_LABEL ? SS_LABEL : SS_LABEL_IN;
    uint32_t body = p_stmt(CCA);
    resize(cc->plabels, lmark);
    cc->nodes[n].a = body;
    return n;
}
static uint32_t p_stmt_in(CC) {
    uint32_t line = cc->tok.line, start = cc->tok.start;
    uint32_t ss = cc->ssc;
    cc->ssc = SS_NONE;
    if (cc->err) return node(cc, N_EMPTY, line);
    if (is_p(cc, P_LBRACE)) return p_block(CCA);
    if (is_p(cc, P_SEMI)) { lx(CCA); return node(cc, N_EMPTY, line); }
    int let_name = 0;
    if (ss && cc->tok.type == T_NAME && !cc->tok.aux) {
        /* a statement's place (an if's branch, a loop's body, a label's): no lexical declaration, class or function
           declaration but sloppy code's function under an if or a label, as V8 refuses them */
        uint32_t a = cc->tok.str;
        if (a == cc->kw[K_CONST] || a == cc->kw[K_CLASS]) { unexpected(CCA); return node(cc, N_EMPTY, line); }
        jtok t0 = cc->tok, p0 = cc->prev;
        uint32_t pos0 = cc->pos, line0 = cc->line;
        if (a == cc->kw[K_LET]) {
            /* V8's ParseExpressionOrLabelledStatement: let [ a declaration; let { and let x on its line too */
            lx(CCA);
            int decl = is_p(cc, P_LBRACK) || ((is_p(cc, P_LBRACE) || (cc->tok.type == T_NAME && !kw_reserved(cc, cc->tok.str))) && !cc->tok.nl);
            cc->tok = t0; cc->prev = p0; cc->pos = pos0; cc->line = line0;
            if (decl) { cc_error(cc, line, "Lexical declaration cannot appear in a single-statement context"); return node(cc, N_EMPTY, line); }
            let_name = 1;
        }
        int afn = 0, gen = 0;
        if (a == cc->kw[K_ASYNC]) {
            lx(CCA);
            afn = !cc->tok.nl && is_kw(cc, K_FUNCTION);
            cc->tok = t0; cc->prev = p0; cc->pos = pos0; cc->line = line0;
        }
        if (a == cc->kw[K_FUNCTION]) {
            lx(CCA);
            gen = is_p(cc, P_STAR);
            cc->tok = t0; cc->prev = p0; cc->pos = pos0; cc->line = line0;
        }
        if (afn || a == cc->kw[K_FUNCTION]) {
            const char *m = 0;
            if (afn) m = "Async functions can only be declared at the top level or inside a block.";
            else if (gen) m = "Generators can only be declared at the top level or inside a block.";
            else if (cc_strict(cc)) m = "In strict mode code, functions can only be declared at top level or inside a block.";
            else if (ss == SS_LOOP || ss == SS_LABEL_IN)
                m = "In non-strict mode code, functions can only be declared at top level, inside a block, or as the body of an if statement.";
            if (m) { cc_error(cc, line, m); return node(cc, N_EMPTY, line); }
        }
    }
    if (cc->tok.type == T_NAME && !cc->tok.aux) {
        uint32_t a = cc->tok.str;
        if (a == cc->kw[K_VAR] || a == cc->kw[K_CONST] || (a == cc->kw[K_LET] && !let_name && let_decl(CCA))) {
            uint32_t kind = a == cc->kw[K_VAR] ? D_VAR : a == cc->kw[K_CONST] ? D_CONST : D_LET;
            uint32_t n = p_var(CCA, kind, 0, 1);
            semi(CCA);
            return n;
        }
        if (a == cc->kw[K_FUNCTION]) {
            lx(CCA);
            if (ss != SS_IF) return p_func_decl(CCA, 0, line, start);
            /* sloppy code's function as an if's branch: in a block of its own (Annex B.3.4) */
            uint32_t b = node(cc, N_BLOCK, line), saved = cc->cur_scope;
            cc->cur_scope = scope_new(cc, SC_BLOCK);
            cc->nodes[b].c = cc->cur_scope;
            size_t mark = len(cc->tmp);
            push(cc->tmp, p_func_decl(CCA, 0, line, start));
            { jlist tl_ = list_take(cc, mark); cc->nodes[b].a = tl_.off; cc->nodes[b].b = tl_.count; }
            cc->cur_scope = saved;
            return b;
        }
        if (a == cc->kw[K_ASYNC]) {
            jtok t0 = cc->tok, p0 = cc->prev;
            uint32_t pos0 = cc->pos, line0 = cc->line;
            lx(CCA);
            if (!cc->tok.nl && is_kw(cc, K_FUNCTION)) { lx(CCA); return p_func_decl(CCA, JF_ASYNC, line, start); }
            cc->tok = t0; cc->prev = p0; cc->pos = pos0; cc->line = line0;
        }
        if (a == cc->kw[K_CLASS]) return p_class(CCA, 1);
        if (a == cc->kw[K_IF]) {
            lx(CCA);
            uint32_t n = node(cc, N_IF, line);
            expect_p(CCA, P_LPAREN, "'(' after if");
            cc->nodes[n].a = p_expr(CCA, 0);
            expect_p(CCA, P_RPAREN, "')'");
            cc->ssc = SS_IF;
            cc->nodes[n].b = p_stmt(CCA);
            if (is_kw(cc, K_ELSE)) {
                lx(CCA);
                cc->ssc = SS_IF;
                uint32_t d = nest_same(cc);
                cc->nodes[n].c = p_stmt(CCA);
                cc->depth = d;
            }
            return n;
        }
        if (a == cc->kw[K_WHILE]) {
            lx(CCA);
            uint32_t n = node(cc, N_WHILE, line);
            expect_p(CCA, P_LPAREN, "'(' after while");
            cc->nodes[n].a = p_expr(CCA, 0);
            expect_p(CCA, P_RPAREN, "')'");
            cc->ssc = SS_LOOP;
            cc->nodes[n].b = p_stmt(CCA);
            return n;
        }
        if (a == cc->kw[K_DO]) {
            lx(CCA);
            uint32_t n = node(cc, N_DO, line);
            cc->ssc = SS_LOOP;
            cc->nodes[n].a = p_stmt(CCA);
            if (!is_kw(cc, K_WHILE)) unexpected(CCA);
            lx(CCA);
            expect_p(CCA, P_LPAREN, "'('");
            cc->nodes[n].b = p_expr(CCA, 0);
            expect_p(CCA, P_RPAREN, "')'");
            if (is_p(cc, P_SEMI)) lx(CCA);
            return n;
        }
        if (a == cc->kw[K_FOR]) {
            lx(CCA);
            int aw = 0;
            if (is_name(cc, K_AWAIT)) {
                if (in_async(cc) != 1) { cc_error(cc, line, "Unexpected reserved word"); return node(cc, N_EMPTY, line); }
                lx(CCA);
                aw = 1;
                if (cc->cur_fn == 0) cc->tla = 1;
            }
            expect_p(CCA, P_LPAREN, "'(' after for");
            uint32_t saved = cc->cur_scope;
            uint32_t sc = scope_new(cc, SC_BLOCK);
            cc->cur_scope = sc;
            uint32_t init = 0, ipos = cc->tok.start;
            int let_start = 0, async_start = 0;
            if (is_decl_start(CCA)) {
                uint32_t kind = is_kw(cc, K_VAR) ? D_VAR : is_kw(cc, K_CONST) ? D_CONST : D_LET;
                init = p_var(CCA, kind, 1, 0);
            } else if (!is_p(cc, P_SEMI)) { let_start = is_kw(cc, K_LET); async_start = is_kw(cc, K_ASYNC); init = p_expr(CCA, 1); }
            if (let_start && is_kw(cc, K_OF)) { cc_error(cc, line, "The left-hand side of a for-of loop may not start with 'let'."); return node(cc, N_EMPTY, line); }
            if (async_start && !aw && is_kw(cc, K_OF) && cc->nodes[init].k == N_IDENT && !paren_is(cc, init)) {
                cc_error(cc, line, "The left-hand side of a for-of loop may not be 'async'.");
                return node(cc, N_EMPTY, line);
            }
            if (init && cc->nodes[init].k == N_VAR && (is_kw(cc, K_OF) || is_kw(cc, K_IN))) {
                int of = is_kw(cc, K_OF);
                jnode vn = cc->nodes[init];
                if (vn.b != 1) {
                    cc_error(cc, line, of ? "Invalid left-hand side in for-of loop: Must have a single binding." :
                                            "Invalid left-hand side in for-in loop: Must have a single binding.");
                    return node(cc, N_EMPTY, line);
                }
                jnode dn = cc->nodes[cc->lists[vn.a]];
                if (dn.b && (of || vn.op != D_VAR || cc_strict(cc) || cc->nodes[dn.a].k != N_IDENT)) {
                    cc_error(cc, line, of ? "for-of loop variable declaration may not have an initializer." :
                                            "for-in loop variable declaration may not have an initializer.");
                    return node(cc, N_EMPTY, line);
                }
            }
            if (aw && !is_kw(cc, K_OF)) { unexpected(CCA); return node(cc, N_EMPTY, line); }
            if (is_kw(cc, K_OF) || is_kw(cc, K_IN)) {
                uint32_t n = node(cc, N_FORIN, line);
                /* 0 for-in, 1 for-of, 2 for await */
                cc->nodes[n].op = is_kw(cc, K_OF) ? (aw ? 2 : 1) : 0;
                lx(CCA);
                if (cc->nodes[init].k != N_VAR) {
                    /* a pattern, or a simple target (V8's words for any other) */
                    uint32_t ik = cc->nodes[init].k;
                    if ((ik == N_ARRAY || ik == N_OBJECT) && paren_is(cc, init)) cc_error(cc, line, "Invalid destructuring assignment target");
                    else if (ik == N_ARRAY || ik == N_OBJECT) init = to_pattern(CCA, init);
                    else if (!simple_target(cc, init) && !call_target(vm, cc, init)) cc_error(cc, line, "Invalid left-hand side in for-loop");
                    else if (ik == N_IDENT) strict_eval_name(CCA, cc->nodes[init].s, 0, line);
                }
                cc->nodes[n].a = init;
                /* the value iterated is read outside the loop's bindings; its source pos to d */
                cc->cur_scope = saved;
                cc->nodes[n].pos = tok_start(cc);
                size_t r0 = len(cc->refs), n0 = len(cc->nodes), s0 = len(cc->scopes);
                cc->nodes[n].b = cc->nodes[n].op ? p_assign(CCA, 0) : p_expr(CCA, 0);
                cc->nodes[n].d = cc->prev.end;
                if (!cc->err && cc->nodes[init].k == N_VAR && cc->nodes[init].op != D_VAR) {
                    uint32_t dead = dead_names(cc, sc, r0, n0, s0);
                    cc->scopes[sc].dead = dead;
                }
                cc->cur_scope = sc;
                expect_p(CCA, P_RPAREN, "')'");
                cc->ssc = SS_LOOP;
                cc->nodes[n].c = p_stmt(CCA);
                cc->nodes[n].s = sc;
                cc->cur_scope = saved;
                return n;
            }
            uint32_t n = node(cc, N_FOR, line);
            cc->nodes[n].a = init;
            cc->nodes[n].pos = ipos;              /* its initialization's first token: a statement's place in V8's errors */
            expect_p(CCA, P_SEMI, "';' in a for");
            if (!is_p(cc, P_SEMI)) cc->nodes[n].b = p_expr(CCA, 0);
            expect_p(CCA, P_SEMI, "';' in a for");
            if (!is_p(cc, P_RPAREN)) cc->nodes[n].c = p_expr(CCA, 0);
            expect_p(CCA, P_RPAREN, "')'");
            cc->ssc = SS_LOOP;
            cc->nodes[n].d = p_stmt(CCA);
            cc->nodes[n].s = sc;
            cc->cur_scope = saved;
            return n;
        }
        if (a == cc->kw[K_RETURN]) {
            /* in a function: a static block is none, a script's, a module's and an eval's code none (an event
               handler's attribute is a function's body) */
            if ((cc->fns[cc->cur_fn].flags & FN_BLOCK) || (cc->cur_fn == 0 && cc->mode != JS_CC_HANDLER))
                cc_error(cc, line, "Illegal return statement");
            lx(CCA);
            uint32_t n = node(cc, N_RETURN, line);
            if (!is_p(cc, P_SEMI) && !is_p(cc, P_RBRACE) && cc->tok.type != T_EOF && !cc->tok.nl) cc->nodes[n].a = p_expr(CCA, 0);
            semi(CCA);
            return n;
        }
        if (a == cc->kw[K_BREAK] || a == cc->kw[K_CONTINUE]) {
            lx(CCA);
            uint32_t n = node(cc, a == cc->kw[K_BREAK] ? N_BREAK : N_CONTINUE, line);
            if (cc->tok.type == T_NAME && !cc->tok.nl) {
                if (name_refused(CCA, cc->tok, 0)) { unexpected(CCA); return n; }
                cc->nodes[n].s = cc->tok.str;
                lx(CCA);
            }
            semi(CCA);
            return n;
        }
        if (a == cc->kw[K_THROW]) {
            lx(CCA);
            if (cc->tok.nl) cc_error(cc, line, "Illegal newline after throw");
            uint32_t n = node(cc, N_THROW, line);
            cc->nodes[n].a = p_expr(CCA, 0);
            semi(CCA);
            return n;
        }
        if (a == cc->kw[K_TRY]) {
            lx(CCA);
            uint32_t n = node(cc, N_TRY, line);
            cc->nodes[n].a = p_block(CCA);
            if (is_kw(cc, K_CATCH)) {
                lx(CCA);
                uint32_t saved = cc->cur_scope;
                uint32_t sc = scope_new(cc, SC_BLOCK);
                cc->cur_scope = sc;
                if (is_p(cc, P_LPAREN)) {
                    lx(CCA);
                    if (cc->tok.type == T_NAME) strict_eval_name(CCA, cc->tok.str, 0, line);      /* (arguments too, in V8's words) */
                    cc->nodes[n].b = p_binding(CCA, D_LET);
                    cc->scopes[sc].catchp = cc->nodes[cc->nodes[n].b].k == N_IDENT ? 1 : 2;
                    expect_p(CCA, P_RPAREN, "')'");
                }
                cc->nodes[n].c = p_block(CCA);
                cc->nodes[n].s = sc;
                cc->cur_scope = saved;
            }
            if (is_kw(cc, K_FINALLY)) { lx(CCA); cc->nodes[n].d = p_block(CCA); }
            if (!cc->nodes[n].c && !cc->nodes[n].d) cc_error(cc, line, "Missing catch or finally after try");
            return n;
        }
        if (a == cc->kw[K_SWITCH]) {
            lx(CCA);
            uint32_t n = node(cc, N_SWITCH, line);
            expect_p(CCA, P_LPAREN, "'(' after switch");
            cc->nodes[n].a = p_expr(CCA, 0);
            expect_p(CCA, P_RPAREN, "')'");
            expect_p(CCA, P_LBRACE, "'{'");
            uint32_t saved = cc->cur_scope;
            cc->cur_scope = scope_new(cc, SC_BLOCK);
            cc->nodes[n].s = cc->cur_scope;
            size_t mark = len(cc->tmp);
            int ndef = 0;
            while (!is_p(cc, P_RBRACE) && !cc->err) {
                uint32_t cs = node(cc, N_CASE, cc->tok.line);
                if (is_kw(cc, K_CASE)) { lx(CCA); cc->nodes[cs].a = p_expr(CCA, 0); }
                else if (is_kw(cc, K_DEFAULT)) {
                    if (ndef++) { cc_error(cc, cc->tok.line, "More than one default clause in switch statement"); break; }
                    lx(CCA);
                    cc->nodes[cs].d = 1;
                }
                else { unexpected(CCA); break; }
                expect_p(CCA, P_COLON, "':'");
                size_t m2 = len(cc->tmp);
                while (!is_kw(cc, K_CASE) && !is_kw(cc, K_DEFAULT) && !is_p(cc, P_RBRACE) && !cc->err) push(cc->tmp, p_stmt(CCA));
                { jlist tl_ = list_take(cc, m2); cc->nodes[cs].b = tl_.off; cc->nodes[cs].c = tl_.count; }
                push(cc->tmp, cs);
            }
            expect_p(CCA, P_RBRACE, "'}'");
            { jlist tl_ = list_take(cc, mark); cc->nodes[n].b = tl_.off; cc->nodes[n].c = tl_.count; }
            cc->cur_scope = saved;
            return n;
        }
        if (a == cc->kw[K_DEBUGGER]) { lx(CCA); semi(CCA); return node(cc, N_EMPTY, line); }
        if (a == cc->kw[K_WITH]) {
            if (cc->fns[cc->cur_fn].flags & JF_STRICT) { cc_error(cc, line, "Strict mode code may not include a with statement"); return node(cc, N_EMPTY, line); }
            lx(CCA);
            uint32_t n = node(cc, N_WITH, line);
            expect_p(CCA, P_LPAREN, "'(' after with");
            cc->nodes[n].a = p_expr(CCA, 0);
            expect_p(CCA, P_RPAREN, "')'");
            /* the body's scope holds the object's cell: every name in it looked for there first */
            uint32_t saved = cc->cur_scope;
            uint32_t sc = scope_new(cc, SC_BLOCK);
            cc->cur_scope = sc;
            dyn_decl(cc, sc, D_WITH, cc->with_atom);
            cc->ssc = SS_LOOP;
            cc->nodes[n].b = p_stmt(CCA);
            cc->nodes[n].s = sc;
            cc->cur_scope = saved;
            return n;
        }
        if (a == cc->kw[K_IMPORT] || a == cc->kw[K_EXPORT]) {
            /* import( and import. begin expressions; else a module's declarations, at its top level */
            int decl = a == cc->kw[K_EXPORT];
            if (!decl) {
                jtok t0 = cc->tok, p0 = cc->prev;
                uint32_t pos0 = cc->pos, line0 = cc->line;
                lx(CCA);
                decl = !is_p(cc, P_LPAREN) && !is_p(cc, P_DOT);
                cc->tok = t0; cc->prev = p0; cc->pos = pos0; cc->line = line0;
            }
            if (decl) {
                /* at a module's top level alone; elsewhere V8 names export, and reads import as an import
                   expression, which the token after it ends */
                int top = cc->mode == JS_CC_MODULE && cc->cur_fn == 0 && cc->cur_scope == 0 && ss == SS_NONE;
                if (!top && a == cc->kw[K_EXPORT]) { cc_error(cc, line, "Unexpected token 'export'"); return node(cc, N_EMPTY, line); }
                if (cc->mode != JS_CC_MODULE) { cc_error(cc, line, "Cannot use import statement outside a module"); return node(cc, N_EMPTY, line); }
                if (!top) { lx(CCA); unexpected(CCA); return node(cc, N_EMPTY, line); }
                return a == cc->kw[K_EXPORT] ? p_export_decl(CCA, line, start) : p_import_decl(CCA, line);
            }
        }
    }
    if (cc->tok.type == T_NAME) {
        uint32_t ln = p_label(CCA, ss, line);
        if (ln) return ln;
    }
    uint32_t n = node(cc, N_EXPR, line);
    cc->nodes[n].a = p_expr(CCA, 0);
    semi(CCA);
    return n;
}

/* ---- the scopes resolved ---- */

/* a function's arguments binding, made at its first use */
static uint32_t args_decl(js_cc *cc, uint32_t f) {
    if (cc->fns[f].args_decl) return cc->fns[f].args_decl;
    uint32_t sc = cc->fns[f].scope;
    jdecl d;
    memset(&d, 0, sizeof d);
    d.scope = sc;
    d.atom = cc->kw[K_ARGUMENTS];
    d.kind = D_ARGS;
    d.fn = f;
    push(cc->decls, d);
    uint32_t id = (uint32_t)(len(cc->decls) - 1);
    scope_append(cc, sc, id);
    cc->fns[f].args_decl = id;
    cc->fns[f].flags |= JF_ARGUMENTS;
    return id;
}

/* a sloppy function of plain parameters that uses arguments maps them (ECMA-262 10.4.4): each parameter kept in a cell
   of the function's environment, which its arguments object's element reads and writes (OP_ARGUMENTS_MAPPED) */
static int fn_maps_args(js_cc *cc, uint32_t f) {
    return cc->fns[f].args_decl && !(cc->fns[f].flags & (JF_STRICT | JF_ARROW | JF_NONSIMPLE | JF_HAS_REST));
}
static void map_arguments(js_cc *cc) {
    for (size_t d = 1; d < len(cc->decls); d++) {
        jdecl x = cc->decls[d];
        if (x.kind != D_PARAM || !x.param || x.fn == JS_SYNTH_FN || !fn_maps_args(cc, x.fn)) continue;
        cc->decls[d].captured = 1;
        cc->scopes[x.scope].has_env = 1;
    }
}

/* a reference ref made in the heritage of the class whose scope s is: that scope's declaration d hidden from it unless
   d is the class's inner name (its private names belong to the class's body) */
static int heritage_hides(js_cc *cc, uint32_t s, uint32_t ref, uint32_t d) {
    if (cc->scopes[s].kind != SC_BLOCK || s >= len(cc->scope_cls) || !cc->scope_cls[s]) return 0;
    jclass k = cc->classes[cc->scope_cls[s] - 1];
    return ref >= k.h_first && ref < k.h_end && d != k.inner;
}
/* the declaration found that a reference in the parameters of the function whose scope s is may see: the parameter, not the
   body's own of its name; no other name of the body's (0: looked for further out) */
static uint32_t params_see(js_cc *cc, uint32_t s, uint32_t found) {
    if (found < params_end(cc, s)) return found;
    jdecl x = cc->decls[found];
    if (x.kind == D_ARGS || x.kind == D_EV) return found;
    return (x.kind == D_VAR || x.kind == D_FUNC) && x.param ? x.param - 1 : 0;
}
/* a body's var arguments: the arguments object, or (one its parameters had made before) a var that begins as it */
static void args_var(js_cc *cc, uint32_t s, uint32_t found) {
    uint32_t f = cc->scopes[s].fn;
    if (cc->fns[f].flags & (JF_ARROW | FN_FIELDS | FN_STATIC | FN_BLOCK | JF_TOPLEVEL)) return;
    uint32_t a = cc->fns[f].args_decl;
    if (a) { if (a != found && !cc->decls[found].param) cc->decls[found].param = a + 1; return; }
    cc->decls[found].kind = D_ARGS;
    cc->fns[f].args_decl = found;
    cc->fns[f].flags |= JF_ARGUMENTS;
}
static void resolve(js_cc *cc) {
    /* each scope's class, the first whose scope it is */
    clear(cc->scope_cls);
    for (size_t s = 0; s < len(cc->scopes); s++) push(cc->scope_cls, 0);
    for (size_t i = len(cc->classes); i > 0; i--) {
        uint32_t s = cc->classes[i - 1].scope;
        cc->scope_cls[s] = (uint32_t)i;
    }
    for (size_t r = 1; r < len(cc->refs); r++) {
        jref ref = cc->refs[r];
        uint32_t s = ref.scope, found = 0;
        for (;;) {
            found = scope_find(cc, s, ref.atom);
            if (found && heritage_hides(cc, s, (uint32_t)r, found)) found = 0;
            if (found && params_end(cc, s) && r < cc->fns[cc->scopes[s].fn].pref) found = params_see(cc, s, found);
            if (found) {
                uint32_t k = cc->decls[found].kind;
                if (k == D_VAR && ref.atom == cc->kw[K_ARGUMENTS] && cc->scopes[s].kind == SC_FUNC && !cc->scopes[s].synth && found >= params_end(cc, s))
                    args_var(cc, s, found);
                else if (k == D_DEAD) cc->decls[found].kind = D_LET;
                /* a parameter read (or written) before its turn: checked wherever it is */
                else if ((k == D_PARAM || k == D_VAR) && r < cc->decls[found].slot && r != cc->decls[found].envslot) cc->decls[found].kind = D_TDZ;
                break;
            }
            if (cc->scopes[s].kind == SC_FUNC && ref.atom == cc->kw[K_ARGUMENTS]) {
                uint32_t f = cc->scopes[s].fn;
                if (!(cc->fns[f].flags & JF_ARROW)) { found = args_decl(cc, f); break; }
            }
            if (cc->scopes[s].kind == SC_SCRIPT || s == 0) break;
            s = cc->scopes[s].parent;
        }
        cc->refs[r].decl = found;
        if (!found) continue;
        uint32_t ds = cc->decls[found].scope;
        if (cc->scopes[ds].kind == SC_SCRIPT) continue;
        if (cc->decls[found].fn != ref.fn) {
            if (cc->decls[found].kind == D_SELF && !cc->decls[found].captured) {
                /* a function's own name, captured: kept in its body's environment */
                uint32_t f = cc->decls[found].fn;
                cc->decls[found].scope = cc->fns[f].scope;
            }
            cc->decls[found].captured = 1;
            cc->scopes[cc->decls[found].scope].has_env = 1;
        }
    }
    /* a direct eval's code sees every binding on its site's chain: each kept in an
       environment; the innermost function that is not an arrow's arguments made; the
       site's var scope, a sloppy function's, given its eval vars object's cell */
    for (size_t n = 1; n < len(cc->nodes); n++) {
        jnode e = cc->nodes[n];
        if (e.k != N_CALL || !(e.op & NF_EVAL)) continue;
        uint32_t vs = var_scope(cc, e.s), re = cc->nodes[e.a].k == N_IDENT ? cc->nodes[e.a].a : 0;
        if (cc->scopes[vs].kind == SC_FUNC && !cc->scopes[vs].synth && !cc->scopes[vs].dyn && !(cc->fns[cc->scopes[vs].fn].flags & JF_STRICT))
            dyn_decl(cc, vs, D_EV, cc->ev_atom);
        int args_done = 0;
        for (uint32_t s = e.s;; s = cc->scopes[s].parent) {
            if (cc->scopes[s].kind == SC_SCRIPT) break;
            if (!args_done && cc->scopes[s].kind == SC_FUNC && !cc->scopes[s].synth) {
                uint32_t f = cc->scopes[s].fn;
                if (!(cc->fns[f].flags & (JF_ARROW | FN_FIELDS))) {
                    uint32_t va = scope_find(cc, s, cc->kw[K_ARGUMENTS]);
                    if (va && cc->decls[va].kind == D_VAR && va >= params_end(cc, s)) args_var(cc, s, va);
                    args_decl(cc, f);
                    args_done = 1;
                }
            }
            for (uint32_t d = cc->scopes[s].first; d; d = cc->decls[d].next) {
                jdecl x = cc->decls[d];
                if (x.kind == D_EVALVAR || x.fn == JS_SYNTH_FN) continue;
                if (x.kind == D_SELF && !x.captured) cc->decls[d].scope = cc->fns[x.fn].scope;
                else if (x.kind == D_DEAD) cc->decls[d].kind = D_LET;
                else if ((x.kind == D_PARAM || x.kind == D_VAR) && re < x.slot) cc->decls[d].kind = D_TDZ;
                cc->decls[d].captured = 1;
                cc->scopes[cc->decls[d].scope].has_env = 1;
            }
            if (s == 0) break;
        }
    }
}

/* ---- the code ---- */

static void emit(js_vm *vm, uint32_t b) { push(vm->code, (uint8_t)b); }
static void emit16(js_vm *vm, uint32_t v) { emit(vm, v & 255); emit(vm, v >> 8 & 255); }
static void emit32(js_vm *vm, uint32_t v) { emit(vm, v & 255); emit(vm, v >> 8 & 255); emit(vm, v >> 16 & 255); emit(vm, v >> 24 & 255); }
static uint32_t here(js_vm *vm) { return (uint32_t)len(vm->code); }

/* ---- where V8's errors place each instruction (src/js/stack.c reads the tables) ----
   V8 gives its bytecodes places as it writes them: a statement's is always taken; an expression's, unless a
   statement's still waits for its instruction. An instruction that can throw, call or suspend puts the place then
   current in its function's table, when it is not the last one there: the distance from the last entry's instruction
   (plus one, a varint), then from its place (a zigzag varint). */
static void pos_num(js_vm *vm, uint32_t v) {
    while (v >= 128) { push(vm->pos, (uint8_t)(v | 128)); v >>= 7; }
    push(vm->pos, (uint8_t)v);
}
static void pos_put(js_vm *vm) {
    int32_t d = (int32_t)(vm->pos_cur - vm->pos_last);
    pos_num(vm, here(vm) - vm->pos_pc + 1);
    pos_num(vm, (uint32_t)d << 1 ^ (uint32_t)(d >> 31));
    vm->pos_pc = here(vm);
    vm->pos_last = vm->pos_cur;
}
static void pos_s(js_vm *vm, uint32_t p) { vm->pos_cur = p; vm->pos_stmt = 1; }
static void pos_e(js_vm *vm, uint32_t p) { if (!vm->pos_stmt) vm->pos_cur = p; }
/* an operator's place, its operands (which V8 loads first) one instruction with it; JS_NOPOS: V8 gives it none */
#define JS_NOPOS 0xFFFFFFFFu
static void pos_fused(js_vm *vm, uint32_t p) {
    vm->pos_stmt = 0;
    if (p != JS_NOPOS) vm->pos_cur = p;
}
/* the instructions that can do none of it */
static int op_quiet(uint32_t op) {
    switch (op) {
    case OP_UNDEF: case OP_NULL: case OP_TRUE: case OP_FALSE: case OP_HOLE: case OP_CONST: case OP_INT: case OP_STR:
    case OP_DUP: case OP_DUP2: case OP_POP: case OP_SWAP: case OP_ROT3: case OP_ROT4:
    case OP_GET_LOC: case OP_PUT_LOC: case OP_SET_LOC: case OP_GET_ENV: case OP_PUT_ENV: case OP_SET_ENV:
    case OP_JMP: case OP_JF: case OP_JT: case OP_JF_KEEP: case OP_JT_KEEP: case OP_JNN_KEEP: case OP_JNULLISH: case OP_JNULLISH2:
    case OP_JSEQ: case OP_JSNE: case OP_SEQ: case OP_SNE: case OP_TYPEOF: case OP_NOT: case OP_TRY: case OP_END_TRY:
    case OP_RETURN_LOC: case OP_CLOSURE: case OP_OBJECT: case OP_ARRAY: case OP_APPEND: case OP_APPEND_HOLE:
    case OP_THIS: case OP_NEW_TARGET: case OP_CALLEE: case OP_ARGUMENTS: case OP_ARGUMENTS_MAPPED: case OP_REST:
    case OP_DEF_PROP: case OP_DEF_GET: case OP_DEF_SET: case OP_ENTER_ENV: case OP_LEAVE_ENV: case OP_COPY_ENV:
    case OP_GEN_RESUME: case OP_RETURN_UNDEF: case OP_HOME: case OP_DEF_METHOD: case OP_NAME_FN: case OP_DEF_FIELD:
        return 1;
    }
    return 0;
}
static void emit_op(js_vm *vm, uint32_t op) {
    vm->pos_stmt = 0;
    if (vm->pos_cur != vm->pos_last && !op_quiet(op)) pos_put(vm);
    push(vm->code, (uint8_t)op);
}
static uint32_t rd32c(js_vm *vm, uint32_t at) {
    return (uint32_t)vm->code[at] | (uint32_t)vm->code[at + 1] << 8 | (uint32_t)vm->code[at + 2] << 16 | (uint32_t)vm->code[at + 3] << 24;
}
static void wr32c(js_vm *vm, uint32_t at, uint32_t v) {
    vm->code[at] = (uint8_t)(v & 255);
    vm->code[at + 1] = (uint8_t)(v >> 8 & 255);
    vm->code[at + 2] = (uint8_t)(v >> 16 & 255);
    vm->code[at + 3] = (uint8_t)(v >> 24 & 255);
}
static void patch_to(js_vm *vm, uint32_t at, uint32_t target) { wr32c(vm, at, (uint32_t)((int32_t)target - (int32_t)(at + 4))); }
static uint32_t jump_fwd(js_vm *vm, uint32_t op) { emit_op(vm, op); uint32_t at = here(vm); emit32(vm, 0); return at; }
static void jump_to(js_vm *vm, uint32_t op, uint32_t target) { emit_op(vm, op); uint32_t at = here(vm); emit32(vm, 0); patch_to(vm, at, target); }
/* a chain of jumps to a place not yet known: each operand holds the chain's next */
static uint32_t chain_add(js_vm *vm, uint32_t op, uint32_t head) { emit_op(vm, op); uint32_t at = here(vm); emit32(vm, head); return at; }
static void chain_end(js_vm *vm, uint32_t head, uint32_t target) {
    while (head) { uint32_t next = rd32c(vm, head); patch_to(vm, head, target); head = next; }
}
static uint32_t new_ic(js_vm *vm) { js_ic c = { 0, 0, 0, 0 }; push(vm->ics, c); return (uint32_t)(len(vm->ics) - 1); }
static void emit_atom_ic(js_vm *vm, uint32_t op, uint32_t atom) { emit_op(vm, op); emit32(vm, atom); emit32(vm, new_ic(vm)); }
static void emit_num(js_vm *vm, double d) {
    if (d >= -2147483648.0 && d <= 2147483647.0 && d == (double)(int32_t)d && !(d == 0 && signbit(d))) { emit_op(vm, OP_INT); emit32(vm, (uint32_t)(int32_t)d); return; }
    push(vm->consts, jv_num(d));
    emit_op(vm, OP_CONST);
    emit32(vm, (uint32_t)(len(vm->consts) - 1));
}
static uint32_t new_slot(js_cc *cc) { return cc->nslots++; }

/* the instruction about to be written an error site (src/js/js.h's js_site): its kind and
   how it names its expression, which is the source from pos to end (none when end is 0);
   whether the code's function is a generator or async, so that its text reads again as it
   was read */
static void site_at(js_vm *vm, js_cc *cc, uint32_t kind, uint32_t pos, uint32_t end) {
    uint32_t f = cc->fns[cc->gen_fn].flags;
    js_site s;
    s.pc = here(vm);
    s.start = end > pos ? cc->src_base + pos : 0;
    s.end = end > pos ? cc->src_base + end : 0;
    s.kind = kind | ((f & JF_GENERATOR) ? JSS_GENERATOR : 0) | ((f & JF_ASYNC) ? JSS_ASYNC : 0);
    push(vm->sites, s);
}

static void gen_expr(CC, uint32_t n);
static void gen_this(CC);
static void gen_stmt(CC, uint32_t n);
static void gen_pattern(CC, uint32_t p, int init);

static int is_lexical(uint32_t kind) { return kind == D_LET || kind == D_CONST || kind == D_CLASS || kind == D_TDZ || kind == D_CATCH; }
static int is_script_decl(js_cc *cc, uint32_t d) { return d && cc->scopes[cc->decls[d].scope].kind == SC_SCRIPT; }

/* the environments between a scope and a declaration's: how deep its cell is */
static uint32_t env_depth(js_cc *cc, uint32_t from, uint32_t to) {
    uint32_t depth = 0;
    for (uint32_t s = from; s != to; s = cc->scopes[s].parent) {
        if (cc->scopes[s].has_env) depth++;
        if (s == 0) break;
    }
    return depth;
}

/* the dynamic scopes a name's reference passes on its way to its declaration (or to the
   global scope): their cells' declarations, innermost first */
#define JS_DYN_MAX 16
static uint32_t dyn_path(js_cc *cc, uint32_t scope, uint32_t d, uint32_t *out) {
    uint32_t n = 0, ds = d ? cc->decls[d].scope : 0xFFFFFFFFu;
    /* (a function expression's own name, kept in its body's environment, is outside the body all the same) */
    int self = d && cc->decls[d].kind == D_SELF;
    for (uint32_t s = scope;; s = cc->scopes[s].parent) {
        if (s == ds && !self) break;
        if (cc->scopes[s].dyn && n < JS_DYN_MAX) out[n++] = cc->scopes[s].dyn;
        if (cc->scopes[s].kind == SC_SCRIPT || s == 0 || s == ds) break;
    }
    return n;
}

/* a name looked for in each dynamic scope before its static place: found, its value
   pushed (or, put, stored) and a jump past the static access; the jumps' chain */
static uint32_t gen_dyn(js_vm *vm, js_cc *cc, uint32_t op, uint32_t atom, uint32_t scope, const uint32_t *dyn, uint32_t nd, uint32_t flags) {
    uint32_t chain = 0;
    for (uint32_t i = 0; i < nd; i++) {
        jdecl y = cc->decls[dyn[i]];
        emit_op(vm, op);
        emit(vm, env_depth(cc, scope, y.scope));
        emit16(vm, y.envslot);
        emit32(vm, atom);
        emit(vm, flags | (y.kind == D_WITH ? 1u : 0u));
        uint32_t at = here(vm);
        emit32(vm, chain);
        chain = at;
    }
    return chain;
}

/* a name read: its declaration's place, from the scope the reference stands in */
static void gen_get_static(CC, uint32_t atom, uint32_t d, uint32_t scope);
static void gen_get_flags(CC, uint32_t atom, uint32_t d, uint32_t scope, uint32_t flags) {
    if (cc->ndyn) {
        if (d && cc->decls[d].kind == D_EVALVAR) d = 0;
        uint32_t dyn[JS_DYN_MAX], nd = dyn_path(cc, scope, d, dyn);
        if (nd) {
            uint32_t chain = gen_dyn(vm, cc, OP_DYN_GET, atom, scope, dyn, nd, flags);
            gen_get_static(CCA, atom, d, scope);
            chain_end(vm, chain, here(vm));
            return;
        }
    }
    gen_get_static(CCA, atom, d, scope);
}
static void gen_get(CC, uint32_t atom, uint32_t d, uint32_t scope) { gen_get_flags(CCA, atom, d, scope, 0); }

/* delete of a name (sloppy code's): a property of a with's object or an eval's var goes; a declared name stays; one no
   scope declares is the global object's */
static void gen_delete_name(CC, uint32_t atom, uint32_t d, uint32_t scope) {
    uint32_t chain = 0;
    if (cc->ndyn) {
        if (d && cc->decls[d].kind == D_EVALVAR) d = 0;
        uint32_t dyn[JS_DYN_MAX], nd = dyn_path(cc, scope, d, dyn);
        if (nd) chain = gen_dyn(vm, cc, OP_DYN_DEL, atom, scope, dyn, nd, 0);
    }
    if (d && !is_script_decl(cc, d)) emit_op(vm, OP_FALSE);
    else { emit_op(vm, OP_DEL_NAME); emit32(vm, atom); }
    if (chain) chain_end(vm, chain, here(vm));
}

/* a reference passes a with on its way: a call of it takes the with's object as its this */
static int passes_with(js_cc *cc, uint32_t n) {
    if (!cc->ndyn || cc->nodes[n].k != N_IDENT) return 0;
    uint32_t r = cc->nodes[n].a, d = cc->refs[r].decl;
    if (d && cc->decls[d].kind == D_EVALVAR) d = 0;
    uint32_t dyn[JS_DYN_MAX], nd = dyn_path(cc, cc->refs[r].scope, d, dyn);
    for (uint32_t i = 0; i < nd; i++) if (cc->decls[dyn[i]].kind == D_WITH) return 1;
    return 0;
}

/* what the code of a direct eval made at reference re sees declaration d of scope s as (D_UNSEEN: not at all): in a function's
   parameters not the body's names (a var of a parameter's refused, as V8 does); in its body its own, not the parameter
   of the name, and the parameters set by then */
#define D_UNSEEN 0xFFFFFFFFu
static uint32_t site_kind(js_cc *cc, uint32_t s, uint32_t d, uint32_t re) {
    uint32_t pe = params_end(cc, s), k = cc->decls[d].kind;
    if (!pe) return k;
    if (re < cc->fns[cc->scopes[s].fn].pref) {
        if (d >= pe && k != D_ARGS && k != D_EV) return D_UNSEEN;
        return k == D_PARAM || k == D_VAR ? D_TDZ : k;
    }
    if (d < pe && scope_find(cc, s, cc->decls[d].atom) != d) return D_UNSEEN;
    if (k == D_ARGS && cc->fns[cc->scopes[s].fn].args_decl == d) {
        uint32_t mine = scope_find(cc, s, cc->decls[d].atom);
        if (mine && mine != d) return D_UNSEEN;
    }
    return k == D_TDZ ? D_PARAM : k;
}
/* a direct eval's site (its call's name reference re): every binding on its chain (each kept in an environment), the
   caller's strictness, whether a function holds the site */
static uint32_t gen_eval_site(CC, uint32_t site, uint32_t re) {
    js_evalsite es;
    memset(&es, 0, sizeof es);
    es.first = (uint32_t)len(vm->eval_binds);
    if (cc->fns[cc->gen_fn].flags & JF_STRICT) es.flags |= JS_EVAL_STRICT;
    if (cc->scopes[var_scope(cc, site)].kind != SC_SCRIPT) es.flags |= JS_EVAL_INFN;
    es.flags |= site_rights(vm, cc, cc->gen_fn);
    for (uint32_t s = site;; s = cc->scopes[s].parent) {
        if (cc->scopes[s].kind == SC_SCRIPT) break;
        for (uint32_t d = cc->scopes[s].first; d; d = cc->decls[d].next) {
            jdecl x = cc->decls[d];
            if (!x.captured || x.kind == D_EVALVAR) continue;
            uint32_t kind = site_kind(cc, s, d, re);
            if (kind == D_UNSEEN) continue;
            if (kind == D_LET && cc->scopes[s].catchp == 1) kind = D_CATCH;
            /* (a page's: a parameter's eval has no var arguments) */
            if (kind == D_ARGS && vm->host && params_end(cc, s) && re < cc->fns[cc->scopes[s].fn].pref) kind = D_TDZ;
            js_evalbind b = { x.atom, kind, env_depth(cc, site, x.scope), x.envslot, 0, 0 };
            /* a private name's binding: its kind and its class's name with it */
            if (x.priv) {
                jpriv q = cc->privs[x.priv - 1];
                b.pkind = q.kind + 1;
                b.pcls = cc->classes[q.cls - 1].name;
            }
            push(vm->eval_binds, b);
            es.n++;
        }
        if (s == 0) break;
    }
    push(vm->eval_sites, es);
    return (uint32_t)(len(vm->eval_sites) - 1);
}
static void gen_get_static(CC, uint32_t atom, uint32_t d, uint32_t scope) {
    if (!d || is_script_decl(cc, d)) { emit_atom_ic(vm, OP_GET_GLOBAL, atom); return; }
    jdecl x = cc->decls[d];
    if (x.kind == D_IMPORT) { emit_op(vm, OP_GET_IMPORT); emit32(vm, x.param); emit32(vm, atom); return; }
    if (x.kind == D_SELF && !x.captured) { emit_op(vm, OP_CALLEE); return; }
    if (x.captured) {
        emit_op(vm, is_lexical(x.kind) ? OP_GET_ENV_CHK : OP_GET_ENV);
        emit(vm, env_depth(cc, scope, x.scope));
        emit16(vm, x.envslot);
        if (is_lexical(x.kind)) emit32(vm, atom);
        return;
    }
    if (is_lexical(x.kind)) { emit_op(vm, OP_GET_LOC_CHK); emit16(vm, x.slot); emit32(vm, atom); return; }
    emit_op(vm, OP_GET_LOC);
    emit16(vm, x.slot);
}

/* the value on top stored in a name: kept (keep) or taken; init: its declaration's
   own initialization, which a const and a let not yet set allow */
static void gen_put_static(CC, uint32_t atom, uint32_t d, uint32_t scope, int keep, int init);
static void gen_put(CC, uint32_t atom, uint32_t d, uint32_t scope, int keep, int init) {
    if (cc->ndyn) {
        if (d && cc->decls[d].kind == D_EVALVAR) d = 0;
        uint32_t dyn[JS_DYN_MAX], nd = dyn_path(cc, scope, d, dyn);
        if (nd) {
            uint32_t chain = gen_dyn(vm, cc, OP_DYN_PUT, atom, scope, dyn, nd, keep ? 4u : 0u);
            gen_put_static(CCA, atom, d, scope, keep, init);
            chain_end(vm, chain, here(vm));
            return;
        }
    }
    gen_put_static(CCA, atom, d, scope, keep, init);
}
static void gen_put_static(CC, uint32_t atom, uint32_t d, uint32_t scope, int keep, int init) {
    if (!d || is_script_decl(cc, d)) {
        if (d && init && is_lexical(cc->decls[d].kind)) {
            if (keep) emit_op(vm, OP_DUP);
            emit_op(vm, OP_INIT_LEX);
            emit32(vm, atom);
            return;
        }
        if (d && !init && cc->decls[d].kind == D_CONST) {
            /* a const's dead zone read first: a ReferenceError before its declaration, the TypeError after */
            gen_get_static(CCA, atom, d, scope);
            emit_op(vm, OP_POP);
            emit_op(vm, OP_THROW_CONST);
            emit32(vm, atom);
            return;
        }
        emit_atom_ic(vm, keep ? OP_SET_GLOBAL : OP_PUT_GLOBAL, atom);
        return;
    }
    jdecl x = cc->decls[d];
    if (x.kind == D_IMPORT) { emit_op(vm, OP_THROW_CONST); emit32(vm, atom); return; }
    if (!init && x.kind == D_CONST) {
        gen_get_static(CCA, atom, d, scope);
        emit_op(vm, OP_POP);
        emit_op(vm, OP_THROW_CONST);
        emit32(vm, atom);
        return;
    }
    if (x.kind == D_SELF) {
        /* a function expression's own name is immutable: strict code's assignment throws, sloppy code's does nothing */
        if (cc->fns[cc->gen_fn].flags & JF_STRICT) { emit_op(vm, OP_THROW_CONST); emit32(vm, atom); return; }
        if (!keep) emit_op(vm, OP_POP);
        return;
    }
    /* a let's or a class's assignment (not its declaration's) checks its dead zone */
    int chk = !init && is_lexical(x.kind);
    if (x.captured) {
        emit_op(vm, chk ? (keep ? OP_SET_ENV_CHK : OP_PUT_ENV_CHK) : (keep ? OP_SET_ENV : OP_PUT_ENV));
        emit(vm, env_depth(cc, scope, x.scope));
        emit16(vm, x.envslot);
        if (chk) emit32(vm, atom);
        return;
    }
    emit_op(vm, chk ? (keep ? OP_SET_LOC_CHK : OP_PUT_LOC_CHK) : (keep ? OP_SET_LOC : OP_PUT_LOC));
    emit16(vm, x.slot);
    if (chk) emit32(vm, atom);
}

static void gen_ident_get(CC, uint32_t n) {
    uint32_t r = cc->nodes[n].a;
    gen_get(CCA, cc->nodes[n].s, cc->refs[r].decl, cc->refs[r].scope);
}
static void gen_ident_put(CC, uint32_t n, int keep, int init) {
    uint32_t r = cc->nodes[n].a;
    gen_put(CCA, cc->nodes[n].s, cc->refs[r].decl, cc->refs[r].scope, keep, init);
}

/* a declaration's storage set at a scope's entry: a let's hole, a hoisted function (from: the scope the code stands in) */
static void gen_scope_decls(CC, uint32_t sc, uint32_t from) {
    for (uint32_t d = cc->scopes[sc].first; d; d = cc->decls[d].next) {
        jdecl x = cc->decls[d];
        if (x.fn != cc->gen_fn && cc->scopes[sc].kind != SC_SCRIPT) continue;
        if (is_lexical(x.kind) && x.kind != D_TDZ && !x.captured) { emit_op(vm, OP_HOLE); emit_op(vm, OP_PUT_LOC); emit16(vm, x.slot); }
        /* (a function of a parameter's name, in a simple list, takes its place) */
        if ((x.kind == D_FUNC || x.kind == D_PARAM) && x.init) {
            emit_op(vm, OP_CLOSURE);
            emit32(vm, cc->fns[x.init - 1].id);
            gen_put(CCA, x.atom, d, from, 0, 1);
        }
    }
}

static void ctx_push(js_cc *cc, uint32_t kind, uint32_t nd, uint32_t label) {
    jctx c;
    memset(&c, 0, sizeof c);
    c.kind = kind;
    c.node = nd;
    c.label = label;
    push(cc->ctx, c);
}

static void gen_block_enter(CC, uint32_t sc) {
    if (cc->scopes[sc].has_env) {
        emit_op(vm, OP_ENTER_ENV);
        emit16(vm, cc->scopes[sc].nenv);
        ctx_push(cc, CX_ENV, 0, 0);
    }
    gen_scope_decls(CCA, sc, sc);
}
static void gen_block_leave(CC, uint32_t sc) {
    if (cc->scopes[sc].has_env) {
        emit_op(vm, OP_LEAVE_ENV);
        pop(cc->ctx);
    }
}

/* a context of this kind below index i (a return's way out passes it) */
static int ctx_below(js_cc *cc, size_t i, uint32_t kind) {
    for (size_t j = 0; j < i; j++) if (cc->ctx[j].kind == kind) return 1;
    return 0;
}

/* an array pattern's iterator, kept in slot, closed (quiet: an exception's way out) */
static void gen_pat_close(js_vm *vm, uint32_t slot, uint32_t quiet) {
    emit_op(vm, OP_PAT_CLOSE);
    emit16(vm, slot);
    emit(vm, quiet);
}

/* the code that leaves the contexts above depth: environments left, try handlers
   dropped, finally blocks run, iterators popped and a for-of's closed. A return leaves
   only what what runs on its way out needs: an environment for a finally block below
   it, a for-in's iterator for a for-of's below (its RETURN drops the frame) */
static void unwind_to(CC, size_t depth, int for_return) {
    for (size_t i = len(cc->ctx); i > depth; i--) {
        jctx c = cc->ctx[i - 1];
        if (c.kind == CX_ENV && (!for_return || ctx_below(cc, i - 1, CX_FINALLY))) emit_op(vm, OP_LEAVE_ENV);
        else if (c.kind == CX_LOOP && c.label == 1 && (!for_return || ctx_below(cc, i - 1, CX_ITER))) emit_op(vm, OP_POP);
        else if (c.kind == CX_ITER) {
            emit_op(vm, OP_END_TRY);
            if (c.label) gen_aclose(vm, 0);
            else { emit_op(vm, OP_ITER_CLOSE); emit(vm, 0); }
        }
        else if (c.kind == CX_TRY) emit_op(vm, OP_END_TRY);
        else if (c.kind == CX_PAT) { emit_op(vm, OP_END_TRY); gen_pat_close(vm, c.label, 0); }
        else if (c.kind == CX_FINALLY) {
            emit_op(vm, OP_END_TRY);
            /* the finally block run here, the contexts above it put aside */
            vector<jctx> saved;
            for (size_t j = i - 1; j < len(cc->ctx); j++) push(saved, cc->ctx[j]);
            resize(cc->ctx, i - 1);
            gen_stmt(CCA, c.node);
            for (size_t j = 0; j < len(saved); j++) push(cc->ctx, at(saved, j));
        }
    }
}

/* a return here has a way out to run: a finally block, a for-of's iterator to close */
static int has_finally(js_cc *cc) {
    for (size_t i = 0; i < len(cc->ctx); i++) if (cc->ctx[i].kind == CX_FINALLY || cc->ctx[i].kind == CX_ITER || cc->ctx[i].kind == CX_PAT) return 1;
    return 0;
}

/* the loops' iterators on the stack here, above the frame's slots: a statement's
   stack, which a generator resumed to return is cut back to */
static uint32_t stack_iters(js_cc *cc) {
    uint32_t n = 0;
    for (size_t i = 0; i < len(cc->ctx); i++) if (cc->ctx[i].kind == CX_LOOP && cc->ctx[i].label) n++;
    return n;
}

/* the value on top awaited: the frame suspended until it settles, then its value (its
   rejection thrown here) */
static void gen_await(js_vm *vm) {
    emit_op(vm, OP_AWAIT);
    emit_op(vm, OP_GEN_RESUME);
    emit32(vm, 0);
    emit16(vm, 0);
}

/* a for await's (or an async yield*'s) iterator closed: its return called and the
   result awaited (a TypeError unless an object); quiet on an exception's way out,
   where what the closing throws or rejects with is lost */
static void gen_aclose(js_vm *vm, int quiet) {
    emit_op(vm, OP_ITER_ACLOSE);
    emit(vm, (uint32_t)quiet);
    uint32_t skip = here(vm);
    emit32(vm, 0);
    emit_op(vm, OP_AWAIT);
    if (quiet) { emit_op(vm, OP_POP); emit_op(vm, OP_POP); }
    else {
        emit_op(vm, OP_GEN_RESUME);
        emit32(vm, 0);
        emit16(vm, 0);
        emit_op(vm, OP_ITER_ACHECK);
    }
    patch_to(vm, skip, here(vm));
}

/* the function being generated is an async generator */
static int gen_is_async_gen(js_cc *cc) {
    uint32_t f = cc->fns[cc->gen_fn].flags;
    return (f & JF_ASYNC) && (f & JF_GENERATOR);
}

/* the value on top returned, at a statement's stack: the way out run first */
/* the return itself: a derived constructor's, whose value or this may be none V8 takes, placed at its closing brace;
   an async function's may run code (its value's then); any other's does nothing an error can name */
static void gen_return_op(CC) {
    uint32_t fl = cc->fns[cc->gen_fn].flags;
    if (fl & JF_DERIVED) pos_s(vm, cc->fns[cc->gen_fn].brace);
    if (fl & (JF_DERIVED | JF_ASYNC | JF_GENERATOR)) { emit_op(vm, OP_RETURN); return; }
    vm->pos_stmt = 0;
    emit(vm, OP_RETURN);
}
static void gen_return_top(CC) {
    if (has_finally(cc)) {
        uint32_t tmp = new_slot(cc);
        emit_op(vm, OP_PUT_LOC);
        emit16(vm, tmp);
        unwind_to(CCA, 0, 1);
        emit_op(vm, OP_GET_LOC);
        emit16(vm, tmp);
    }
    gen_return_op(CCA);
}

static void iter_open(js_cc *cc, uint32_t n, uint32_t kind, uint32_t start, uint32_t end);
static void iter_site(js_vm *vm, js_cc *cc, uint32_t kind, uint32_t n, int close);
/* an async generator's yield: its value awaited, then the first request answered;
   resumed by a request, its value (next), an exception at the yield (throw), or a
   return, whose value is awaited before the way out is run */
static void gen_ayield(CC, uint32_t a, uint32_t ypos) {
    if (a) gen_expr(CCA, a);
    else emit_op(vm, OP_UNDEF);
    pos_e(vm, ypos);
    gen_await(vm);
    emit_op(vm, OP_AYIELD);
    uint32_t r = jump_fwd(vm, OP_GEN_RESUME);
    emit16(vm, stack_iters(cc));
    uint32_t after = jump_fwd(vm, OP_JMP);
    patch_to(vm, r, here(vm));
    gen_await(vm);
    gen_return_top(CCA);
    patch_to(vm, after, here(vm));
}

/* an async generator's yield*: the inner async iterator (or a sync one seen as async)
   sent what each request brings, each result awaited and its value yielded as it is;
   a return's value awaited before it goes in; an inner without throw closed, then a
   TypeError; a return with no inner return to take it: its value awaited, the way out
   run; one the inner finished: its value as it is (V8's, one await fewer) */
static void gen_ayield_star(CC, uint32_t a, uint32_t ypos) {
    uint32_t nit = stack_iters(cc);
    iter_open(cc, a, JSS_INTERMEDIATE | JSS_AWAITED | (cc->follow < 4095 ? cc->follow : 4095) << JSS_FOLLOW, 0, 0);
    gen_expr(CCA, a);
    iter_site(vm, cc, JSS_YIELD_STAR, a, 1);
    emit_op(vm, OP_ITER_ASYNC);
    emit_op(vm, OP_UNDEF);
    emit_num(vm, 0);
    uint32_t loop = here(vm);
    emit_op(vm, OP_AYS_STEP);
    uint32_t at_noret = here(vm);
    emit32(vm, 0);
    uint32_t at_nothrow = here(vm);
    emit32(vm, 0);
    emit16(vm, nit);
    pos_e(vm, ypos);
    gen_await(vm);
    emit_op(vm, OP_AYS_RESULT);
    uint32_t at_done = here(vm);
    emit32(vm, 0);
    uint32_t at_ret = here(vm);
    emit32(vm, 0);
    emit16(vm, nit);
    emit_op(vm, OP_AYIELD);
    jump_to(vm, OP_AYS_UNWRAP, loop);
    emit_op(vm, OP_AWAIT);
    emit_op(vm, OP_AYS_RETMODE);
    jump_to(vm, OP_JMP, loop);
    patch_to(vm, at_nothrow, here(vm));
    gen_aclose(vm, 0);
    emit_op(vm, OP_AYS_NOTHROW);
    patch_to(vm, at_noret, here(vm));
    gen_await(vm);
    patch_to(vm, at_ret, here(vm));
    gen_return_top(CCA);
    patch_to(vm, at_done, here(vm));
}

static uint32_t binop_of(uint32_t p) {
    switch (p) {
    case P_PLUS: case P_ADD_ASSIGN: return OP_ADD;
    case P_MINUS: case P_SUB_ASSIGN: return OP_SUB;
    case P_STAR: case P_MUL_ASSIGN: return OP_MUL;
    case P_SLASH: case P_DIV_ASSIGN: return OP_DIV;
    case P_PERCENT: case P_MOD_ASSIGN: return OP_MOD;
    case P_POW: case P_POW_ASSIGN: return OP_POW;
    case P_SHL: case P_SHL_ASSIGN: return OP_SHL;
    case P_SAR: case P_SAR_ASSIGN: return OP_SAR;
    case P_SHR: case P_SHR_ASSIGN: return OP_SHR;
    case P_AMP: case P_BAND_ASSIGN: return OP_BAND;
    case P_PIPE: case P_BOR_ASSIGN: return OP_BOR;
    case P_CARET: case P_BXOR_ASSIGN: return OP_BXOR;
    case P_EQ: return OP_EQ;
    case P_NE: return OP_NE;
    case P_SEQ: return OP_SEQ;
    case P_SNE: return OP_SNE;
    case P_LT: return OP_LT;
    case P_GT: return OP_GT;
    case P_LE: return OP_LE;
    case P_GE: return OP_GE;
    case P_INSTANCEOF: return OP_INSTANCEOF;
    case P_IN: return OP_IN;
    default: return OP_NOP;
    }
}

/* a with's object, or a sloppy eval's names, between a name (its reference) and its declaration: it is looked for there first */
static int dyn_before(js_cc *cc, uint32_t r) {
    uint32_t dyn[JS_DYN_MAX];
    return cc->ndyn && dyn_path(cc, cc->refs[r].scope, cc->refs[r].decl, dyn);
}

/* a name that is a local's plain slot (read by GET_LOC, no check): the slot plus one, else 0 */
static uint32_t local_slot1(js_cc *cc, uint32_t n) {
    if (cc->nodes[n].k != N_IDENT) return 0;
    uint32_t d = cc->refs[cc->nodes[n].a].decl;
    if (!d || is_script_decl(cc, d)) return 0;
    jdecl x = cc->decls[d];
    if (x.captured || is_lexical(x.kind) || x.kind == D_SELF || dyn_before(cc, cc->nodes[n].a)) return 0;
    return x.slot + 1;
}
/* an integer literal's value (in *k): 1 if the node is one */
static int int_literal(js_cc *cc, uint32_t n, int32_t *k) {
    jnode r = cc->nodes[n];
    if (r.k != N_NUM || r.op != 0) return 0;
    if (!(r.num >= -2147483648.0 && r.num <= 2147483647.0 && r.num == (double)(int32_t)r.num) || (r.num == 0 && signbit(r.num))) return 0;
    *k = (int32_t)r.num;
    return 1;
}

/* the right operand and its operator: an integer literal folded into the operator
   (ADD_I SUB_I MUL_I MOD_I: one instruction, the number its operand) */
static void gen_rhs_op(CC, uint32_t op, uint32_t rhs, uint32_t opos) {
    int32_t k = 0;
    if ((op == OP_ADD || op == OP_SUB || op == OP_MUL || op == OP_MOD) && int_literal(cc, rhs, &k)) {
        pos_fused(vm, opos);
        emit_op(vm, op == OP_ADD ? OP_ADD_I : op == OP_SUB ? OP_SUB_I : op == OP_MUL ? OP_MUL_I : OP_MOD_I);
        emit32(vm, (uint32_t)k);
        return;
    }
    gen_expr(CCA, rhs);
    pos_fused(vm, opos);
    emit_op(vm, op);
}
/* a binary operator's operands and itself (its place opos): a local with an integer or another local
   one instruction */
static void gen_binary(CC, uint32_t op, uint32_t lhs, uint32_t rhs, uint32_t opos) {
    uint32_t l = local_slot1(cc, lhs);
    int32_t k = 0;
    if (l && (op == OP_ADD || op == OP_SUB || op == OP_MUL || op == OP_MOD) && int_literal(cc, rhs, &k)) {
        pos_fused(vm, opos);
        emit_op(vm, op == OP_ADD ? OP_ADD_LI : op == OP_SUB ? OP_SUB_LI : op == OP_MUL ? OP_MUL_LI : OP_MOD_LI);
        emit16(vm, l - 1);
        emit32(vm, (uint32_t)k);
        return;
    }
    uint32_t r = l ? local_slot1(cc, rhs) : 0;
    if (r && (op == OP_ADD || op == OP_SUB || op == OP_MUL)) {
        pos_fused(vm, opos);
        emit_op(vm, op == OP_ADD ? OP_ADD_LL : op == OP_SUB ? OP_SUB_LL : OP_MUL_LL);
        emit16(vm, l - 1);
        emit16(vm, r - 1);
        return;
    }
    gen_expr(CCA, lhs);
    gen_rhs_op(CCA, op, rhs, opos);
}

/* an anonymous function or class given the name it is bound to: its record's too, which
   is made before the code is */
static void name_fn(js_vm *vm, js_cc *cc, uint32_t value, uint32_t atom) {
    if (!value || !atom) return;
    uint32_t f;
    if (cc->nodes[value].k == N_FUNC) f = cc->nodes[value].a;
    else if (cc->nodes[value].k == N_CLASS && !cc->classes[cc->nodes[value].a].name) f = cc->classes[cc->nodes[value].a].ctor;
    else return;
    if (cc->fns[f].name) return;
    cc->fns[f].name = atom;
    vm->funcs[cc->fns[f].id].name = atom;
}

/* an assignment's (a default's) anonymous function takes its target's name: a name's, not one in parentheses */
static void name_to(js_vm *vm, js_cc *cc, uint32_t value, uint32_t target) {
    if (cc->nodes[target].k == N_IDENT && !paren_is(cc, target)) name_fn(vm, cc, value, cc->nodes[target].s);
}

/* the value on top, if undefined, replaced by the default, its target's */
static void gen_default(CC, uint32_t def, uint32_t target) {
    if (!def) return;
    name_to(vm, cc, def, target);
    emit_op(vm, OP_DUP);
    emit_op(vm, OP_UNDEF);
    emit_op(vm, OP_SEQ);
    uint32_t skip = jump_fwd(vm, OP_JF);
    emit_op(vm, OP_POP);
    gen_expr(CCA, def);
    patch_to(vm, skip, here(vm));
}

/* the arguments of a call, then the call: argc values or an array of them */
static int has_spread(js_cc *cc, uint32_t off, uint32_t n) {
    for (uint32_t i = 0; i < n; i++) if (cc->nodes[cc->lists[off + i]].k == N_SPREAD) return 1;
    return 0;
}
/* a computed key, converted where it is written */
static void gen_key(CC, uint32_t k) {
    gen_expr(CCA, k);
    if (cc->nodes[k].k != N_STR && cc->nodes[k].k != N_NUM) emit_op(vm, OP_TO_PROPKEY);
}
/* no error site for the instruction */
#define JSS_NONE 0xFFu
/* ---- how an iteration's errors name its value ----
   V8's call printer goes through the function's code for what stands at the error's place. An iterated value there is
   printed whole, in the iteration's words ("x is not iterable"), whatever within it threw; else a call or a new there
   is the error's, named by its callee; else the error names the value by itself. */

/* the iterated value n, its source from start to end, is about to be written (kind: JSS_AWAITED, JSS_INTERMEDIATE) */
static void iter_open(js_cc *cc, uint32_t n, uint32_t kind, uint32_t start, uint32_t end) {
    jiter r = { v8_pos(cc, n), start, end, kind };
    push(cc->iters, r);
}
/* the call or the new at place within expression n, in the printer's order, functions' bodies left out (0: none) */
static uint32_t call_in(js_cc *cc, uint32_t n, uint32_t place) {
    vector<uint32_t> todo;
    push(todo, n);
    for (uint32_t seen = 0; len(todo) && seen < 4096; seen++) {
        uint32_t x = todo[len(todo) - 1];
        pop(todo);
        jnode e = cc->nodes[x];
        int call = e.k == N_CALL || e.k == N_NEW;
        if (call && v8_pos(cc, x) == place) return x;
        /* what it holds, the first on top */
        int list = e.k == N_ARRAY || e.k == N_OBJECT || e.k == N_TEMPLATE;
        uint32_t off = list ? e.a : e.b, cnt = list ? e.b : call || e.k == N_SUPER_CALL ? e.c : 0;
        for (uint32_t i = cnt; i-- > 0;) push(todo, cc->lists[off + i]);
        if (list || e.k == N_SUPER_CALL) continue;
        if (e.k == N_COND) { push(todo, e.c); push(todo, e.b); }
        else if (e.k == N_BINARY || e.k == N_LOGICAL || e.k == N_SEQ || e.k == N_ASSIGN || e.k == N_PROP) push(todo, e.b);
        else if ((e.k == N_MEMBER || e.k == N_SUPER_MEMBER) && (e.op & NF_COMPUTED)) push(todo, e.b);
        else if (!call && e.k != N_MEMBER && e.k != N_UNARY && e.k != N_UPDATE && e.k != N_YIELD && e.k != N_AWAIT && e.k != N_CHAIN && e.k != N_SPREAD) continue;
        if (e.k != N_PROP && e.k != N_SUPER_MEMBER) push(todo, e.a);
    }
    return 0;
}
/* how V8 names value n when the code just written for it leaves off and its iteration fails there */
static jiter iter_named(js_vm *vm, js_cc *cc, uint32_t n) {
    uint32_t place = vm->pos_cur;
    for (size_t i = 0; i < len(cc->iters); i++) {
        jiter o = cc->iters[i];
        if (o.place != place) continue;
        o.kind |= JSS_ITERATED;
        return o;
    }
    jiter r = { place, 0, 0, JSS_PLAIN };
    uint32_t c = call_in(cc, n, place);
    if (c) { r.start = cc->nodes[c].pos; r.end = cc->nodes[c].d; r.kind = JSS_CALLED; }
    return r;
}
/* the error site of the instruction about to iterate value n, whose code (iter_open's when close) is written */
static void iter_site(js_vm *vm, js_cc *cc, uint32_t kind, uint32_t n, int close) {
    jiter r = iter_named(vm, cc, n);
    if (close) pop(cc->iters);
    site_at(vm, cc, kind | r.kind, r.start, r.end);
}
/* a call's or a new's site, its callee's source from start to end, its error at place: an iterated value's there */
static void site_put(js_vm *vm, js_cc *cc, uint32_t kind, uint32_t start, uint32_t end, uint32_t place) {
    for (size_t i = 0; i < len(cc->iters); i++) {
        jiter o = cc->iters[i];
        if (o.place != place) continue;
        site_at(vm, cc, kind | JSS_ITERATED | o.kind, o.start, o.end);
        return;
    }
    site_at(vm, cc, kind, start, end);
}

/* the values of a list into an array, its spreads iterated: an array literal's (skind
   JSS_ITER) or a call's arguments (JSS_SPREAD_CALL), each spread an error site. A spread's errors are placed at its
   operand, but a call's one spread that is its last argument at the call (cpos), which V8 iterates */
static void gen_list_array(CC, uint32_t off, uint32_t n, uint32_t skind, uint32_t cpos) {
    emit_op(vm, OP_ARRAY);
    emit32(vm, 0);
    int at_call = skind == JSS_SPREAD_CALL && !(n > 1 && has_spread(cc, off, n - 1));
    for (uint32_t i = 0; i < n; i++) {
        uint32_t e = cc->lists[off + i];
        if (cc->nodes[e].k == N_SPREAD) {
            jnode sp = cc->nodes[e];
            uint32_t opos = v8_pos(cc, sp.a);
            if (skind == JSS_ITER) iter_open(cc, sp.a, 0, sp.pos, sp.d);
            if (!at_call) pos_s(vm, opos);
            gen_expr(CCA, sp.a);
            pos_e(vm, at_call ? cpos : opos);
            if (at_call) site_at(vm, cc, JSS_SPREAD_CALL, sp.pos, sp.d);
            else iter_site(vm, cc, JSS_ITER, sp.a, skind == JSS_ITER);
            emit_op(vm, OP_SPREAD);
        } else if (cc->nodes[e].k == N_HOLE) emit_op(vm, OP_APPEND_HOLE);
        else { gen_expr(CCA, e); emit_op(vm, OP_APPEND); }
    }
}
/* a call's arguments, then the call (its place cpos), an error site of skind (JSS_NONE: none) naming the
   source from pos to end */
static void gen_args_call(CC, uint32_t off, uint32_t n, uint32_t op, uint32_t op_arr, uint32_t skind, uint32_t pos, uint32_t end, uint32_t cpos) {
    /* spread, or more than 64 values, or JS_HELD_MAX of them with the calls' around it: the arguments an array */
    uint32_t held = cc->held;
    if (has_spread(cc, off, n) || n > 64 || held + n > JS_HELD_MAX) {
        gen_list_array(CCA, off, n, JSS_SPREAD_CALL, cpos);
        if (skind != JSS_NONE) site_put(vm, cc, skind | (n > 1 && has_spread(cc, off, n - 1) ? JSS_APPLIED : 0), pos, end, cpos);
        pos_e(vm, cpos);
        emit_op(vm, op_arr);
        return;
    }
    for (uint32_t i = 0; i < n; i++) { cc->held = held + i; gen_expr(CCA, cc->lists[off + i]); }
    cc->held = held;
    if (skind != JSS_NONE) site_put(vm, cc, skind, pos, end, cpos);
    pos_e(vm, cpos);
    emit_op(vm, op);
    emit16(vm, n);
}

/* the private name a read of its hidden binding (ident node id) reaches: its record, or V8's early error */
/* (its index, plus one: 0 none) */
static uint32_t priv_of(CC, uint32_t id, uint32_t name, uint32_t line) {
    uint32_t d = cc->refs[cc->nodes[id].a].decl;
    if (d && cc->decls[d].priv) return cc->decls[d].priv;
    priv_error(CCA, line, "Private field '", name, "' must be declared in an enclosing class");
    return 0;
}
static void emit_priv(CC, uint32_t op, jpriv q) {
    emit_op(vm, op);
    emit(vm, q.kind);
    emit32(vm, q.name);
    emit32(vm, cc->classes[q.cls - 1].name);
}
/* a member's key (its expression, or a private name's symbol: its record's index, plus one), and the element read and
   write by it */
static uint32_t gen_mkey(CC, uint32_t n) {
    jnode m = cc->nodes[n];
    if (!(m.op & NF_PRIVATE)) { gen_expr(CCA, m.b); return 0; }
    uint32_t q = priv_of(CCA, m.b, m.s, m.line);
    if (q) gen_ident_get(CCA, m.b);
    return q;
}
static void emit_mget(CC, uint32_t n, uint32_t q, int keep_obj) {
    if (cc->nodes[n].op & NF_PRIVATE) { if (q) emit_priv(CCA, keep_obj ? OP_PRIV_GET2 : OP_PRIV_GET, cc->privs[q - 1]); }
    else emit_op(vm, keep_obj ? OP_GET_ELEM2 : OP_GET_ELEM);
}
/* a written member's place: the operator's, but a private method's or accessor's name's */
static uint32_t put_pos(js_cc *cc, uint32_t n, uint32_t q, uint32_t opos) {
    return q && !(cc->privs[q - 1].kind & PV_FIELD) ? (uint32_t)cc->nodes[n].num : opos;
}
static void emit_mput(CC, uint32_t n, uint32_t q) {
    if (cc->nodes[n].op & NF_PRIVATE) { if (q) emit_priv(CCA, OP_PRIV_PUT, cc->privs[q - 1]); }
    else emit_op(vm, OP_PUT_ELEM);
}

/* this: in a derived class's constructor, and an arrow's or an eval's in one, its read can throw */
static void gen_this(CC) {
    uint32_t fl = cc->fns[cc->gen_fn].flags;
    if (((fl & (JF_DERIVED | JF_ARROW)) || cc->mode == JS_CC_DIRECT) && vm->pos_cur != vm->pos_last) pos_put(vm);
    emit_op(vm, OP_THIS);
}
static void gen_member(CC, uint32_t n, int keep_obj) {
    jnode m = cc->nodes[n];
    gen_expr(CCA, m.a);
    if (m.op & NF_OPTIONAL) cc->chain = chain_add(vm, OP_JNULLISH, cc->chain);
    if (m.op & NF_COMPUTED) {
        if (m.op & NF_PRIVATE) pos_e(vm, m.pos);
        uint32_t q = gen_mkey(CCA, n);
        pos_e(vm, (uint32_t)m.num);
        emit_mget(CCA, n, q, keep_obj);
    }
    else { pos_e(vm, (uint32_t)m.num); emit_atom_ic(vm, keep_obj ? OP_GET_PROP2 : OP_GET_PROP, m.s); }
}
/* a plain call's callee: a global name's load takes no place of its own (V8's GLOBAL_CALL) */
static void gen_callee(CC, uint32_t n) {
    if (cc->nodes[n].k == N_IDENT) {
        uint32_t d = cc->refs[cc->nodes[n].a].decl;
        if (!d || is_script_decl(cc, d)) { gen_ident_get(CCA, n); return; }
    }
    gen_expr(CCA, n);
}

static void gen_call(CC, uint32_t n) {
    jnode c = cc->nodes[n];
    uint32_t callee = c.a, cpos = (uint32_t)c.num;
    uint32_t ck = cc->nodes[callee].k;
    if ((c.op & NF_EVAL) && !has_spread(cc, c.b, c.c) && c.c <= 64) {
        /* eval(...): a direct eval when the name holds eval itself, its site's scopes the code's */
        gen_callee(CCA, callee);
        for (uint32_t i = 0; i < c.c; i++) gen_expr(CCA, cc->lists[c.b + i]);
        site_put(vm, cc, JSS_CALL, c.pos, c.d, cpos);
        pos_e(vm, cpos);
        emit_op(vm, OP_CALL_EVAL);
        emit16(vm, c.c);
        emit32(vm, gen_eval_site(CCA, c.s, cc->nodes[c.a].k == N_IDENT ? cc->nodes[c.a].a : 0));
        return;
    }
    if (passes_with(cc, callee)) {
        /* a name a with's object may hold: the call's this that object when it does */
        emit_op(vm, OP_UNDEF);
        uint32_t r = cc->nodes[callee].a;
        gen_get_flags(CCA, cc->nodes[callee].s, cc->refs[r].decl, cc->refs[r].scope, 2);
        if (c.op & NF_OPTIONAL) cc->chain = chain_add(vm, OP_JNULLISH2, cc->chain);
        gen_args_call(CCA, c.b, c.c, OP_CALL, OP_CALL_ARR, JSS_CALL, c.pos, c.d, cpos);
        return;
    }
    if (ck == N_MEMBER) gen_member(CCA, callee, 1);
    else if (ck == N_CHAIN && cc->nodes[cc->nodes[callee].a].k == N_MEMBER) {
        /* (a?.b)(): its this the chain's object; the chain cut short, undefined called with undefined */
        uint32_t saved = cc->chain;
        cc->chain = 0;
        gen_member(CCA, cc->nodes[callee].a, 1);
        uint32_t whole = jump_fwd(vm, OP_JMP);
        chain_end(vm, cc->chain, here(vm));
        cc->chain = saved;
        emit_op(vm, OP_UNDEF);
        patch_to(vm, whole, here(vm));
    } else if (ck == N_SUPER_MEMBER) {
        gen_this(CCA);
        uint32_t spos = v8_pos(cc, callee);
        if (cc->nodes[callee].op & NF_COMPUTED) { gen_expr(CCA, cc->nodes[callee].b); pos_e(vm, spos); emit_op(vm, OP_GET_SUPER_ELEM); }
        else { pos_e(vm, spos); emit_op(vm, OP_GET_SUPER); emit32(vm, cc->nodes[callee].s); }
    } else if (!(c.op & NF_OPTIONAL) && !has_spread(cc, c.b, c.c) && c.c <= 64) {
        /* a plain call: no this pushed, the callee's own */
        gen_callee(CCA, callee);
        gen_args_call(CCA, c.b, c.c, OP_CALL0, OP_CALL_ARR, JSS_CALL, c.pos, c.d, cpos);
        return;
    } else {
        emit(vm, OP_UNDEF);                /* (this, which V8 writes no instruction for) */
        gen_callee(CCA, callee);
    }
    if (c.op & NF_OPTIONAL) cc->chain = chain_add(vm, OP_JNULLISH2, cc->chain);
    gen_args_call(CCA, c.b, c.c, OP_CALL, OP_CALL_ARR, JSS_CALL, c.pos, c.d, cpos);
}

/* a value under a computed key, key fn on top: a function or a class with no name of its own takes the key's, prefix 1
   a getter's ("get "), 2 a setter's */
static void gen_key_name(js_vm *vm, js_cc *cc, uint32_t value, uint32_t prefix) {
    if (!value) return;
    jnode v = cc->nodes[value];
    if (v.k == N_FUNC ? cc->fns[v.a].name != 0 : v.k != N_CLASS || cc->classes[v.a].name != 0) return;
    emit_op(vm, OP_NAME_FN);
    emit(vm, prefix);
}

static void gen_object(CC, uint32_t n) {
    uint32_t off = cc->nodes[n].a, cnt = cc->nodes[n].b;
    if (cnt && cc->nodes[cc->lists[off]].op == PK_SPREAD) emit(vm, OP_OBJECT);      /* (V8 clones a leading spread's) */
    else emit_op(vm, OP_OBJECT);
    int protos = 0, dynamic = 0;
    for (uint32_t i = 0; i < cnt; i++) {
        uint32_t p = cc->lists[off + i];
        jnode pr = cc->nodes[p];
        int computed = pr.d & NF_COMPUTED;
        if (computed) dynamic = 1;
        /* a value's place, taken before it: not a constant's (before the first computed key), nor a leading spread's */
        uint32_t vk = pr.b ? cc->nodes[pr.b].k : N_NONE;
        int placed = pr.op == PK_SPREAD ? i > 0 : dynamic || (vk != N_NUM && vk != N_STR);
        if (pr.op == PK_SPREAD) { if (placed) pos_e(vm, v8_pos(cc, pr.b)); gen_expr(CCA, pr.b); emit_op(vm, OP_COPY_PROPS); continue; }
        if (pr.op == PK_COVER) { cc_error(cc, pr.line, "Invalid shorthand property initializer"); return; }
        if (pr.op == PK_INIT && (pr.d & NF_PROTO)) {
            /* __proto__: v sets the prototype (its value no function's name), once a literal */
            if (++protos > 1) { cc_error(cc, pr.line, "Duplicate __proto__ fields are not allowed in object literals"); return; }
            if (placed) pos_e(vm, v8_pos(cc, pr.b));
            gen_expr(CCA, pr.b);
            emit_op(vm, OP_SET_PROTO_LIT);
            continue;
        }
        if (!computed) name_fn(vm, cc, pr.b, cc->nodes[pr.a].s);
        if (pr.op == PK_GET || pr.op == PK_SET) {
            if (computed) gen_key(CCA, pr.a);
            gen_expr(CCA, pr.b);
            if (computed) gen_key_name(vm, cc, pr.b, pr.op == PK_GET ? 1 : 2);
            emit_op(vm, computed ? (pr.op == PK_GET ? OP_DEF_GET_ELEM : OP_DEF_SET_ELEM) : (pr.op == PK_GET ? OP_DEF_GET : OP_DEF_SET));
            emit(vm, 0);                                /* an object literal's accessor: enumerable */
            if (!computed) emit32(vm, cc->nodes[pr.a].s);
            continue;
        }
        if (computed) gen_key(CCA, pr.a);
        if (placed) pos_e(vm, v8_pos(cc, pr.b));
        gen_expr(CCA, pr.b);
        if (computed) gen_key_name(vm, cc, pr.b, 0);
        if (vk == N_FUNC && (cc->fns[cc->nodes[pr.b].a].flags & JF_METHOD)) { emit_op(vm, OP_HOME); emit(vm, computed ? 2 : 1); }
        if (computed) emit_op(vm, OP_DEF_ELEM);
        else { emit_op(vm, OP_DEF_PROP); emit32(vm, cc->nodes[pr.a].s); }
    }
}

/* ClassDefinitionEvaluation: in the class's scope, the heritage, then each element in order (a method defined, a
   field's computed key read and kept), the inner binding of the name, the fields function, and last the static
   initializer, run with the class its this */
static void gen_class(CC, uint32_t ci) {
    jclass k = cc->classes[ci];
    gen_block_enter(CCA, k.scope);
    /* its private names, new ones each time the class is made */
    for (uint32_t pi = k.pfirst; pi; pi = cc->privs[pi - 1].pnext) {
        jpriv q = cc->privs[pi - 1];
        emit_op(vm, OP_PRIV_NEW);
        emit32(vm, q.name);
        gen_put(CCA, q.hidden, q.decl, k.scope, 0, 1);
    }
    if (k.extends) gen_expr(CCA, k.extends);
    else emit_op(vm, OP_HOLE);
    emit_op(vm, OP_CLASS);
    emit32(vm, cc->fns[k.ctor].id);
    emit32(vm, k.name);
    for (uint32_t i = 0; i < k.nmembers; i++) {
        uint32_t p = cc->lists[k.members + i];
        jnode pr = cc->nodes[p];
        int is_static = pr.d & NF_STATIC, computed = pr.d & NF_COMPUTED;
        if (pr.op == PK_BLOCK) continue;
        if (pr.op == PK_FIELD) {
            if (computed) {
                pos_s(vm, v8_pos(cc, pr.a));
                gen_expr(CCA, pr.a);
                emit_op(vm, OP_TO_PROPKEY);
                gen_ident_put(CCA, pr.c, 0, 1);
            }
            continue;
        }
        if (pr.d & NF_PRIVATE) {
            /* a private method's or accessor's function, its home the prototype (the class, a static one's), kept */
            jpriv q = cc->privs[pr.c - 1];
            if (is_static) emit_op(vm, OP_SWAP);
            gen_expr(CCA, pr.b);
            emit_op(vm, OP_HOME);
            emit(vm, 1);
            uint32_t d = pr.op == PK_GET ? q.get_decl : pr.op == PK_SET ? q.set_decl : q.fn_decl;
            gen_put(CCA, cc->decls[d].atom, d, k.scope, 0, 1);
            if (is_static) emit_op(vm, OP_SWAP);
            continue;
        }
        if (is_static) emit_op(vm, OP_SWAP);
        {
            if (computed) { pos_s(vm, v8_pos(cc, pr.a)); gen_key(CCA, pr.a); }
            gen_expr(CCA, pr.b);
            if (computed) gen_key_name(vm, cc, pr.b, pr.op == PK_GET ? 1 : pr.op == PK_SET ? 2 : 0);
            uint32_t op;
            if (pr.op == PK_GET) op = computed ? OP_DEF_GET_ELEM : OP_DEF_GET;
            else if (pr.op == PK_SET) op = computed ? OP_DEF_SET_ELEM : OP_DEF_SET;
            else op = computed ? OP_DEF_METHOD_ELEM : OP_DEF_METHOD;
            emit_op(vm, op);
            if (pr.op == PK_GET || pr.op == PK_SET) emit(vm, 1);   /* a class's accessor: not enumerable */
            if (!computed) emit32(vm, cc->nodes[pr.a].s);
        }
        if (is_static) emit_op(vm, OP_SWAP);
    }
    emit_op(vm, OP_POP);
    /* the static private methods and accessors added to the class */
    for (uint32_t pi = k.pfirst; pi; pi = cc->privs[pi - 1].pnext) {
        jpriv q = cc->privs[pi - 1];
        if (!(q.kind & PV_STATIC) || (q.kind & PV_FIELD)) continue;
        gen_get(CCA, q.hidden, q.decl, k.scope);
        if (q.kind & PV_METHOD) {
            gen_get(CCA, cc->decls[q.fn_decl].atom, q.fn_decl, k.scope);
            emit_priv(CCA, OP_PRIV_DEFINE, q);
        } else {
            if (q.get_decl) gen_get(CCA, cc->decls[q.get_decl].atom, q.get_decl, k.scope);
            else emit_op(vm, OP_UNDEF);
            if (q.set_decl) gen_get(CCA, cc->decls[q.set_decl].atom, q.set_decl, k.scope);
            else emit_op(vm, OP_UNDEF);
            emit_priv(CCA, OP_PRIV_ACCESSOR, q);
        }
    }
    if (k.inner) {
        emit_op(vm, OP_DUP);
        gen_put(CCA, k.name, k.inner, k.scope, 0, 1);
    }
    if (k.fields_fn) {
        emit_op(vm, OP_CLOSURE);
        emit32(vm, cc->fns[k.fields_fn].id);
        emit_op(vm, OP_SET_FIELDS);
    }
    if (k.static_fn) {
        emit_op(vm, OP_CLOSURE);
        emit32(vm, cc->fns[k.static_fn].id);
        emit_op(vm, OP_RUN_STATIC);
    }
    gen_block_leave(CCA, k.scope);
}

/* how V8 names the value of the pattern gen_pattern begins next, in its errors: okind for
   an object pattern (its JSS_ flags; JSS_NONE: no site, a nested one's error a plain
   property read's), akind for an array pattern, the value's source from pos to end */
static void pat_name(js_cc *cc, uint32_t okind, uint32_t akind, uint32_t pos, uint32_t end) {
    cc->pat.okind = okind;
    cc->pat.akind = akind;
    cc->pat.start = pos;
    cc->pat.end = end;
    cc->pat.key = cc->pat.kind = cc->pat.by = 0;
}
/* what the pattern beginning here was given, its nested patterns given nothing */
static jpname pat_take(js_cc *cc) {
    jpname r = cc->pat;
    pat_name(cc, JSS_NONE, JSS_PLAIN, 0, 0);
    return r;
}
/* the pattern t about to take a value, its initializer or default v (0: none), okind and the source from start to end how
   an object pattern names it; an array pattern's as an iterated value (iter_named) */
static void pat_init(CC, uint32_t t, uint32_t v, uint32_t okind, uint32_t start, uint32_t end) {
    pat_name(cc, okind, JSS_PLAIN, start, end);
    if (cc->nodes[t].k != N_PATTERN_ARR || !v) return;
    jiter r = iter_named(vm, cc, v);
    pat_name(cc, okind, r.kind, r.start, r.end);
}
/* the name V8 says for an element's key: a name, or a string as one, that is no array index */
static uint32_t pat_key(js_vm *vm, js_cc *cc, jnode el) {
    jnode k = cc->nodes[el.c];
    uint32_t s = k.k == N_STR ? k.s : k.k == N_TEMPLATE && k.op == 0 && k.b == 1 ? cc->nodes[cc->lists[k.a]].s : 0;
    if (!s || !vm->strs[s].len) return s;
    uint32_t a = js_atom(vm, s), ix;
    return js_atom_index(vm, a, &ix) ? 0 : a;
}
/* the pattern element el holds, its value (or its default) on top, given its names: the default's text; or, the value of
   a property of a pattern whose own value is named nm, that name, when the error stands at the element's target */
static void pat_nest(CC, jnode el, jpname nm) {
    uint32_t k = cc->nodes[el.a].k;
    pat_name(cc, JSS_NONE, JSS_PLAIN, 0, 0);
    if (k != N_PATTERN_OBJ && k != N_PATTERN_ARR) return;
    if (el.b) { pat_init(CCA, el.a, el.b, 0, el.pos, el.d); return; }
    if (nm.okind == JSS_NONE) return;
    if (k == N_PATTERN_ARR) {
        if (vm->pos_cur == v8_pos(cc, el.a)) pat_name(cc, JSS_NONE, JSS_NOSYM | nm.okind, nm.start, nm.end);
        return;
    }
    pat_name(cc, JSS_NONE, JSS_PLAIN, nm.start, nm.end);
    cc->pat.by = 1;
    cc->pat.kind = nm.okind;
    cc->pat.key = pat_key(vm, cc, el);
}
/* an element's value on top: its default, and the names of the pattern the element is (pat_nest) */
static void gen_el_value(CC, jnode el, jpname nm) {
    int it = el.b && cc->nodes[el.a].k == N_PATTERN_ARR;
    if (it) iter_open(cc, el.b, 0, el.pos, el.d);
    gen_default(CCA, el.b, el.a);
    pat_nest(CCA, el, nm);
    if (it) pop(cc->iters);
}
/* an object pattern's value, on top, checked for undefined and null: V8's error names it where the pattern, or a
   property it is the value of, stands at the error's place */
static void gen_pat_check(CC, jpname nm, int here_too) {
    if (here_too && (nm.okind != JSS_NONE || nm.by))
        site_at(vm, cc, JSS_DESTRUCT_OBJ | (nm.okind == JSS_NONE ? nm.kind : nm.okind), nm.start, nm.end);
    emit_op(vm, OP_PAT_CHECK);
    emit32(vm, nm.okind == JSS_NONE && here_too ? nm.key : 0);
}

/* a call where a target stands: made, then V8's ReferenceError (kind 0 an assignment's, 1 a prefix operator's, 2 a
   postfix one's, 3 a loop's) */
static void gen_call_target(CC, uint32_t t, uint32_t kind) {
    gen_expr(CCA, t);
    pos_e(vm, cc->nodes[t].pos);
    emit_op(vm, OP_THROW_LHS);
    emit(vm, kind);
}

/* a super member about to be used: V8 reads this first (a derived constructor's before its super() throws) */
static void gen_super_this(CC) {
    uint32_t fl = cc->fns[cc->gen_fn].flags;
    if ((fl & (JF_DERIVED | JF_ARROW)) || cc->mode == JS_CC_DIRECT) { gen_this(CCA); emit_op(vm, OP_POP); }
    vm->pos_stmt = 0;
}

static int is_member(js_cc *cc, uint32_t n) { return cc->nodes[n].k == N_MEMBER || cc->nodes[n].k == N_SUPER_MEMBER; }
/* a pattern's member target made ready before its value is read: its object and its key (super's: its key) pushed; a
   private name's record, as gen_mkey gives it. A name's or a nested pattern's: nothing */
static uint32_t gen_target(CC, uint32_t p) {
    jnode t = cc->nodes[p];
    if (t.k == N_SUPER_MEMBER) {
        gen_super_this(CCA);
        if (t.op & NF_COMPUTED) gen_expr(CCA, t.b);
        return 0;
    }
    if (t.k != N_MEMBER) return 0;
    gen_expr(CCA, t.a);
    if (t.op & NF_PRIVATE) pos_e(vm, t.pos);
    return (t.op & NF_COMPUTED) ? gen_mkey(CCA, p) : 0;
}
/* the value on top put in the target gen_target made ready */
static void gen_target_put(CC, uint32_t p, uint32_t q, int init) {
    jnode t = cc->nodes[p];
    if (t.k == N_SUPER_MEMBER) {
        if (t.op & NF_COMPUTED) emit_op(vm, OP_PUT_SUPER_ELEM);
        else { emit_op(vm, OP_PUT_SUPER); emit32(vm, t.s); }
    } else if (t.k == N_MEMBER) {
        if (t.op & NF_COMPUTED) { pos_e(vm, put_pos(cc, p, q, vm->pos_cur)); emit_mput(CCA, p, q); }
        else emit_atom_ic(vm, OP_PUT_PROP, t.s);
    } else { gen_pattern(CCA, p, init); return; }
    emit_op(vm, OP_POP);
}
/* a loop's value, on top, put in a member: the member made ready after it, V8's order */
static void gen_each_put(CC, uint32_t p) {
    jnode t = cc->nodes[p];
    uint32_t q = gen_target(CCA, p), n = (t.k == N_MEMBER) + ((t.op & NF_COMPUTED) != 0);
    if (n == 1) emit_op(vm, OP_SWAP);
    else if (n == 2) { emit_op(vm, OP_ROT3); emit_op(vm, OP_ROT3); }
    if (!cc->pat_of || vm->host) pos_e(vm, (uint32_t)t.num);
    gen_target_put(CCA, p, q, 0);
}

/* an object pattern's value again: from its slot (vs - 1), or the stack's top */
static void gen_pat_src(js_vm *vm, uint32_t vs) {
    if (!vs) { emit_op(vm, OP_DUP); return; }
    emit_op(vm, OP_GET_LOC);
    emit16(vm, vs - 1);
}
/* an object pattern's rest: what its value has but the keys read before it (the i-th element; the computed ones in their
   slots, cc->tmp from kmark), which the value is not asked for again: an object holds them for the copying to see */
static void gen_pat_rest(CC, jnode t, uint32_t i, uint32_t vs, size_t kmark, jpname nm) {
    gen_pat_src(vm, vs);
    if (!i && !vm->host) gen_pat_check(CCA, nm, nm.okind != JSS_NONE && vm->pos_cur == v8_pos(cc, cc->nodes[cc->lists[t.a]].a));
    emit_op(vm, OP_OBJECT);
    size_t ck = kmark;
    for (uint32_t j = 0; j < i; j++) {
        jnode prev = cc->nodes[cc->lists[t.a + j]];
        if (prev.op & NF_COMPUTED) {
            emit_op(vm, OP_GET_LOC);
            emit16(vm, at(cc->tmp, ck));
            ck++;
            emit_op(vm, OP_TRUE);
            emit_op(vm, OP_DEF_ELEM);
        } else {
            emit_op(vm, OP_TRUE);
            emit_op(vm, OP_DEF_PROP);
            emit32(vm, cc->nodes[prev.c].s);
        }
    }
    emit_op(vm, OP_SWAP);
    emit_op(vm, i ? OP_COPY_REST : OP_COPY_PROPS);
}
/* an object pattern, its value on top taken: each element's computed key, its target's place, the target made ready,
   the value read, its default, and the value put (V8's order) */
static void gen_pattern_obj(CC, uint32_t p, int init) {
    jnode t = cc->nodes[p];
    jpname nm = pat_take(cc);
    int has_rest = 0, member = 0;
    for (uint32_t i = 0; i < t.b; i++) {
        jnode el = cc->nodes[cc->lists[t.a + i]];
        if (el.op & NF_REST) has_rest = 1;
        if (is_member(cc, el.a)) member = 1;
    }
    /* undefined or null: V8's "Cannot destructure ..." at the first key's read, or, the first key computed, a rest or
       none, at a check of its own, placed at the pattern (before V8 13, a rest's once its target is ready: node's) */
    uint32_t op0 = t.b ? cc->nodes[cc->lists[t.a]].op : NF_COMPUTED;
    if ((op0 & NF_COMPUTED) || ((op0 & NF_REST) && vm->host)) {
        pos_e(vm, (uint32_t)t.num);
        gen_pat_check(CCA, nm, 1);
    }
    uint32_t vs = 0;
    if (member) { vs = new_slot(cc) + 1; emit_op(vm, OP_PUT_LOC); emit16(vm, vs - 1); }
    /* with a rest (or a member target), a computed key kept in a slot of its own (cc->tmp from kmark): the rest's copy
       passes over it as over the named keys (CopyDataProperties' excluded names) */
    size_t kmark = len(cc->tmp);
    for (uint32_t i = 0; i < t.b; i++) {
        jnode el = cc->nodes[cc->lists[t.a + i]];
        int computed = el.op & NF_COMPUTED, mt = is_member(cc, el.a);
        uint32_t ks = 0;
        pos_e(vm, v8_pos(cc, el.a));
        if (computed) {
            if (!mt) gen_pat_src(vm, vs);
            gen_key(CCA, el.c);
            if (has_rest || mt) {
                ks = new_slot(cc);
                emit_op(vm, mt ? OP_PUT_LOC : OP_SET_LOC);
                emit16(vm, ks);
                push(cc->tmp, ks);
            }
        }
        uint32_t q = gen_target(CCA, el.a);
        if (el.op & NF_REST) {
            gen_pat_rest(CCA, t, i, vs, kmark, nm);
            gen_target_put(CCA, el.a, q, init);
            continue;
        }
        if (computed) {
            if (mt) { gen_pat_src(vm, vs); emit_op(vm, OP_GET_LOC); emit16(vm, ks); }
            emit_op(vm, OP_GET_ELEM);
        } else {
            gen_pat_src(vm, vs);
            /* the value's name where the target stands at the read's place, as an object pattern with a default does */
            if (i == 0 && vm->pos_cur == v8_pos(cc, el.a)) {
                if (el.b && cc->nodes[el.a].k == N_PATTERN_OBJ) site_at(vm, cc, JSS_DESTRUCT_OBJ, el.pos, el.d);
                else if (!el.b && nm.okind != JSS_NONE) site_at(vm, cc, JSS_DESTRUCT_OBJ | nm.okind, nm.start, nm.end);
            }
            emit_atom_ic(vm, OP_GET_PROP, cc->nodes[el.c].s);
        }
        gen_el_value(CCA, el, nm);
        gen_target_put(CCA, el.a, q, init);
        pat_name(cc, JSS_NONE, JSS_PLAIN, 0, 0);
    }
    resize(cc->tmp, kmark);
    if (!vs) emit_op(vm, OP_POP);
}

/* whether an array pattern's element may throw, its value's iterator then closed: not a hole, a declaration's own name
   or a variable of the function's with no default but a constant */
static int pat_throws(js_cc *cc, uint32_t e, int init) {
    jnode el = cc->nodes[e];
    if (!el.a) return 0;
    uint32_t dk = el.b ? cc->nodes[el.b].k : N_NUM;
    if (dk != N_NUM && dk != N_STR && dk != N_FUNC) return 1;
    if (cc->nodes[el.a].k != N_IDENT || cc->ndyn) return 1;
    uint32_t d = cc->refs[cc->nodes[el.a].a].decl;
    if (!d) return 1;
    uint32_t k = cc->decls[d].kind;
    if (is_script_decl(cc, d)) return !(init && is_lexical(k));
    return !init && k != D_VAR && k != D_PARAM && k != D_FUNC;
}
/* an array pattern, its value on top taken: its iterator (an array itself) in a slot, each element's target made ready
   before its step (V8's order), and the iterator closed after the last, or when an element throws */
static void gen_pattern_arr(CC, uint32_t p, int init) {
    jnode t = cc->nodes[p];
    jpname nm = pat_take(cc);
    uint32_t slot = new_slot(cc), h = 0;
    int throws = 0;
    for (uint32_t i = 0; i < t.b; i++) if (pat_throws(cc, cc->lists[t.a + i], init)) throws = 1;
    site_at(vm, cc, JSS_DESTRUCT_ARR | nm.akind, nm.start, nm.end);
    emit_op(vm, OP_PAT_ITER);
    emit16(vm, slot);
    if (throws) { h = jump_fwd(vm, OP_TRY); ctx_push(cc, CX_PAT, 0, slot); }
    for (uint32_t i = 0; i < t.b; i++) {
        jnode el = cc->nodes[cc->lists[t.a + i]];
        int rest = el.op & NF_REST;
        uint32_t q = 0;
        if (el.a) {
            pos_e(vm, rest ? (uint32_t)el.num : v8_pos(cc, el.a));
            q = gen_target(CCA, el.a);
        }
        emit_op(vm, rest ? OP_PAT_REST : OP_PAT_NEXT);
        emit16(vm, slot);
        emit32(vm, i);
        if (!el.a) { emit_op(vm, OP_POP); continue; }
        jpname none = { JSS_NONE, JSS_PLAIN, 0, 0, 0, 0, 0 };
        gen_el_value(CCA, el, none);
        gen_target_put(CCA, el.a, q, init);
    }
    if (throws) { emit_op(vm, OP_END_TRY); pop(cc->ctx); }
    gen_pat_close(vm, slot, 0);
    if (!throws) return;
    uint32_t end = jump_fwd(vm, OP_JMP);
    patch_to(vm, h, here(vm));
    gen_pat_close(vm, slot, 1);
    emit_op(vm, OP_THROW);
    patch_to(vm, end, here(vm));
}

/* the target of an assignment or a declaration, the value on top taken; the naming its
   caller set (pat_name) its own, a nested pattern's the plain one */
static void gen_pattern(CC, uint32_t p, int init) {
    if (cc->err || !cc_room(vm, cc)) return;
    jnode t = cc->nodes[p];
    if (t.k == N_PELEM) {
        jpname nm = pat_take(cc);
        gen_default(CCA, t.b, t.a);
        cc->pat = nm;
        gen_pattern(CCA, t.a, init);
        return;
    }
    if (t.k == N_PATTERN_OBJ) { gen_pattern_obj(CCA, p, init); return; }
    if (t.k == N_PATTERN_ARR) { gen_pattern_arr(CCA, p, init); return; }
    pat_name(cc, JSS_NONE, JSS_PLAIN, 0, 0);
    if (t.k == N_IDENT) gen_ident_put(CCA, p, 0, init);
    else if (is_member(cc, p)) gen_each_put(CCA, p);
    else if (t.k == N_CALL) { gen_call_target(CCA, p, 3); emit_op(vm, OP_POP); emit_op(vm, OP_POP); }
    else cc_error(cc, t.line, "Invalid destructuring assignment target");
}

static void gen_assign(CC, uint32_t n) {
    jnode as = cc->nodes[n];
    uint32_t op = as.op, t = as.a, apos = (uint32_t)as.num;
    jnode tg = cc->nodes[t];
    if (tg.k == N_CALL) { gen_call_target(CCA, t, 0); return; }
    if (op == P_ASSIGN) {
        if (tg.k == N_PATTERN_OBJ || tg.k == N_PATTERN_ARR) {
            /* V8 names an object pattern's value by its text; an array pattern's is iterated at the operator */
            int it = tg.k == N_PATTERN_ARR;
            if (it) iter_open(cc, as.b, 0, as.pos, as.d);
            gen_expr(CCA, as.b);
            emit(vm, OP_DUP);
            pos_e(vm, apos);
            pat_init(CCA, t, as.b, 0, as.pos, as.d);
            if (it) pop(cc->iters);
            gen_pattern(CCA, t, 0);
            return;
        }
        if (tg.k == N_IDENT) { name_to(vm, cc, as.b, t); gen_expr(CCA, as.b); pos_e(vm, apos); gen_ident_put(CCA, t, 1, 0); return; }
        if (tg.k == N_SUPER_MEMBER) {
            gen_super_this(CCA);
            if (tg.op & NF_COMPUTED) { gen_expr(CCA, tg.b); gen_expr(CCA, as.b); pos_e(vm, apos); emit_op(vm, OP_PUT_SUPER_ELEM); }
            else { gen_expr(CCA, as.b); pos_e(vm, apos); emit_op(vm, OP_PUT_SUPER); emit32(vm, tg.s); }
            return;
        }
        gen_expr(CCA, tg.a);
        if (tg.op & NF_COMPUTED) {
            if (tg.op & NF_PRIVATE) pos_e(vm, tg.pos);
            uint32_t q = gen_mkey(CCA, t);
            gen_expr(CCA, as.b);
            pos_e(vm, put_pos(cc, t, q, apos));
            emit_mput(CCA, t, q);
        }
        else { gen_expr(CCA, as.b); pos_e(vm, apos); emit_atom_ic(vm, OP_PUT_PROP, tg.s); }
        return;
    }
    int logical = op == P_LAND_ASSIGN || op == P_LOR_ASSIGN || op == P_NULLISH_ASSIGN;
    uint32_t jop = op == P_LAND_ASSIGN ? OP_JF_KEEP : op == P_LOR_ASSIGN ? OP_JT_KEEP : OP_JNN_KEEP;
    if (tg.k == N_IDENT) {
        gen_ident_get(CCA, t);
        if (logical) {
            uint32_t end = jump_fwd(vm, jop);
            name_to(vm, cc, as.b, t);
            gen_expr(CCA, as.b);
            pos_e(vm, apos);
            gen_ident_put(CCA, t, 1, 0);
            patch_to(vm, end, here(vm));
            return;
        }
        gen_rhs_op(CCA, binop_of(op), as.b, JS_NOPOS);
        pos_e(vm, apos);
        gen_ident_put(CCA, t, 1, 0);
        return;
    }
    if (tg.k == N_SUPER_MEMBER) {
        /* super's: read from the home object's prototype, set there with this the receiver */
        int sc = tg.op & NF_COMPUTED;
        gen_super_this(CCA);
        if (sc) { gen_expr(CCA, tg.b); emit_op(vm, OP_DUP); emit_op(vm, OP_GET_SUPER_ELEM); }
        else { emit_op(vm, OP_GET_SUPER); emit32(vm, tg.s); }
        if (logical) {
            uint32_t keep = jump_fwd(vm, jop);
            gen_expr(CCA, as.b);
            pos_e(vm, apos);
            if (sc) emit_op(vm, OP_PUT_SUPER_ELEM);
            else { emit_op(vm, OP_PUT_SUPER); emit32(vm, tg.s); }
            uint32_t end = jump_fwd(vm, OP_JMP);
            patch_to(vm, keep, here(vm));
            if (sc) { emit_op(vm, OP_SWAP); emit_op(vm, OP_POP); }
            patch_to(vm, end, here(vm));
            return;
        }
        gen_rhs_op(CCA, binop_of(op), as.b, JS_NOPOS);
        pos_e(vm, apos);
        if (sc) emit_op(vm, OP_PUT_SUPER_ELEM);
        else { emit_op(vm, OP_PUT_SUPER); emit32(vm, tg.s); }
        return;
    }
    if (tg.k != N_MEMBER) { cc_error(cc, as.line, "Invalid left-hand side in assignment"); return; }
    int computed = tg.op & NF_COMPUTED;
    uint32_t q = 0;
    gen_expr(CCA, tg.a);
    if (tg.op & NF_PRIVATE) pos_e(vm, tg.pos);
    if (computed) { q = gen_mkey(CCA, t); emit_op(vm, OP_DUP2); pos_e(vm, put_pos(cc, t, q, vm->pos_cur)); emit_mget(CCA, t, q, 0); }
    else { emit_op(vm, OP_DUP); emit_atom_ic(vm, OP_GET_PROP, tg.s); }
    if (logical) {
        uint32_t keep = jump_fwd(vm, jop);
        gen_expr(CCA, as.b);
        pos_e(vm, apos);
        if (computed) emit_mput(CCA, t, q);
        else emit_atom_ic(vm, OP_PUT_PROP, tg.s);
        uint32_t end = jump_fwd(vm, OP_JMP);
        patch_to(vm, keep, here(vm));
        if (computed) { emit_op(vm, OP_ROT3); emit_op(vm, OP_POP); emit_op(vm, OP_POP); }
        else { emit_op(vm, OP_SWAP); emit_op(vm, OP_POP); }
        patch_to(vm, end, here(vm));
        return;
    }
    gen_rhs_op(CCA, binop_of(op), as.b, JS_NOPOS);
    pos_e(vm, put_pos(cc, t, q, apos));
    if (computed) emit_mput(CCA, t, q);
    else emit_atom_ic(vm, OP_PUT_PROP, tg.s);
}

static void gen_update(CC, uint32_t n, int force_prefix) {
    jnode u = cc->nodes[n];
    uint32_t t = u.a, step = u.op == P_INC ? OP_INC : OP_DEC, upos = (uint32_t)u.num;
    int prefix = (u.d & NF_PREFIX) || force_prefix;
    jnode tg = cc->nodes[t];
    if (tg.k == N_CALL) { gen_call_target(CCA, t, (u.d & NF_PREFIX) ? 1 : 2); return; }
    if (tg.k == N_IDENT) {
        gen_ident_get(CCA, t);
        if (prefix) { emit_op(vm, step); pos_e(vm, upos); gen_ident_put(CCA, t, 1, 0); return; }
        emit_op(vm, OP_TONUM);
        emit_op(vm, OP_DUP);
        emit_op(vm, step);
        pos_e(vm, upos);
        gen_ident_put(CCA, t, 0, 0);
        return;
    }
    if (tg.k == N_SUPER_MEMBER) {
        int sc = tg.op & NF_COMPUTED;
        gen_super_this(CCA);
        if (sc) { gen_expr(CCA, tg.b); emit_op(vm, OP_DUP); emit_op(vm, OP_GET_SUPER_ELEM); }
        else { emit_op(vm, OP_GET_SUPER); emit32(vm, tg.s); }
        if (!prefix) {
            /* the old value, a number, kept below */
            emit_op(vm, OP_TONUM);
            emit_op(vm, OP_DUP);
            if (sc) emit_op(vm, OP_ROT3);
        }
        emit_op(vm, step);
        pos_e(vm, upos);
        if (sc) emit_op(vm, OP_PUT_SUPER_ELEM);
        else { emit_op(vm, OP_PUT_SUPER); emit32(vm, tg.s); }
        if (!prefix) emit_op(vm, OP_POP);
        return;
    }
    if (tg.k != N_MEMBER) { cc_error(cc, u.line, (u.d & NF_PREFIX) ? "Invalid left-hand side expression in prefix operation" : "Invalid left-hand side expression in postfix operation"); return; }
    int computed = tg.op & NF_COMPUTED;
    uint32_t q = 0;
    gen_expr(CCA, tg.a);
    if (tg.op & NF_PRIVATE) pos_e(vm, tg.pos);
    if (computed) { q = gen_mkey(CCA, t); emit_op(vm, OP_DUP2); pos_e(vm, put_pos(cc, t, q, vm->pos_cur)); emit_mget(CCA, t, q, 0); }
    else { emit_op(vm, OP_DUP); emit_atom_ic(vm, OP_GET_PROP, tg.s); }
    if (prefix) {
        emit_op(vm, step);
        pos_e(vm, put_pos(cc, t, q, upos));
        if (computed) emit_mput(CCA, t, q);
        else emit_atom_ic(vm, OP_PUT_PROP, tg.s);
        return;
    }
    emit_op(vm, OP_TONUM);
    emit_op(vm, OP_DUP);
    emit_op(vm, computed ? OP_ROT4 : OP_ROT3);
    emit_op(vm, step);
    pos_e(vm, put_pos(cc, t, q, upos));
    if (computed) emit_mput(CCA, t, q);
    else emit_atom_ic(vm, OP_PUT_PROP, tg.s);
    emit_op(vm, OP_POP);
}

/* operators each on the left of the next ("a" + b + "c" + ..., a && b && ..., a, b, ...): however many there are (V8
   reads such a chain as one operation), the innermost written first, then each after its left operand's value, none
   within another */
static int is_spine(js_cc *cc, uint32_t n) {
    uint32_t k = cc->nodes[n].k;
    return k == N_LOGICAL || k == N_SEQ || (k == N_BINARY && cc->nodes[cc->nodes[n].a].k != N_PRIV_NAME);
}
static int spine_long(js_cc *cc, uint32_t n) {
    for (uint32_t i = 0; i < 64; i++) {
        if (!is_spine(cc, n)) return 0;
        n = cc->nodes[n].a;
    }
    return 1;
}
static void gen_spine(CC, uint32_t n) {
    vector<uint32_t> ops;
    while (is_spine(cc, n)) { push(ops, n); n = cc->nodes[n].a; }
    gen_expr(CCA, ops[len(ops) - 1]);
    for (size_t i = len(ops) - 1; i-- > 0 && !cc->err;) {
        jnode e = cc->nodes[ops[i]];
        if (e.k == N_BINARY) { gen_rhs_op(CCA, binop_of(e.op), e.b, e.pos); continue; }
        if (e.k == N_SEQ) { emit_op(vm, OP_POP); pos_s(vm, v8_pos(cc, e.b)); gen_expr(CCA, e.b); continue; }
        uint32_t end = jump_fwd(vm, e.op == P_AND ? OP_JF_KEEP : e.op == P_OR ? OP_JT_KEEP : OP_JNN_KEEP);
        gen_expr(CCA, e.b);
        patch_to(vm, end, here(vm));
    }
}

static void gen_expr(CC, uint32_t n) {
    if (cc->err || !cc_room(vm, cc)) return;
    jnode e = cc->nodes[n];
    if ((e.k == N_BINARY || e.k == N_LOGICAL || e.k == N_SEQ) && spine_long(cc, n)) { gen_spine(CCA, n); return; }
    switch (e.k) {
    case N_NUM:
        if (e.op == 1) emit_op(vm, OP_NULL);
        else if (e.op == 2) emit_op(vm, OP_TRUE);
        else if (e.op == 3) emit_op(vm, OP_FALSE);
        else if (e.op == 4) {
            push(vm->consts, jv_big(e.s));
            emit_op(vm, OP_CONST);
            emit32(vm, (uint32_t)(len(vm->consts) - 1));
        } else emit_num(vm, e.num);
        return;
    /* a literal's string an atom: the code names it by its index, so it lives as long as the code */
    case N_STR: emit_op(vm, OP_STR); emit32(vm, js_atom(vm, e.s)); return;
    case N_TEMPLATE: {
        if (e.op == 1) {
            /* a tag's strings: made once, here, and the same array each time */
            uint32_t cooked = js_array_new(vm, 0), raw = js_array_new(vm, 0);
            for (uint32_t i = 0; i < e.b; i += 2) {
                jnode part = cc->nodes[cc->lists[e.a + i]];
                js_array_push(vm, cooked, part.op ? JV_UNDEF : jv_str(part.s));
                js_array_push(vm, raw, jv_str(part.b));
            }
            js_define(vm, cooked, js_atom_ascii(vm, "raw"), jv_obj(raw), JS_SHAPE_HIDDEN);
            vm->objs[raw].flags = (uint16_t)((vm->objs[raw].flags | JO_FROZEN) & ~JO_EXTENSIBLE);
            vm->objs[cooked].flags = (uint16_t)((vm->objs[cooked].flags | JO_FROZEN) & ~JO_EXTENSIBLE);
            push(vm->consts, jv_obj(cooked));
            emit_op(vm, OP_CONST);
            emit32(vm, (uint32_t)(len(vm->consts) - 1));
            return;
        }
        pos_e(vm, (uint32_t)e.num);
        for (uint32_t i = 0; i < e.b; i++) {
            uint32_t part = cc->lists[e.a + i];
            if (cc->nodes[part].k == N_STR) {
                int empty = vm->strs[cc->nodes[part].s].len == 0;
                if (i > 0 && empty) continue;
                if (empty) emit(vm, OP_STR);         /* (V8 writes none for it) */
                else emit_op(vm, OP_STR);
                emit32(vm, js_atom(vm, cc->nodes[part].s));
            } else { gen_expr(CCA, part); emit_op(vm, OP_TOSTR); }
            if (i > 0) emit_op(vm, OP_ADD);
        }
        return;
    }
    case N_REGEX: emit_op(vm, OP_REGEXP); emit32(vm, e.b); return;
    case N_IDENT: pos_e(vm, (uint32_t)e.num); gen_ident_get(CCA, n); return;
    case N_THIS: gen_this(CCA); return;
    case N_NEW_TARGET: emit_op(vm, OP_NEW_TARGET); return;
    case N_SUPER_MEMBER:
        gen_super_this(CCA);
        if (e.op & NF_COMPUTED) { gen_expr(CCA, e.b); pos_e(vm, (uint32_t)e.num); emit_op(vm, OP_GET_SUPER_ELEM); }
        else { pos_e(vm, (uint32_t)e.num); emit_op(vm, OP_GET_SUPER); emit32(vm, e.s); }
        return;
    case N_SUPER_CALL:
        vm->pos_stmt = 0;                     /* (its this-function's load, V8's first instruction) */
        gen_args_call(CCA, e.b, e.c, OP_SUPER_CALL, OP_SUPER_CALL_ARR, JSS_NONE, 0, 0, (uint32_t)e.num);
        emit_op(vm, OP_INIT_FIELDS);
        return;
    case N_ARRAY: {
        int simple = 1;
        for (uint32_t i = 0; i < e.b; i++) {
            uint32_t k = cc->nodes[cc->lists[e.a + i]].k;
            if (k == N_SPREAD || k == N_HOLE) simple = 0;
        }
        uint32_t held = cc->held;
        if (simple && e.b < 64 && held + e.b <= JS_HELD_MAX) {
            if (e.b) vm->pos_stmt = 0;               /* (V8 makes the array before its values) */
            for (uint32_t i = 0; i < e.b; i++) { cc->held = held + i; gen_expr(CCA, cc->lists[e.a + i]); }
            cc->held = held;
            emit_op(vm, OP_ARRAY);
            emit32(vm, e.b);
        } else gen_list_array(CCA, e.a, e.b, JSS_ITER, 0);
        return;
    }
    case N_OBJECT: gen_object(CCA, n); return;
    case N_FUNC: emit_op(vm, OP_CLOSURE); emit32(vm, cc->fns[e.a].id); return;
    case N_CLASS: gen_class(CCA, e.a); return;
    case N_UNARY: {
        if (e.op == 1000) {
            jnode a = cc->nodes[e.a];
            if (a.k == N_IDENT && cc->ndyn) {
                /* typeof of a name a dynamic scope may hold: its value's there, else the static one's */
                uint32_t r = a.a, d = cc->refs[r].decl, sc = cc->refs[r].scope;
                if (d && cc->decls[d].kind == D_EVALVAR) d = 0;
                uint32_t dyn[JS_DYN_MAX], nd = dyn_path(cc, sc, d, dyn);
                if (nd) {
                    uint32_t chain = gen_dyn(vm, cc, OP_DYN_GET, a.s, sc, dyn, nd, 0);
                    if (!d || is_script_decl(cc, d)) { emit_op(vm, OP_TYPEOF_GLOBAL); emit32(vm, a.s); }
                    else { gen_get_static(CCA, a.s, d, sc); emit_op(vm, OP_TYPEOF); }
                    uint32_t end = jump_fwd(vm, OP_JMP);
                    chain_end(vm, chain, here(vm));
                    emit_op(vm, OP_TYPEOF);
                    patch_to(vm, end, here(vm));
                    return;
                }
            }
            if (a.k == N_IDENT && (!cc->refs[a.a].decl || is_script_decl(cc, cc->refs[a.a].decl))) { emit_op(vm, OP_TYPEOF_GLOBAL); emit32(vm, a.s); return; }
            if (a.k == N_IDENT) gen_ident_get(CCA, e.a);         /* (V8 gives a name under typeof no place) */
            else gen_expr(CCA, e.a);
            emit_op(vm, OP_TYPEOF);
            return;
        }
        if (e.op == 1001) { gen_expr(CCA, e.a); emit_op(vm, OP_POP); emit_op(vm, OP_UNDEF); return; }
        if (e.op == 1002) {
            jnode a = cc->nodes[e.a];
            uint32_t saved = cc->chain, chained = a.k == N_CHAIN && cc->nodes[a.a].k == N_MEMBER;
            if (chained) { cc->chain = 0; a = cc->nodes[a.a]; }
            if (a.k == N_MEMBER) {
                gen_expr(CCA, a.a);
                if (a.op & NF_OPTIONAL) cc->chain = chain_add(vm, OP_JNULLISH, cc->chain);
                if (a.op & NF_COMPUTED) { gen_expr(CCA, a.b); emit_op(vm, OP_DEL_ELEM); }
                else { emit_op(vm, OP_DEL_PROP); emit32(vm, a.s); }
                if (!chained) return;
                /* (the chain cut short: true) */
                uint32_t whole = jump_fwd(vm, OP_JMP);
                chain_end(vm, cc->chain, here(vm));
                cc->chain = saved;
                emit_op(vm, OP_POP);
                emit_op(vm, OP_TRUE);
                patch_to(vm, whole, here(vm));
                return;
            }
            if (a.k == N_SUPER_MEMBER) {
                if (a.op & NF_COMPUTED) { gen_expr(CCA, a.b); emit_op(vm, OP_POP); }
                emit_op(vm, OP_DELETE_SUPER);
                emit_op(vm, OP_TRUE);
                return;
            }
            if (a.k == N_IDENT) { gen_delete_name(CCA, a.s, cc->refs[a.a].decl, cc->refs[a.a].scope); return; }
            gen_expr(CCA, e.a);
            emit_op(vm, OP_POP);
            emit_op(vm, OP_TRUE);
            return;
        }
        gen_expr(CCA, e.a);
        if (e.op != P_BANG) pos_fused(vm, (uint32_t)e.num);
        emit_op(vm, e.op == P_MINUS ? OP_NEG : e.op == P_PLUS ? OP_PLUS : e.op == P_BANG ? OP_NOT : OP_BNOT);
        return;
    }
    case N_UPDATE: gen_update(CCA, n, 0); return;
    case N_BINARY:
        if (e.op == P_IN && cc->nodes[e.a].k == N_PRIV_NAME) {
            /* #x in o: o read, then whether it has the private name (V8's TypeError for a primitive) */
            jnode pn = cc->nodes[e.a];
            gen_expr(CCA, e.b);
            if (!priv_of(CCA, pn.a, pn.s, pn.line)) return;
            gen_ident_get(CCA, pn.a);
            pos_e(vm, e.pos);
            emit_op(vm, OP_PRIV_IN);
            emit32(vm, pn.s);
            return;
        }
        gen_binary(CCA, binop_of(e.op), e.a, e.b, e.pos);
        return;
    case N_PRIV_NAME: priv_error(CCA, e.line, "Unexpected identifier '", e.s, "'"); return;
    case N_LOGICAL: {
        gen_expr(CCA, e.a);
        uint32_t end = jump_fwd(vm, e.op == P_AND ? OP_JF_KEEP : e.op == P_OR ? OP_JT_KEEP : OP_JNN_KEEP);
        gen_expr(CCA, e.b);
        patch_to(vm, end, here(vm));
        return;
    }
    case N_COND: {
        uint32_t els = gen_test_jump(CCA, e.a, 0);
        gen_expr(CCA, e.b);
        uint32_t end = jump_fwd(vm, OP_JMP);
        patch_to(vm, els, here(vm));
        gen_expr(CCA, e.c);
        patch_to(vm, end, here(vm));
        return;
    }
    case N_ASSIGN: gen_assign(CCA, n); return;
    case N_SEQ: gen_expr(CCA, e.a); emit_op(vm, OP_POP); pos_s(vm, v8_pos(cc, e.b)); gen_expr(CCA, e.b); return;
    case N_MEMBER: gen_member(CCA, n, 0); return;
    case N_CALL: gen_call(CCA, n); return;
    case N_NEW:
        gen_expr(CCA, e.a);
        gen_args_call(CCA, e.b, e.c, OP_NEW, OP_NEW_ARR, JSS_NEW, e.pos, e.d, (uint32_t)e.num);
        return;
    case N_CHAIN: {
        uint32_t saved = cc->chain;
        cc->chain = 0;
        gen_expr(CCA, e.a);
        chain_end(vm, cc->chain, here(vm));
        cc->chain = saved;
        return;
    }
    case N_YIELD: {
        /* resumed: its value (next), an exception at it (throw), or a return from it
           (return), the stack cut to its statement's and the way out run */
        uint32_t ypos = (uint32_t)e.num;
        pos_e(vm, ypos);
        if (gen_is_async_gen(cc)) {
            if (e.op == 1) gen_ayield_star(CCA, e.a, ypos);
            else gen_ayield(CCA, e.a, ypos);
            return;
        }
        if (e.op == 1) {
            /* yield*: each step the inner iterator's, sent what this one was sent */
            iter_open(cc, e.a, JSS_INTERMEDIATE | (cc->follow < 4095 ? cc->follow : 4095) << JSS_FOLLOW, 0, 0);
            gen_expr(CCA, e.a);
            iter_site(vm, cc, JSS_YIELD_STAR, e.a, 1);
            emit_op(vm, OP_GET_ITER);
            emit_op(vm, OP_UNDEF);
            emit_num(vm, 0);
            uint32_t loop = here(vm);
            emit_op(vm, OP_YIELD_STAR);
            uint32_t at_done = here(vm);
            emit32(vm, 0);
            uint32_t at_ret = here(vm);
            emit32(vm, 0);
            emit16(vm, stack_iters(cc));
            pos_e(vm, ypos);
            emit_op(vm, OP_YIELD);
            jump_to(vm, OP_JMP, loop);
            patch_to(vm, at_ret, here(vm));
            gen_return_top(CCA);
            patch_to(vm, at_done, here(vm));
            return;
        }
        if (e.a) gen_expr(CCA, e.a);
        else emit_op(vm, OP_UNDEF);
        pos_e(vm, ypos);
        emit_op(vm, OP_YIELD);
        uint32_t r = jump_fwd(vm, OP_GEN_RESUME);
        emit16(vm, stack_iters(cc));
        uint32_t after = jump_fwd(vm, OP_JMP);
        patch_to(vm, r, here(vm));
        gen_return_top(CCA);
        patch_to(vm, after, here(vm));
        return;
    }
    case N_AWAIT:
        pos_e(vm, (uint32_t)e.num);
        gen_expr(CCA, e.a);
        pos_e(vm, (uint32_t)e.num);
        gen_await(vm);
        return;
    case N_IMPORT_META: emit_op(vm, OP_IMPORT_META); return;
    case N_IMPORT_CALL:
        gen_expr(CCA, e.a);
        if (e.b) gen_expr(CCA, e.b);
        else emit_op(vm, OP_UNDEF);
        emit_op(vm, OP_IMPORT_DYN);
        return;
    case N_SPREAD: cc_error(cc, e.line, "Unexpected token '...'"); return;
    case N_HOLE: emit_op(vm, OP_UNDEF); return;
    case N_PATTERN_OBJ: case N_PATTERN_ARR: cc_error(cc, e.line, "a destructuring pattern where a value should be"); return;
    default: cc_error(cc, e.line, "an expression the compiler does not know"); return;
    }
}


/* an expression whose value is not used: a statement's, a for's update */
static void gen_void(CC, uint32_t n) {
    if (cc->err) return;
    jnode e = cc->nodes[n];
    if (e.k == N_UPDATE) {
        jnode tg = cc->nodes[e.a];
        if (tg.k == N_IDENT) {
            uint32_t d = cc->refs[tg.a].decl;
            if (d && !is_script_decl(cc, d) && !cc->decls[d].captured && cc->decls[d].kind != D_CONST && cc->decls[d].kind != D_SELF &&
                cc->decls[d].kind != D_CLASS && !dyn_before(cc, tg.a)) {
                if (cc->decls[d].kind == D_LET || cc->decls[d].kind == D_TDZ) {
                    uint32_t at0 = (uint32_t)tg.num, i = at0, k = 1;
                    while (i < srcn && lx_id_at(src, srcn, i, i > at0, &k)) i += k;
                    site_at(vm, cc, JSS_PLAIN, at0, i);
                }
                emit_op(vm, e.op == P_INC ? OP_INC_LOC : OP_DEC_LOC);
                emit16(vm, cc->decls[d].slot);
                return;
            }
        }
        gen_update(CCA, n, 1);
        emit_op(vm, OP_POP);
        return;
    }
    if (e.k == N_ASSIGN && e.op == P_ASSIGN && cc->nodes[e.a].k == N_IDENT) {
        name_to(vm, cc, e.b, e.a);
        gen_expr(CCA, e.b);
        pos_e(vm, (uint32_t)e.num);
        gen_ident_put(CCA, e.a, 0, 0);
        return;
    }
    if (e.k == N_ASSIGN && cc->nodes[e.a].k == N_IDENT && binop_of(e.op) != OP_NOP && e.op != P_LAND_ASSIGN && e.op != P_LOR_ASSIGN &&
        e.op != P_NULLISH_ASSIGN) {
        gen_ident_get(CCA, e.a);
        gen_rhs_op(CCA, binop_of(e.op), e.b, JS_NOPOS);
        pos_e(vm, (uint32_t)e.num);
        gen_ident_put(CCA, e.a, 0, 0);
        return;
    }
    if (e.k == N_SEQ) {
        /* a list's expressions, one after the other */
        vector<uint32_t> es;
        uint32_t x = n;
        while (cc->nodes[x].k == N_SEQ) { push(es, cc->nodes[x].b); x = cc->nodes[x].a; }
        gen_void(CCA, x);
        for (size_t i = len(es); i-- > 0;) { pos_s(vm, v8_pos(cc, es[i])); gen_void(CCA, es[i]); }
        return;
    }
    gen_expr(CCA, n);
    emit_op(vm, OP_POP);
}

/* a comparison's jump, by LT LE GT GE SEQ SNE EQ NE: the relations jump when they
   hold or when they do not (NaN neither); an equality's negation is the other one */
static const uint8_t cmp_when_true[8] = { OP_JLT, OP_JLE, OP_JGT, OP_JGE, OP_JSEQ, OP_JSNE, OP_JEQ, OP_JNE };
static const uint8_t cmp_when_false[8] = { OP_JNLT, OP_JNLE, OP_JNGT, OP_JNGE, OP_JSNE, OP_JSEQ, OP_JNE, OP_JEQ };

/* a condition that jumps when its truth is when: the jump's operand, to be patched
   (a comparison's jump is one instruction) */
static uint32_t gen_test_jump(CC, uint32_t n, int when) {
    jnode e = cc->nodes[n];
    if (e.k == N_BINARY) {
        int cmp = e.op == P_LT ? 0 : e.op == P_LE ? 1 : e.op == P_GT ? 2 : e.op == P_GE ? 3 : e.op == P_SEQ ? 4 : e.op == P_SNE ? 5 :
                  e.op == P_EQ ? 6 : e.op == P_NE ? 7 : -1;
        if (cmp >= 0) {
            uint32_t l = cmp < 4 ? local_slot1(cc, e.a) : 0;
            int32_t k = 0;
            if (l && int_literal(cc, e.b, &k)) {
                /* a local and an integer: their comparison and its jump one instruction */
                pos_fused(vm, e.pos);
                emit_op(vm, (uint32_t)(when ? cmp_when_true[cmp] : cmp_when_false[cmp]) - OP_JLT + OP_JLT_LI);
                emit16(vm, l - 1);
                emit32(vm, (uint32_t)k);
                uint32_t at = here(vm);
                emit32(vm, 0);
                return at;
            }
            gen_expr(CCA, e.a);
            gen_expr(CCA, e.b);
            pos_fused(vm, e.pos);
            return jump_fwd(vm, when ? cmp_when_true[cmp] : cmp_when_false[cmp]);
        }
    }
    if (e.k == N_UNARY && e.op == P_BANG) return gen_test_jump(CCA, e.a, !when);
    gen_expr(CCA, n);
    return jump_fwd(vm, when ? OP_JT : OP_JF);
}

/* break or continue: the context it goes to, the contexts on the way left */
static void gen_jump(CC, uint32_t n, int is_break) {
    uint32_t label = cc->nodes[n].s;
    size_t t = len(cc->ctx);
    int found = 0;
    while (t > 0) {
        jctx c = cc->ctx[t - 1];
        if (label) {
            if (c.kind == CX_LABEL && c.label == label) {
                if (is_break) { found = 1; break; }
                /* continue label: the loop the label's chain names (a: b: while), the first just inside it (the
                   chain's labels, a for-of's handler between them) */
                if (c.has_cont) {
                    size_t u = t;
                    while (u < len(cc->ctx) && cc->ctx[u].kind != CX_LOOP) u++;
                    if (u < len(cc->ctx)) { t = u + 1; found = 1; break; }
                }
                priv_error(CCA, cc->nodes[n].line, "Illegal continue statement: '", label, "' does not denote an iteration statement");
                return;
            }
        } else if (c.kind == CX_LOOP || (is_break && c.kind == CX_SWITCH)) { found = 1; break; }
        t--;
    }
    if (!found) {
        if (label) priv_error(CCA, cc->nodes[n].line, "Undefined label '", label, "'");
        else cc_error(cc, cc->nodes[n].line, is_break ? "Illegal break statement" : "Illegal continue statement: no surrounding iteration statement");
        return;
    }
    unwind_to(CCA, t, 0);
    jctx c = cc->ctx[t - 1];
    if (is_break) {
        if (c.kind == CX_LOOP && c.label == 1) emit_op(vm, OP_POP);
        else if (c.kind == CX_LOOP && c.label == 2) { emit_op(vm, OP_END_TRY); emit_op(vm, OP_ITER_CLOSE); emit(vm, 0); }
        else if (c.kind == CX_LOOP && c.label == 3) { emit_op(vm, OP_END_TRY); gen_aclose(vm, 0); }
        cc->ctx[t - 1].brk = chain_add(vm, OP_JMP, cc->ctx[t - 1].brk);
    } else if (c.has_cont) jump_to(vm, OP_JMP, c.cont_pc);
    else cc->ctx[t - 1].cont = chain_add(vm, OP_JMP, cc->ctx[t - 1].cont);
}

/* the statements of a list from i on, as V8 keeps them: a function's declaration is none, nor is a semicolon alone */
static uint32_t stmts_from(js_cc *cc, uint32_t off, uint32_t i, uint32_t n) {
    uint32_t k = 0;
    for (; i < n; i++) if (cc->nodes[cc->lists[off + i]].k != N_FUNCDECL && cc->nodes[cc->lists[off + i]].k != N_EMPTY) k++;
    return k;
}
/* a generator's statements each counted in turn (cc->follow), for a yield* that fails in one names those after it */
static void gen_statements(CC, uint32_t off, uint32_t n) {
    uint32_t f0 = cc->follow;
    int counted = (cc->fns[cc->gen_fn].flags & JF_GENERATOR) != 0;
    if (counted) cc->follow += stmts_from(cc, off, 0, n);
    for (uint32_t i = 0; i < n && !cc->err; i++) {
        if (counted) cc->follow -= stmts_from(cc, off, i, i + 1);
        gen_stmt(CCA, cc->lists[off + i]);
    }
    cc->follow = f0;
}
/* a statement with k more after it to V8's printer: a catch, a finally, an else, a loop's condition */
static void gen_stmt_before(CC, uint32_t s, uint32_t k) {
    cc->follow += k;
    gen_stmt(CCA, s);
    cc->follow -= k;
}

static void gen_var(CC, uint32_t n) {
    jnode v = cc->nodes[n];
    for (uint32_t i = 0; i < v.b; i++) {
        jnode d = cc->nodes[cc->lists[v.a + i]];
        if (d.b) {
            name_to(vm, cc, d.b, d.a);
            int it = cc->nodes[d.a].k == N_PATTERN_ARR;
            if (it) iter_open(cc, d.b, 0, d.pos, d.d);
            pos_s(vm, d.pos);
            cc->follow += v.b - 1 - i;
            gen_expr(CCA, d.b);
            cc->follow -= v.b - 1 - i;
            pos_e(vm, d.pos);
            pat_init(CCA, d.a, d.b, 0, d.pos, d.d);
            if (it) pop(cc->iters);
            gen_pattern(CCA, d.a, 1);
        } else if (v.op != D_VAR) {
            pos_s(vm, v8_pos(cc, d.a));
            emit_op(vm, OP_UNDEF);
            gen_pattern(CCA, d.a, 1);
        }
    }
}

static void gen_try(CC, uint32_t n) {
    jnode t = cc->nodes[n];
    if (!t.d) {
        uint32_t h = jump_fwd(vm, OP_TRY);
        ctx_push(cc, CX_TRY, 0, 0);
        gen_stmt_before(CCA, t.a, 1);
        pop(cc->ctx);
        emit_op(vm, OP_END_TRY);
        uint32_t end = jump_fwd(vm, OP_JMP);
        patch_to(vm, h, here(vm));
        gen_block_enter(CCA, t.s);
        if (t.b) { pat_init(CCA, t.b, 0, JSS_DOTCATCH, 0, 0); gen_pattern(CCA, t.b, 1); }
        else emit_op(vm, OP_POP);
        gen_stmt(CCA, t.c);
        gen_block_leave(CCA, t.s);
        patch_to(vm, end, here(vm));
        return;
    }
    uint32_t tmp = new_slot(cc);
    uint32_t h1 = jump_fwd(vm, OP_TRY);
    ctx_push(cc, CX_FINALLY, t.d, 0);
    gen_stmt_before(CCA, t.a, t.c ? 2 : 1);
    pop(cc->ctx);
    emit_op(vm, OP_END_TRY);
    uint32_t fin = jump_fwd(vm, OP_JMP);
    uint32_t h2 = 0;
    patch_to(vm, h1, here(vm));
    if (t.c) {
        h2 = jump_fwd(vm, OP_TRY);
        ctx_push(cc, CX_FINALLY, t.d, 0);
        gen_block_enter(CCA, t.s);
        if (t.b) { pat_init(CCA, t.b, 0, JSS_DOTCATCH, 0, 0); gen_pattern(CCA, t.b, 1); }
        else emit_op(vm, OP_POP);
        gen_stmt_before(CCA, t.c, 1);
        gen_block_leave(CCA, t.s);
        pop(cc->ctx);
        emit_op(vm, OP_END_TRY);
        patch_to(vm, fin, here(vm));
        gen_stmt(CCA, t.d);
        uint32_t end = jump_fwd(vm, OP_JMP);
        patch_to(vm, h2, here(vm));
        emit_op(vm, OP_PUT_LOC);
        emit16(vm, tmp);
        gen_stmt(CCA, t.d);
        emit_op(vm, OP_GET_LOC);
        emit16(vm, tmp);
        emit_op(vm, OP_THROW);
        patch_to(vm, end, here(vm));
        return;
    }
    /* try / finally: the exception kept while the finally block runs, then thrown again */
    emit_op(vm, OP_PUT_LOC);
    emit16(vm, tmp);
    gen_stmt(CCA, t.d);
    emit_op(vm, OP_GET_LOC);
    emit16(vm, tmp);
    emit_op(vm, OP_THROW);
    patch_to(vm, fin, here(vm));
    gen_stmt(CCA, t.d);
}

static void gen_loop_ctx(js_cc *cc, uint32_t label_iter, uint32_t cont_pc, int has_cont) {
    jctx c;
    memset(&c, 0, sizeof c);
    c.kind = CX_LOOP;
    c.label = label_iter;
    c.cont_pc = cont_pc;
    c.has_cont = (uint32_t)has_cont;
    push(cc->ctx, c);
}

/* return c ? a : b: each branch its own return, no jump between them */
static void gen_return_value(CC, uint32_t v) {
    jnode e = cc->nodes[v];
    if (e.k == N_COND) {
        uint32_t els = gen_test_jump(CCA, e.a, 0);
        gen_return_value(CCA, e.b);
        patch_to(vm, els, here(vm));
        gen_return_value(CCA, e.c);
        return;
    }
    uint32_t l = local_slot1(cc, v);
    if (l) { emit_op(vm, OP_RETURN_LOC); emit16(vm, l - 1); return; }
    gen_expr(CCA, v);
    gen_return_op(CCA);
}

static void gen_stmt(CC, uint32_t n) {
    if (cc->err || !cc_room(vm, cc)) return;
    jnode s = cc->nodes[n];
    if (cc->completion && cc->gen_fn == 0) {
        /* an eval's completion value: each expression statement's; an if's, a loop's,
           a switch's, a try's and a with's undefined unless their statements give one */
        if (s.k == N_EXPR) { pos_s(vm, (uint32_t)s.num); gen_expr(CCA, s.a); emit_op(vm, OP_PUT_LOC); emit16(vm, cc->completion - 1); return; }
        if (s.k == N_IF || s.k == N_FOR || s.k == N_FORIN || s.k == N_WHILE || s.k == N_DO || s.k == N_SWITCH || s.k == N_TRY || s.k == N_WITH) {
            emit_op(vm, OP_UNDEF);
            emit_op(vm, OP_PUT_LOC);
            emit16(vm, cc->completion - 1);
        }
    }
    /* V8 places a statement at its first token: an expression's, a return's, a throw's, a jump's, a condition's */
    if (s.k == N_EXPR || s.k == N_IF || s.k == N_RETURN || s.k == N_THROW || s.k == N_SWITCH || s.k == N_WITH || s.k == N_BREAK || s.k == N_CONTINUE)
        pos_s(vm, (uint32_t)s.num);
    switch (s.k) {
    case N_EMPTY: return;
    case N_FUNCDECL: {
        /* a block's in sloppy code: the var of its name in the function around is set here (block_fn_vars) */
        if (!s.c) return;
        uint32_t from = cc->decls[s.b].scope;
        gen_get_static(CCA, s.s, s.b, from);
        jdecl v = cc->decls[s.c];
        if (v.kind == D_EVALVAR) {
            emit_op(vm, OP_EVALVAR_DEF);
            emit(vm, env_depth(cc, from, v.scope));
            emit16(vm, cc->decls[cc->scopes[v.scope].dyn].envslot);
            emit32(vm, s.s);
            emit(vm, 1);
        } else gen_put_static(CCA, s.s, s.c, from, 0, 1);
        return;
    }
    case N_EXPR: gen_void(CCA, s.a); return;
    case N_VAR: gen_var(CCA, n); return;
    case N_CLASSDECL: {
        jclass k = cc->classes[s.a];
        gen_class(CCA, s.a);
        if (k.decl) gen_put(CCA, k.name, k.decl, cc->decls[k.decl].scope, 0, 1);
        else emit_op(vm, OP_POP);
        return;
    }
    case N_BLOCK: gen_block_enter(CCA, s.c); gen_statements(CCA, s.a, s.b); gen_block_leave(CCA, s.c); return;
    case N_IF: {
        uint32_t els = gen_test_jump(CCA, s.a, 0);
        gen_stmt_before(CCA, s.b, s.c != 0);
        if (s.c) {
            uint32_t end = jump_fwd(vm, OP_JMP);
            patch_to(vm, els, here(vm));
            gen_stmt(CCA, s.c);
            patch_to(vm, end, here(vm));
        } else patch_to(vm, els, here(vm));
        return;
    }
    case N_WHILE: {
        /* the test after the body, entered by a jump: one jump an iteration, the test's */
        int forever = cc->nodes[s.a].k == N_NUM && cc->nodes[s.a].op == 2;
        uint32_t to_test = forever ? 0 : jump_fwd(vm, OP_JMP);
        uint32_t top = here(vm);
        gen_loop_ctx(cc, 0, 0, 0);
        size_t me = len(cc->ctx) - 1;
        gen_stmt(CCA, s.b);
        chain_end(vm, cc->ctx[me].cont, here(vm));
        if (forever) jump_to(vm, OP_JMP, top);
        else {
            patch_to(vm, to_test, here(vm));
            pos_s(vm, v8_pos(cc, s.a));
            patch_to(vm, gen_test_jump(CCA, s.a, 1), top);
        }
        chain_end(vm, cc->ctx[me].brk, here(vm));
        pop(cc->ctx);
        return;
    }
    case N_DO: {
        uint32_t top = here(vm);
        gen_loop_ctx(cc, 0, 0, 0);
        size_t me = len(cc->ctx) - 1;
        gen_stmt_before(CCA, s.a, 1);
        chain_end(vm, cc->ctx[me].cont, here(vm));
        pos_s(vm, v8_pos(cc, s.b));
        uint32_t back = gen_test_jump(CCA, s.b, 1);
        patch_to(vm, back, top);
        chain_end(vm, cc->ctx[me].brk, here(vm));
        pop(cc->ctx);
        return;
    }
    case N_FOR: {
        uint32_t sc = s.s;
        gen_block_enter(CCA, sc);
        if (s.a) {
            if (cc->nodes[s.a].k == N_VAR) gen_var(CCA, s.a);
            else { pos_s(vm, s.pos); gen_void(CCA, s.a); }
        }
        /* the test after the body and the update, entered by a jump */
        uint32_t to_test = s.b ? jump_fwd(vm, OP_JMP) : 0;
        uint32_t top = here(vm);
        gen_loop_ctx(cc, 0, 0, 0);
        size_t me = len(cc->ctx) - 1;
        gen_stmt(CCA, s.d);
        chain_end(vm, cc->ctx[me].cont, here(vm));
        /* a closure of the body keeps its own iteration's bindings */
        if (cc->scopes[sc].has_env) emit_op(vm, OP_COPY_ENV);
        if (s.c) { pos_s(vm, v8_pos(cc, s.c)); gen_void(CCA, s.c); }
        if (s.b) {
            patch_to(vm, to_test, here(vm));
            pos_s(vm, v8_pos(cc, s.b));
            patch_to(vm, gen_test_jump(CCA, s.b, 1), top);
        } else jump_to(vm, OP_JMP, top);
        chain_end(vm, cc->ctx[me].brk, here(vm));
        pop(cc->ctx);
        gen_block_leave(CCA, sc);
        return;
    }
    case N_FORIN: {
        /* a for-of's iterator closed when the loop is left early: a break, a return or a
           continue past it (unwind_to), an exception (its handler, which loses an error
           the closing throws, and throws the exception on) */
        /* for await: each step's result awaited; its iterator closed the async way */
        uint32_t sc = s.s;
        int aw = s.op == 2;
        uint32_t dead = cc->scopes[sc].dead;
        if (!dead_read(cc, dead)) dead = 0;
        /* sloppy code's for (var a = 1 in o): a's first value, before o is read (Annex B.3.5) */
        if (!s.op && cc->nodes[s.a].k == N_VAR && cc->nodes[cc->lists[cc->nodes[s.a].a]].b) gen_var(CCA, s.a);
        if (dead) gen_block_enter(CCA, dead);
        if (s.op) iter_open(cc, s.b, aw ? JSS_AWAITED : 0, s.pos, s.d);
        pos_s(vm, v8_pos(cc, s.b));
        gen_expr(CCA, s.b);
        if (dead) gen_block_leave(CCA, dead);
        if (s.op) iter_site(vm, cc, aw ? JSS_AITER : JSS_ITER, s.b, 1);
        emit_op(vm, aw ? OP_ITER_ASYNC : s.op ? OP_ITER_OF : OP_ITER_IN);
        uint32_t h = 0;
        if (s.op) { h = jump_fwd(vm, OP_TRY); ctx_push(cc, CX_ITER, 0, (uint32_t)aw); }
        uint32_t top = here(vm);
        gen_loop_ctx(cc, aw ? 3 : s.op ? 2 : 1, top, 1);
        size_t me = len(cc->ctx) - 1;
        uint32_t done;
        pos_s(vm, v8_pos(cc, s.a));
        if (aw) {
            emit_op(vm, OP_ITER_ANEXT);
            gen_await(vm);
            done = jump_fwd(vm, OP_ITER_ARESULT);
        } else done = jump_fwd(vm, OP_ITER_NEXT);
        gen_block_enter(CCA, sc);
        jnode left = cc->nodes[s.a];
        /* each value V8 holds in a binding of its own, which it names ".for" */
        pat_name(cc, JSS_DOTFOR, JSS_DOTFOR, 0, 0);
        cc->pat_of = s.op != 0;
        if (left.k == N_VAR) gen_pattern(CCA, cc->nodes[cc->lists[left.a]].a, 1);
        else {
            /* (an assignment's to no binding: named by itself) */
            pat_name(cc, JSS_NONE, JSS_PLAIN, 0, 0);
            gen_pattern(CCA, s.a, 0);
        }
        gen_stmt(CCA, s.c);
        gen_block_leave(CCA, sc);
        jump_to(vm, OP_JMP, top);
        patch_to(vm, done, here(vm));
        if (s.op) emit_op(vm, OP_END_TRY);
        chain_end(vm, cc->ctx[me].brk, here(vm));
        pop(cc->ctx);
        if (s.op) {
            pop(cc->ctx);
            uint32_t end = jump_fwd(vm, OP_JMP);
            patch_to(vm, h, here(vm));
            emit_op(vm, OP_SWAP);
            if (aw) gen_aclose(vm, 1);
            else { emit_op(vm, OP_ITER_CLOSE); emit(vm, 1); }
            emit_op(vm, OP_THROW);
            patch_to(vm, end, here(vm));
        }
        return;
    }
    case N_RETURN: {
        /* an async generator's return awaits its value */
        int ag = gen_is_async_gen(cc);
        int derived = (cc->fns[cc->gen_fn].flags & JF_DERIVED) != 0;
        if (s.a && !ag && !derived && !has_finally(cc) && (cc->nodes[s.a].k == N_COND || local_slot1(cc, s.a))) { gen_return_value(CCA, s.a); return; }
        if (s.a) {
            gen_expr(CCA, s.a);
            if (ag) gen_await(vm);
        } else emit_op(vm, OP_UNDEF);
        gen_return_top(CCA);
        return;
    }
    case N_BREAK: gen_jump(CCA, n, 1); return;
    case N_CONTINUE: gen_jump(CCA, n, 0); return;
    case N_EXPORT_DEFAULT:
        /* the default binding set where the statement stands; a nameless function's or class's name default */
        name_fn(vm, cc, s.a, cc->kw[K_DEFAULT]);
        gen_expr(CCA, s.a);
        gen_put(CCA, cc->default_atom, s.b, 0, 0, 1);
        return;
    case N_WITH: {
        /* the object in its cell, in the body's environment */
        gen_expr(CCA, s.a);
        emit_op(vm, OP_TO_OBJECT);
        gen_block_enter(CCA, s.s);
        emit_op(vm, OP_PUT_ENV);
        emit(vm, 0);
        emit16(vm, cc->decls[cc->scopes[s.s].dyn].envslot);
        gen_stmt(CCA, s.b);
        gen_block_leave(CCA, s.s);
        return;
    }
    case N_THROW: gen_expr(CCA, s.a); pos_e(vm, (uint32_t)s.num); emit_op(vm, OP_THROW); return;
    case N_TRY: gen_try(CCA, n); return;
    case N_LABEL: {
        ctx_push(cc, CX_LABEL, 0, s.s);
        size_t me = len(cc->ctx) - 1;
        uint32_t lb = s.a;
        while (cc->nodes[lb].k == N_LABEL) lb = cc->nodes[lb].a;
        uint32_t lk = cc->nodes[lb].k;
        cc->ctx[me].has_cont = lk == N_FOR || lk == N_FORIN || lk == N_WHILE || lk == N_DO;
        gen_stmt(CCA, s.a);
        chain_end(vm, cc->ctx[me].brk, here(vm));
        pop(cc->ctx);
        return;
    }
    case N_SWITCH: {
        uint32_t tmp = new_slot(cc);
        gen_expr(CCA, s.a);
        emit_op(vm, OP_PUT_LOC);
        emit16(vm, tmp);
        gen_block_enter(CCA, s.s);
        ctx_push(cc, CX_SWITCH, 0, 0);
        size_t me = len(cc->ctx) - 1;
        size_t mark = len(cc->tmp);
        uint32_t deflt = 0;
        for (uint32_t i = 0; i < s.c; i++) {
            jnode cs = cc->nodes[cc->lists[s.b + i]];
            if (cs.d) { deflt = i + 1; push(cc->tmp, 0); continue; }
            emit_op(vm, OP_GET_LOC);
            emit16(vm, tmp);
            gen_expr(CCA, cs.a);
            emit_op(vm, OP_SEQ);
            push(cc->tmp, jump_fwd(vm, OP_JT));
        }
        uint32_t to_default = jump_fwd(vm, OP_JMP);
        for (uint32_t i = 0; i < s.c; i++) {
            jnode cs = cc->nodes[cc->lists[s.b + i]];
            uint32_t at_pc = here(vm);
            if (cs.d) patch_to(vm, to_default, at_pc);
            else patch_to(vm, at(cc->tmp, mark + i), at_pc);
            gen_statements(CCA, cs.b, cs.c);
        }
        if (!deflt) patch_to(vm, to_default, here(vm));
        resize(cc->tmp, mark);
        chain_end(vm, cc->ctx[me].brk, here(vm));
        pop(cc->ctx);
        gen_block_leave(CCA, s.s);
        return;
    }
    default: cc_error(cc, s.line, "a statement the compiler does not know"); return;
    }
}

/* each function's declarations in their order, chained once the names are resolved (fn_decl[f] its first, decl_next
   the next): a function's slots assigned from its own declarations, not from every one of the script's */
static void index_fn_decls(js_cc *cc) {
    size_t nf = len(cc->fns), nd = len(cc->decls);
    clear(cc->fn_decl);
    clear(cc->decl_next);
    vector<uint32_t> tail;
    for (size_t f = 0; f < nf; f++) { push(cc->fn_decl, 0); push(tail, 0); }
    for (size_t d = 0; d < nd; d++) push(cc->decl_next, 0);
    for (size_t d = 1; d < nd; d++) {
        uint32_t f = cc->decls[d].fn;
        if (f >= nf) continue;
        if (!cc->fn_decl[f]) cc->fn_decl[f] = (uint32_t)d;
        else {
            uint32_t x = tail[f];
            cc->decl_next[x] = (uint32_t)d;
        }
        tail[f] = (uint32_t)d;
    }
}

/* the slots and cells of a function's declarations */
static void assign_slots(js_cc *cc, uint32_t f) {
    cc->nslots = cc->fns[f].nparams;
    for (uint32_t d = cc->fn_decl[f]; d; d = cc->decl_next[d]) {
        jdecl x = cc->decls[d];
        if (cc->scopes[x.scope].kind == SC_SCRIPT) continue;
        if (x.kind == D_SELF && !x.captured) continue;
        if (x.kind == D_IMPORT || x.kind == D_DEAD) continue;
        if (x.kind == D_PARAM && x.param) cc->decls[d].slot = x.param - 1;
        else if (!x.captured) cc->decls[d].slot = cc->nslots++;
        if (x.captured) cc->decls[d].envslot = cc->scopes[x.scope].nenv++;
    }
}

/* an eval's statements in its lexical scope (the body's), then its completion value
   returned. A sloppy direct eval's declarations first: in the global scope the script's
   own, in its caller's function its eval vars object's (or the caller's own binding's
   when it has one of the name) */
static void gen_eval_decls(CC, uint32_t from, int fns) {
    if (cc->scopes[0].kind == SC_SCRIPT)
        for (uint32_t d = cc->scopes[0].first; d; d = cc->decls[d].next) {
            jdecl x = cc->decls[d];
            if (!fns && x.kind == D_VAR && cc->mode == JS_CC_DIRECT) { emit_op(vm, OP_DEF_VAR); emit32(vm, x.atom | JS_SYM_KEY); }
            else if (fns && x.kind == D_FUNC && x.init) {
                emit_op(vm, OP_CLOSURE);
                emit32(vm, cc->fns[x.init - 1].id);
                emit_op(vm, OP_DEF_FUNC);
                emit32(vm, x.atom | JS_SYM_KEY);
            }
        }
    for (uint32_t ls = 1; ls <= cc->nsynth; ls++) {
        for (uint32_t d = cc->scopes[ls].first; d; d = cc->decls[d].next) {
            jdecl x = cc->decls[d];
            if (x.kind == D_EVALVAR && cc->scopes[ls].dyn && (x.init != 0) == (fns != 0)) {
                jdecl ev = cc->decls[cc->scopes[ls].dyn];
                if (x.init) { emit_op(vm, OP_CLOSURE); emit32(vm, cc->fns[x.init - 1].id); }
                else emit_op(vm, OP_UNDEF);
                emit_op(vm, OP_EVALVAR_DEF);
                emit(vm, env_depth(cc, from, ls));
                emit16(vm, ev.envslot);
                emit32(vm, x.atom);
                emit(vm, x.init ? 1 : 0);
            } else if (fns && x.init && x.kind != D_EVALVAR) {
                emit_op(vm, OP_CLOSURE);
                emit32(vm, cc->fns[x.init - 1].id);
                emit_op(vm, OP_PUT_ENV);
                emit(vm, env_depth(cc, from, ls));
                emit16(vm, x.envslot);
            }
        }
    }
}
/* its vars first, then, its own scope entered, its functions, which see that scope's names */
static void gen_eval_body(CC, jnode b) {
    uint32_t fs = cc->fns[0].scope;
    if (cc->mode == JS_CC_DIRECT) gen_eval_decls(CCA, fs, 0);
    gen_block_enter(CCA, b.c);
    gen_eval_decls(CCA, b.c, 1);
    if (cc->scopes[fs].kind != SC_SCRIPT) gen_scope_decls(CCA, fs, b.c);
    gen_statements(CCA, b.a, b.b);
    gen_block_leave(CCA, b.c);
    emit_op(vm, OP_GET_LOC);
    emit16(vm, cc->completion - 1);
    emit_op(vm, OP_RETURN);
}

static void gen_function(CC, uint32_t f) {
    jfn F = cc->fns[f];
    uint32_t id = F.id;
    size_t places = len(vm->pos);
    vm->funcs[id].code = here(vm);
    vm->pos_pc = here(vm);
    vm->pos_cur = vm->pos_last = F.begin;
    vm->pos_stmt = 0;
    cc->gen_fn = f;
    clear(cc->ctx);
    pat_name(cc, JSS_NONE, JSS_PLAIN, 0, 0);
    clear(cc->iters);
    cc->follow = (F.flags & (JF_GENERATOR | JF_ASYNC)) == (JF_GENERATOR | JF_ASYNC) ? 3 : 0;       /* (V8's code around an async generator's) */
    assign_slots(cc, f);
    uint32_t fs = F.scope;
    cc->completion = 0;
    if (f == 0 && cc->mode >= JS_CC_EVAL && cc->mode != JS_CC_MODULE) {
        /* an eval's program: its completion value kept in a slot of its own */
        cc->completion = new_slot(cc) + 1;
        emit_op(vm, OP_UNDEF);
        emit_op(vm, OP_PUT_LOC);
        emit16(vm, cc->completion - 1);
    }
    if (cc->scopes[fs].kind == SC_SCRIPT) {
        /* a script: its top-level names are the page's globals (an eval's marked: they are configurable) */
        uint32_t evals = cc->completion ? JS_SYM_KEY : 0;
        for (uint32_t d = cc->scopes[fs].first; d; d = cc->decls[d].next) {
            jdecl x = cc->decls[d];
            if (x.kind == D_VAR) { emit_op(vm, OP_DEF_VAR); emit32(vm, x.atom | evals); }
            else if (is_lexical(x.kind)) { emit_op(vm, OP_DEF_LEX); emit32(vm, x.atom); }
        }
        if (!cc->completion)
            for (uint32_t d = cc->scopes[fs].first; d; d = cc->decls[d].next) {
                jdecl x = cc->decls[d];
                if (x.kind == D_FUNC && x.init) {
                    emit_op(vm, OP_CLOSURE);
                    emit32(vm, cc->fns[x.init - 1].id);
                    emit_op(vm, OP_DEF_FUNC);
                    emit32(vm, x.atom);
                }
            }
        jnode b = cc->nodes[F.body];
        if (cc->completion) gen_eval_body(CCA, b);
        else {
            gen_statements(CCA, b.a, b.b);
            emit_op(vm, OP_RETURN_UNDEF);
        }
    } else if (f == 0 && cc->mode == JS_CC_MODULE) {
        /* a module's code: its cells made when it was linked (its environment the closure's),
           its functions made then; a top-level await's makes it an async function */
        if (F.flags & JF_ASYNC) emit_op(vm, OP_ASYNC_START);
        jnode b = cc->nodes[F.body];
        gen_statements(CCA, b.a, b.b);
        emit_op(vm, OP_RETURN_UNDEF);
    } else {
        /* an async function's promise is made before its parameters are (their errors reject it) */
        if ((F.flags & JF_ASYNC) && !(F.flags & JF_GENERATOR)) emit_op(vm, OP_ASYNC_START);
        if (cc->scopes[fs].has_env) { emit_op(vm, OP_ENTER_ENV); emit16(vm, cc->scopes[fs].nenv); }
        for (uint32_t d = cc->scopes[fs].first; d; d = cc->decls[d].next) {
            jdecl x = cc->decls[d];
            if (x.kind == D_PARAM && x.captured && x.param) {
                emit_op(vm, OP_GET_LOC);
                emit16(vm, x.param - 1);
                emit_op(vm, OP_PUT_ENV);
                emit(vm, 0);
                emit16(vm, x.envslot);
            } else if (x.kind == D_VAR && x.captured) {
                emit_op(vm, OP_UNDEF);
                emit_op(vm, OP_PUT_ENV);
                emit(vm, 0);
                emit16(vm, x.envslot);
            } else if (x.kind == D_TDZ && !x.captured) {
                emit_op(vm, OP_HOLE);
                emit_op(vm, OP_PUT_LOC);
                emit16(vm, x.slot);
            } else if (x.kind == D_ARGS) {
                if (fn_maps_args(cc, f)) {
                    /* each parameter's cell, the last of a name the one it maps (sloppy duplicates) */
                    emit_op(vm, OP_ARGUMENTS_MAPPED);
                    emit16(vm, F.nparams);
                    size_t mark = len(cc->tmp);
                    for (uint32_t i = 0; i < F.nparams; i++) push(cc->tmp, 0xFFFF);
                    for (uint32_t q = cc->scopes[fs].first; q; q = cc->decls[q].next) {
                        jdecl y = cc->decls[q];
                        if (y.kind == D_PARAM && y.param && y.param <= F.nparams && y.captured) cc->tmp[mark + y.param - 1] = y.envslot;
                    }
                    for (uint32_t i = 0; i < F.nparams; i++) emit16(vm, at(cc->tmp, mark + i));
                    resize(cc->tmp, mark);
                } else emit_op(vm, OP_ARGUMENTS);
                gen_put(CCA, x.atom, d, fs, 0, 1);
            }
        }
        for (uint32_t d = cc->fn_decl[f]; d; d = cc->decl_next[d])
            if (cc->decls[d].kind == D_SELF && cc->decls[d].captured) {
                emit_op(vm, OP_CALLEE);
                emit_op(vm, OP_PUT_ENV);
                emit(vm, 0);
                emit16(vm, cc->decls[d].envslot);
            }
        /* the parameters' defaults, patterns and rest */
        for (uint32_t i = 0; i < F.nparams; i++) {
            jnode p = cc->nodes[cc->lists[F.params + i]];
            jnode t = cc->nodes[p.a];
            if (p.op & NF_REST) { emit_op(vm, OP_REST); emit16(vm, i); gen_pattern(CCA, p.a, 1); continue; }
            int simple = t.k == N_IDENT && !p.b;
            if (simple && cc->decls[cc->refs[t.a].decl].kind != D_TDZ) continue;
            emit_op(vm, OP_GET_LOC);
            emit16(vm, i);
            gen_default(CCA, p.b, p.a);
            /* V8 names a parameter's value by itself, or, with a default, by three
               intermediate values (the conditional it reads it as) */
            pat_init(CCA, p.a, p.b, p.b ? JSS_DEFAULTED : JSS_PLAIN, 0, 0);
            gen_pattern(CCA, p.a, 1);
        }
        /* the body's own vars of the parameters' names (and arguments) begin as those are */
        if (F.pdecl)
            for (uint32_t d = cc->scopes[fs].first; d; d = cc->decls[d].next) {
                jdecl x = cc->decls[d];
                if (x.kind != D_VAR || !x.param) continue;
                gen_get_static(CCA, x.atom, x.param - 1, fs);
                gen_put_static(CCA, x.atom, d, fs, 0, 1);
            }
        if (!cc->completion) gen_scope_decls(CCA, fs, fs);
        /* a generator's call ends here, its object returned: the body runs at next() */
        if (F.flags & JF_GENERATOR) emit_op(vm, OP_GEN_START);
        if ((F.flags & JF_CLASS_CTOR) && !(F.flags & JF_DERIVED)) emit_op(vm, OP_INIT_FIELDS);
        if (F.flags & FN_EXPR) { pos_s(vm, v8_pos(cc, F.body)); gen_expr(CCA, F.body); emit_op(vm, OP_RETURN); }
        else if (F.flags & (FN_FIELDS | FN_STATIC)) {
            /* the instances' fields (FN_FIELDS) or the static fields and blocks (FN_STATIC), in order, each defined on
               this: a computed key the one the class read, an anonymous function named by a written key */
            jclass k = cc->classes[F.cls - 1];
            int want_static = (F.flags & FN_STATIC) != 0;
            if (!want_static)
                for (uint32_t pi = k.pfirst; pi; pi = cc->privs[pi - 1].pnext) {
                    jpriv q = cc->privs[pi - 1];
                    if ((q.kind & (PV_FIELD | PV_STATIC)) || !q.isym) continue;
                    emit_op(vm, OP_THIS);
                    gen_ident_get(CCA, q.isym);
                    if (q.kind & PV_METHOD) { gen_ident_get(CCA, q.ifn); emit_priv(CCA, OP_PRIV_DEFINE, q); }
                    else {
                        if (q.iget) gen_ident_get(CCA, q.iget);
                        else emit_op(vm, OP_UNDEF);
                        if (q.iset) gen_ident_get(CCA, q.iset);
                        else emit_op(vm, OP_UNDEF);
                        emit_priv(CCA, OP_PRIV_ACCESSOR, q);
                    }
                    emit_op(vm, OP_POP);
                }
            for (uint32_t i = 0; i < k.nmembers; i++) {
                jnode pr = cc->nodes[cc->lists[k.members + i]];
                if ((pr.op != PK_FIELD && pr.op != PK_BLOCK) || ((pr.d & NF_STATIC) != 0) != want_static) continue;
                if (pr.b && pr.op != PK_BLOCK) pos_s(vm, v8_pos(cc, pr.b));
                if (pr.op == PK_BLOCK) {
                    emit_op(vm, OP_THIS);
                    emit_op(vm, OP_CLOSURE);
                    emit32(vm, cc->fns[pr.b].id);
                    emit_op(vm, OP_RUN_STATIC);
                    emit_op(vm, OP_POP);
                    continue;
                }
                emit_op(vm, OP_THIS);
                if (pr.d & (NF_COMPUTED | NF_PRIVATE)) gen_ident_get(CCA, pr.s);
                if (!(pr.d & NF_COMPUTED) && pr.b) name_fn(vm, cc, pr.b, cc->nodes[pr.a].s);
                if (pr.b) gen_expr(CCA, pr.b);
                else emit_op(vm, OP_UNDEF);
                if (pr.d & NF_COMPUTED) gen_key_name(vm, cc, pr.b, 0);
                if (pr.d & NF_PRIVATE) emit_priv(CCA, OP_PRIV_DEFINE, cc->privs[pr.c - 1]);
                else emit_atom_ic(vm, OP_DEF_FIELD, pr.d & NF_COMPUTED ? 0 : cc->nodes[pr.a].s);
                emit_op(vm, OP_POP);
            }
            emit_op(vm, OP_RETURN_UNDEF);
        } else if (F.flags & FN_DEFAULT_CTOR) {
            if (F.flags & JF_DERIVED) {
                emit_op(vm, OP_REST);
                emit16(vm, 0);
                emit_op(vm, OP_SUPER_CALL_ARR);
                emit_op(vm, OP_INIT_FIELDS);
                emit_op(vm, OP_POP);
            }
            emit_op(vm, OP_RETURN_UNDEF);
        } else if (cc->completion) gen_eval_body(CCA, cc->nodes[F.body]);
        else {
            jnode b = cc->nodes[F.body];
            gen_statements(CCA, b.a, b.b);
            /* (a derived constructor's this read at the end of its body, where the last place is) */
            if ((F.flags & JF_DERIVED) && vm->pos_cur != vm->pos_last) pos_put(vm);
            emit_op(vm, OP_RETURN_UNDEF);
        }
    }
    vm->funcs[id].nslots = cc->nslots + JS_LEVEL_HOLDS * F.deep;
    vm->funcs[id].code_len = here(vm) - vm->funcs[id].code;
    vm->funcs[id].start = cc->src_base + F.begin;
    vm->funcs[id].infer = F.infer;
    vm->funcs[id].pos = 0;
    if (len(vm->pos) > places) { push(vm->pos, 0); vm->funcs[id].pos = (uint32_t)places + 1; }
}

/* an eval's code that begins with a 'use strict' directive (its first token, as written) */
static int eval_is_strict(const char *src, uint32_t n) {
    uint32_t i = 0;
    for (;;) {
        while (i < n && (src[i] == ' ' || src[i] == '\t' || src[i] == '\n' || src[i] == '\r')) i++;
        if (i + 1 < n && src[i] == '/' && src[i + 1] == '/') { while (i < n && src[i] != '\n') i++; continue; }
        if (i + 1 < n && src[i] == '/' && src[i + 1] == '*') {
            i += 2;
            while (i + 1 < n && !(src[i] == '*' && src[i + 1] == '/')) i++;
            i += 2;
            continue;
        }
        break;
    }
    if (i + 12 > n || (src[i] != '\'' && src[i] != '"') || src[i + 11] != src[i]) return 0;
    return memcmp(src + i + 1, "use strict", 10) == 0;
}

/* V8's early errors of a module's exports, found once it is read (SourceTextModuleDescriptor::Validate): a name exported
   twice (the last that is); then a local name the module does not declare (the first of them by its text) */
typedef struct jxkey { uint32_t name, at; } jxkey;
static int jxkey_cmp(const void *a, const void *b) {
    jxkey x = *(const jxkey *)a, y = *(const jxkey *)b;
    if (x.name != y.name) return x.name < y.name ? -1 : 1;
    return x.at < y.at ? -1 : x.at > y.at;
}
static void mod_export_error(js_vm *vm, js_cc *cc, const char *before, uint32_t name, const char *after) {
    vector<char> m;
    append_range(m, before, strlen(before));
    js_str_to_utf8(vm, name, &m);
    append_range(m, after, strlen(after));
    push(m, 0);
    cc_error(cc, 1, data(m));
}
static void mod_check_exports(js_vm *vm, js_cc *cc) {
    vector<jxkey> v;
    for (size_t i = 0; i < len(cc->mexps); i++) {
        jxkey k = { cc->mexps[i].name, (uint32_t)i };
        if (k.name) push(v, k);
    }
    if (len(v) > 1) qsort(data(v), len(v), sizeof(jxkey), jxkey_cmp);
    uint32_t twice = 0, unknown = 0;
    for (size_t i = 1; i < len(v); i++) if (v[i].name == v[i - 1].name && v[i].at + 1 > twice) twice = v[i].at + 1;
    if (twice) { mod_export_error(vm, cc, "Duplicate export of '", cc->mexps[twice - 1].name, "'"); return; }
    for (size_t i = 0; i < len(cc->mexps); i++) {
        jmexp e = cc->mexps[i];
        if (e.kind == JX_LOCAL && !scope_find(cc, 0, e.local) && (!unknown || js_str_cmp(vm, e.local, unknown) < 0)) unknown = e.local;
    }
    if (unknown) mod_export_error(vm, cc, "Export '", unknown, "' is not defined in module");
}

/* a module's local exports' names to their declarations; an imported name re-exported
   as the import it is */
static void mod_resolve_exports(js_vm *vm, js_cc *cc) {
    mod_check_exports(vm, cc);
    for (size_t i = 0; i < len(cc->mexps) && !cc->err; i++) {
        jmexp e = cc->mexps[i];
        if (e.kind != JX_LOCAL) continue;
        uint32_t found = scope_find(cc, 0, e.local);
        cc->mexps[i].local = found;
        if (cc->decls[found].kind != D_IMPORT) continue;
        for (size_t j = 0; j < len(cc->mimps); j++) {
            if (cc->mimps[j].decl != found) continue;
            cc->mexps[i].kind = JX_INDIRECT;
            cc->mexps[i].req = cc->mimps[j].req;
            cc->mexps[i].import = cc->mimps[j].name;
            cc->mexps[i].local = 0;
        }
    }
}

/* the module's record (vm->mod_compiling) from what its code declared: its requests,
   imports, exports and the cells its linking makes */
static void mod_record(js_vm *vm, js_cc *cc) {
    uint32_t m = vm->mod_compiling;
    vm->modules[m].func = cc->fns[0].id;
    vm->modules[m].nenv = cc->scopes[0].nenv;
    if (cc->fns[0].flags & JF_ASYNC) vm->modules[m].flags |= JMF_TLA;
    vm->modules[m].req = (uint32_t)len(vm->mod_reqs);
    vm->modules[m].nreq = (uint32_t)len(cc->mreqs);
    for (size_t i = 0; i < len(cc->mreqs); i++) { js_modreq r = { cc->mreqs[i], 0 }; push(vm->mod_reqs, r); }
    vm->modules[m].imp = (uint32_t)len(vm->mod_imps);
    vm->modules[m].nimp = (uint32_t)len(cc->mimps);
    for (size_t i = 0; i < len(cc->mimps); i++) {
        jmimp e = cc->mimps[i];
        jdecl x = cc->decls[e.decl];
        js_modimp r = { e.req, e.name, e.name ? x.param : 0, e.name ? 0 : x.envslot };
        push(vm->mod_imps, r);
    }
    vm->modules[m].exp = (uint32_t)len(vm->mod_exps);
    vm->modules[m].nexp = (uint32_t)len(cc->mexps);
    for (size_t i = 0; i < len(cc->mexps); i++) {
        jmexp e = cc->mexps[i];
        js_modexp r = { e.kind, e.name, e.kind == JX_LOCAL ? cc->decls[e.local].envslot : 0, e.req, e.import };
        push(vm->mod_exps, r);
    }
    vm->modules[m].init = (uint32_t)len(vm->mod_inits);
    uint32_t n = 0;
    for (uint32_t d = cc->scopes[0].first; d; d = cc->decls[d].next) {
        jdecl x = cc->decls[d];
        js_modinit r = { x.envslot, JMI_LEXICAL, 0 };
        if (x.kind == D_IMPORT) continue;
        if (x.kind == D_FUNC && x.init) { r.kind = JMI_FUNC; r.func = cc->fns[x.init - 1].id; }
        else if (x.kind == D_VAR || x.kind == D_FUNC) r.kind = JMI_VAR;
        push(vm->mod_inits, r);
        n++;
    }
    vm->modules[m].ninit = n;
}

int js_compile(js_vm *vm, const char *src, size_t n, uint32_t script, int mode, uint32_t *func, vector<char> *err) {
    js_cc ccs;
    memset(&ccs, 0, sizeof ccs);
    js_cc *cc = &ccs;
    cc->likely = 0xFFFFFFFFu;
    uint32_t srcn = (uint32_t)n;
    jnode n0;
    memset(&n0, 0, sizeof n0);
    push(cc->nodes, n0);
    push(cc->lists, 0);
    jdecl d0;
    memset(&d0, 0, sizeof d0);
    push(cc->decls, d0);
    jref r0 = { 0, 0, 0, 0 };
    push(cc->refs, r0);
    kw_intern(vm, cc);
    cc->ev_atom = js_atom_ascii(vm, " ev");
    cc->with_atom = js_atom_ascii(vm, " with");
    cc->default_atom = js_atom_ascii(vm, " default");
    cc->script = script;
    cc->mode = (uint32_t)mode;
    /* the source's place in vm->src, where it goes once compiled: its functions' texts
       and its error sites' expressions are kept there */
    cc->src_base = (uint32_t)len(vm->src);
    size_t sites0 = len(vm->sites);
    pat_name(cc, JSS_NONE, JSS_PLAIN, 0, 0);
    int is_eval = mode >= JS_CC_EVAL && mode != JS_CC_MODULE;
    int strict = is_eval && eval_is_strict(src, srcn);
    if (mode == JS_CC_DIRECT && (vm->eval_sites[vm->eval_site].flags & JS_EVAL_STRICT)) strict = 1;
    /* the script: function 0 in scope 0 (a handler's body: a function of event; a
       strict eval's code: a function, its vars its own) */
    jscope s0 = { 0, 0, ((mode == JS_CC_HANDLER || strict) && mode != JS_CC_DIRECT) || mode == JS_CC_MODULE ? SC_FUNC : SC_SCRIPT, 0, 0, 0, 0, 0, 0 };
    push(cc->scopes, s0);
    jfn f0;
    memset(&f0, 0, sizeof f0);
    f0.flags = (strict ? JF_STRICT : 0) | (mode == JS_CC_HANDLER ? 0 : JF_TOPLEVEL);
    /* a module's code: strict, its this undefined (an arrow's, of none), await allowed
       at its top level (async only when it awaits there) */
    if (mode == JS_CC_MODULE) f0.flags = JF_STRICT | JF_ARROW | JF_ASYNC | JF_TOPLEVEL;
    push(cc->fns, f0);
    cc->cur_fn = 0;
    cc->cur_scope = 0;
    if (mode == JS_CC_DIRECT) {
        /* a direct eval: its caller's environments as synthetic scopes above its own,
           outermost first, each with the bindings the site saw at that depth (the var
           scope's a function scope, which a sloppy eval's vars go to); the code a
           function of them, an arrow's (its this, arguments and super its caller's),
           its own vars its own only when strict */
        js_evalsite es = vm->eval_sites[vm->eval_site];
        uint32_t levels = 0;
        for (uint32_t i = 0; i < es.n; i++) {
            js_evalbind b = vm->eval_binds[es.first + i];
            if (b.depth + 1 > levels) levels = b.depth + 1;
        }
        uint32_t lv[256];
        if (levels > 256) levels = 256;
        for (uint32_t k = levels; k > 0; k--) {
            jscope ls = { cc->cur_scope, 0, SC_BLOCK, 1, 0, 0, 0, 1, 0 };
            push(cc->scopes, ls);
            lv[k - 1] = (uint32_t)(len(cc->scopes) - 1);
            cc->cur_scope = lv[k - 1];
        }
        for (uint32_t i = 0; i < es.n; i++) {
            js_evalbind b = vm->eval_binds[es.first + i];
            if (b.depth >= levels) continue;
            uint32_t ls = lv[b.depth];
            jdecl d;
            memset(&d, 0, sizeof d);
            d.scope = ls;
            d.atom = b.atom;
            d.kind = b.kind;
            d.captured = 1;
            d.envslot = b.slot;
            d.fn = JS_SYNTH_FN;
            push(cc->decls, d);
            uint32_t id = (uint32_t)(len(cc->decls) - 1);
            scope_append(cc, ls, id);
            if (b.kind == D_EV || b.kind == D_WITH) { cc->scopes[ls].dyn = id; cc->ndyn++; }
            if (b.pkind) {
                /* a private name of a class around the site: its record (and its class's, for V8's words), so that the
                   code's references to it are to that class's, not V8's early error */
                jclass k;
                memset(&k, 0, sizeof k);
                k.name = b.pcls;
                push(cc->classes, k);
                jpriv q;
                memset(&q, 0, sizeof q);
                js_str_flatten(vm, b.atom);
                q.name = js_atom(vm, js_str_sub(vm, b.atom, 1, vm->strs[b.atom].len));
                q.cls = (uint32_t)len(cc->classes);
                q.kind = b.pkind - 1;
                q.decl = id;
                q.hidden = b.atom;
                push(cc->privs, q);
                uint32_t pi = (uint32_t)len(cc->privs);
                cc->decls[id].priv = pi;
                cc->classes[q.cls - 1].pfirst = pi;
                cc->classes[q.cls - 1].plast = pi;
            }
            /* the eval vars' level: the caller's function scope */
            if (b.kind == D_EV) cc->scopes[ls].kind = SC_FUNC;
        }
        /* synth marks the caller's function scope that a sloppy eval's vars go to */
        for (uint32_t k = 0; k < levels; k++) if (cc->scopes[lv[k]].kind != SC_FUNC || strict || !(es.flags & JS_EVAL_INFN)) cc->scopes[lv[k]].synth = 0;
        cc->nsynth = levels;
        jscope fsc = { cc->cur_scope, 0, strict ? SC_FUNC : SC_BLOCK, 0, 0, 0, 0, 0, 0 };
        push(cc->scopes, fsc);
        cc->cur_scope = (uint32_t)(len(cc->scopes) - 1);
        cc->fns[0].scope = cc->cur_scope;
        cc->fns[0].flags |= JF_ARROW;
    }
    cc->line = 1;
    cc->tok.type = T_EOF;
    /* a hashbang comment (#! to its line's end) at the very start of a script's, a module's or an eval's source
       (ECMA-262 12.5), not a function's body (the Function constructor's, a handler's) */
    if (mode != JS_CC_FUNCTION && mode != JS_CC_HANDLER && srcn >= 2 && src[0] == '#' && src[1] == '!') {
        uint32_t i = 2;
        while (i < srcn && src[i] != '\n' && src[i] != '\r' &&
               !(i + 2 < srcn && (uint8_t)src[i] == 0xE2 && (uint8_t)src[i + 1] == 0x80 && ((uint8_t)src[i + 2] == 0xA8 || (uint8_t)src[i + 2] == 0xA9)))
            i++;
        cc->pos = i;
    }
    /* an eval's let, const and class its own, in a scope above its var scope */
    uint32_t body_scope = is_eval ? scope_new(cc, SC_EVAL) : 0;
    if (is_eval) cc->cur_scope = body_scope;
    if (mode == JS_CC_HANDLER) {
        uint32_t ev = js_atom_ascii(vm, "event");
        uint32_t d = declare(vm, src, srcn, cc, ev, D_PARAM, 1);
        cc->decls[d].param = 1;
        uint32_t p = node(cc, N_PARAM, 1);
        cc->nodes[p].a = ident_node(vm, src, srcn, cc, ev, 1);
        size_t mark = len(cc->tmp);
        push(cc->tmp, p);
        { jlist tl_ = list_take(cc, mark); cc->fns[0].params = tl_.off; cc->fns[0].nparams = tl_.count; }
        cc->fns[0].nformal = 1;
    }
    lx(vm, src, srcn, cc);
    uint32_t body = node(cc, N_BLOCK, 1);
    {
        uint32_t so = 0, sn = 0;
        p_body(vm, src, srcn, cc, 0, &so, &sn);
        if (!cc->err && cc->tok.type != T_EOF) unexpected(CCA);
        cc->nodes[body].a = so;
        cc->nodes[body].b = sn;
    }
    cc->fns[0].body = body;
    if (mode == JS_CC_DIRECT) cc->fns[0].flags |= JF_LEXCTX;      /* (its site's call its own) */
    cc->nodes[body].c = body_scope;
    if (!cc->err && mode == JS_CC_MODULE) {
        if (!cc->tla) cc->fns[0].flags &= ~(uint32_t)JF_ASYNC;
        mod_resolve_exports(vm, cc);
    }
    if (!cc->err && mode == JS_CC_FUNCTION) {
        /* the Function constructor's source: one statement, the function expression */
        jnode b = cc->nodes[body];
        if (b.b != 1 || cc->nodes[cc->lists[b.a]].k != N_EXPR || cc->nodes[cc->nodes[cc->lists[b.a]].a].k != N_FUNC)
            cc_error(cc, 1, "Single function literal required");
    }
    if (!cc->err) {
        block_fn_vars(cc);
        resolve(cc);
        map_arguments(cc);
        if (mode == JS_CC_MODULE) {
            /* a module's top-level bindings live in its environment, which its importers read */
            for (uint32_t d = cc->scopes[0].first; d; d = cc->decls[d].next)
                if (cc->decls[d].kind != D_IMPORT) cc->decls[d].captured = 1;
            cc->scopes[0].has_env = 1;
        }
        /* every function's record, then each one's code */
        for (size_t f = 0; f < len(cc->fns); f++) {
            js_func jf;
            memset(&jf, 0, sizeof jf);
            jfn F = cc->fns[f];
            jf.nparams = F.nparams;
            jf.name = F.name;
            jf.flags = (F.flags & 0xFFFF) | ((F.flags & FN_FIELDS) ? JF_FIELDS : 0) | ((F.flags & FN_STATIC) ? JF_STATICS : 0) |
                       ((F.flags & FN_BLOCK) ? JF_BLOCK : 0) | ((F.flags & FN_ANONYM) ? JF_ANONYM : 0);
            jf.line = F.line;
            jf.script = script;
            jf.src_len = F.src_end > F.src_start ? F.src_end - F.src_start : 0;
            jf.src_off = jf.src_len ? cc->src_base + F.src_start : 0;
            jf.arity = F.nformal;
            jf.module = mode == JS_CC_MODULE ? vm->mod_compiling : 0;
            push(vm->funcs, jf);
            cc->fns[f].id = (uint32_t)(len(vm->funcs) - 1);
        }
        index_fn_decls(cc);
        for (size_t f = 0; f < len(cc->fns) && !cc->err; f++) gen_function(vm, src, srcn, cc, (uint32_t)f);
        if (!cc->err && mode == JS_CC_MODULE) mod_record(vm, cc);
    }
    if (cc->err) {
        char m[320];
        int k;
        if (cc->too_deep) k = snprintf(m, sizeof m, "RangeError: %s", cc->errmsg);
        else k = snprintf(m, sizeof m, "SyntaxError: %s (line %u)", cc->errmsg, cc->err_line);
        if (k > 0) append_range(err, m, (size_t)k < sizeof m ? (size_t)k : sizeof m - 1);
        memset(&vm->script_next, 0, sizeof vm->script_next);
        js_site z = { 0, 0, 0, 0 };
        resize(vm->sites, sites0, z);
        return 0;
    }
    append_range(vm->src, src, n);
    if (cc->nurl) {
        vm->script_next.url = (uint32_t)len(vm->names);
        append_range(vm->names, src + cc->url, cc->nurl);
    }
    vm->script_next.nurl = cc->nurl;
    js_source_add(vm, cc->src_base, srcn);
    *func = cc->fns[0].id;
    if (getenv("AMB_JS_DUMP")) {
        /* the functions and their code, for the engine's own debugging */
        for (size_t f = 0; f < len(cc->fns); f++) {
            js_func jf = vm->funcs[cc->fns[f].id];
            fprintf(stderr, "func %u (ast %zu): code %u+%u params %u slots %u flags %x\n", cc->fns[f].id, f, jf.code, jf.code_len, jf.nparams, jf.nslots, jf.flags);
            for (uint32_t pc = jf.code; pc < jf.code + jf.code_len; pc++) fprintf(stderr, " %u", (unsigned)vm->code[pc]);
            fprintf(stderr, "\n");
        }
    }
    return 1;
}

/* ---- an error site's expression printed again, as V8's call printer prints it ----
   (src/js/js.h's js_site). The text is parsed again as one expression and printed by V8's
   rules: a name, this and a literal as they are (a string in double quotes); a member
   with its dot ("?." an optional one's), a computed key in brackets but a string's as a
   name; a call's callee, then "(...)"; an operator's operands in parentheses, a chain of
   one operator flat ("(a + b + c)"), numbers folded where V8's parser folds them (-5,
   1 + 2, !0); and "(intermediate value)" for what V8 prints nothing of: a function, an
   object literal's values, a class's members, new's callee, super, a conditional. */

static void pr_put(vector<char> *out, uint32_t *np, const char *s) { append_range(*out, s, strlen(s)); (*np)++; }
static void pr_atom(js_vm *vm, vector<char> *out, uint32_t *np, uint32_t atom) { js_str_to_utf8(vm, atom, out); (*np)++; }
static void pr_number(vector<char> *out, uint32_t *np, double v) {
    char b[64];
    js_num_format(v, b, sizeof b);
    pr_put(out, np, b);
}

static const char *pr_op(uint32_t op) {
    switch (op) {
    case P_PLUS: return "+";
    case P_MINUS: return "-";
    case P_STAR: return "*";
    case P_SLASH: return "/";
    case P_PERCENT: return "%";
    case P_POW: return "**";
    case P_SHL: return "<<";
    case P_SAR: return ">>";
    case P_SHR: return ">>>";
    case P_AMP: return "&";
    case P_PIPE: return "|";
    case P_CARET: return "^";
    case P_AND: return "&&";
    case P_OR: return "||";
    case P_NULLISH: return "??";
    case P_EQ: return "==";
    case P_NE: return "!=";
    case P_SEQ: return "===";
    case P_SNE: return "!==";
    case P_LT: return "<";
    case P_GT: return ">";
    case P_LE: return "<=";
    case P_GE: return ">=";
    case P_INSTANCEOF: return "instanceof";
    case P_IN: return "in";
    default: return ",";
    }
}
/* the operators V8 makes one n-ary operation of: a chain of one printed flat */
static int pr_nary(uint32_t op) {
    return op == P_NULLISH || op == P_OR || op == P_AND || op == P_PIPE || op == P_CARET || op == P_AMP || op == P_SHL || op == P_SAR ||
           op == P_SHR || op == P_PLUS || op == P_MINUS || op == P_STAR || op == P_SLASH || op == P_PERCENT;
}
/* a key that is a string literal, which V8 prints as a name: its string, else 0 */
static uint32_t pr_str_key(js_cc *cc, uint32_t n) { return cc->nodes[n].k == N_STR ? cc->nodes[n].s : 0; }

static void pr_find(js_vm *vm, js_cc *cc, uint32_t n, int print, vector<char> *out, uint32_t *np);

static void pr_visit(js_vm *vm, js_cc *cc, uint32_t n, vector<char> *out, uint32_t *np) {
    jnode e = cc->nodes[n];
    if ((e.k == N_CALL || e.k == N_NEW || e.k == N_SUPER_CALL) && v8_pos(cc, n) == cc->pr_place) cc->pr_call = 1;
    switch (e.k) {
    case N_IDENT: pr_atom(vm, out, np, e.s); return;
    case N_THIS: pr_put(out, np, "this"); return;
    case N_NEW_TARGET: pr_put(out, np, ".new.target"); return;
    case N_NUM:
        if (e.op == 0) pr_number(out, np, e.num);
        else if (e.op == 1) pr_put(out, np, "null");
        else if (e.op == 2) pr_put(out, np, "true");
        else if (e.op == 3) pr_put(out, np, "false");
        return;                                           /* a BigInt's: none */
    case N_STR: pr_put(out, np, "\""); pr_atom(vm, out, np, e.s); pr_put(out, np, "\""); return;
    case N_TEMPLATE: {
        if (e.op == 1) return;                            /* a tag's strings: none */
        for (uint32_t i = 1; i < e.b; i += 2) pr_find(vm, cc, cc->lists[e.a + i], 1, out, np);
        return;
    }
    case N_REGEX: {
        /* its flags in V8's order */
        pr_put(out, np, "/");
        pr_atom(vm, out, np, e.s);
        pr_put(out, np, "/");
        vector<char> fl;
        js_str_to_utf8(vm, e.a, &fl);
        const char *order = "dgilmsuvy";
        for (const char *q = order; *q; q++)
            for (size_t i = 0; i < len(fl); i++)
                if (fl[i] == *q) { char b[2] = { *q, 0 }; pr_put(out, np, b); break; }
        return;
    }
    case N_ARRAY:
        pr_put(out, np, "[");
        for (uint32_t i = 0; i < e.b; i++) {
            uint32_t el = cc->lists[e.a + i];
            if (i) pr_put(out, np, ",");
            if (cc->nodes[el].k == N_SPREAD) { pr_put(out, np, "(..."); pr_find(vm, cc, cc->nodes[el].a, 1, out, np); pr_put(out, np, ")"); }
            else pr_find(vm, cc, el, 1, out, np);
        }
        pr_put(out, np, "]");
        return;
    case N_OBJECT:
        pr_put(out, np, "{");
        for (uint32_t i = 0; i < e.b; i++) pr_find(vm, cc, cc->lists[e.a + i], 0, out, np);
        pr_put(out, np, "}");
        return;
    case N_FUNC: {
        /* each statement of its body an intermediate value (a concise arrow's one), and before them what reads parameters
           that are not simple and a generator's first yield; an async function's body is one statement in node's V8 */
        jfn f = cc->fns[e.a];
        uint32_t k = f.flags & JF_NONSIMPLE ? 1 : 0;
        if ((f.flags & JF_ASYNC) && !vm->host) k++;
        else {
            if (f.flags & JF_GENERATOR) k++;
            if (f.flags & FN_EXPR) k++;
            else if (f.body) {
                jnode b = cc->nodes[f.body];
                for (uint32_t i = 0; i < b.b; i++) {
                    uint32_t bk = cc->nodes[cc->lists[b.a + i]].k;
                    if (bk != N_FUNCDECL && bk != N_EMPTY) k++;
                }
            }
        }
        for (uint32_t i = 0; i < k; i++) pr_put(out, np, "(intermediate value)");
        return;
    }
    case N_CLASS: {
        jclass c = cc->classes[e.a];
        if (c.extends) pr_find(vm, cc, c.extends, 0, out, np);
        for (uint32_t i = 0; i < c.nmembers; i++) pr_put(out, np, "(intermediate value)");
        return;
    }
    case N_UNARY: {
        const char *o = e.op == 1000 ? "typeof " : e.op == 1001 ? "void " : e.op == 1002 ? "delete " : e.op == P_MINUS ? "-" :
                        e.op == P_PLUS ? "+" : e.op == P_BANG ? "!" : "~";
        pr_put(out, np, "(");
        pr_put(out, np, o);
        pr_find(vm, cc, e.a, 1, out, np);
        pr_put(out, np, ")");
        return;
    }
    case N_UPDATE: {
        const char *o = e.op == P_INC ? "++" : "--";
        pr_put(out, np, "(");
        if (e.d & NF_PREFIX) pr_put(out, np, o);
        pr_find(vm, cc, e.a, 1, out, np);
        if (!(e.d & NF_PREFIX)) pr_put(out, np, o);
        pr_put(out, np, ")");
        return;
    }
    case N_BINARY: case N_LOGICAL: case N_SEQ: {
        uint32_t op = e.k == N_SEQ ? 0 : e.op;
        /* (pr_op's text not kept in a local: toolchain/REPORT.md, finding 15) */
        if (e.k != N_SEQ && !pr_nary(op)) {
            pr_put(out, np, "(");
            pr_find(vm, cc, e.a, 1, out, np);
            pr_put(out, np, " ");
            pr_put(out, np, pr_op(op));
            pr_put(out, np, " ");
            pr_find(vm, cc, e.b, 1, out, np);
            pr_put(out, np, ")");
            return;
        }
        /* the chain down its left: one flat operation, as V8's parser makes it */
        vector<uint32_t> items;
        push(items, e.b);
        uint32_t x = e.a;
        while (cc->nodes[x].k == e.k && (e.k == N_SEQ || cc->nodes[x].op == e.op)) {
            push(items, cc->nodes[x].b);
            x = cc->nodes[x].a;
        }
        push(items, x);
        pr_put(out, np, "(");
        for (size_t i = len(items); i-- > 0;) {
            pr_find(vm, cc, items[i], 1, out, np);
            if (i) { pr_put(out, np, " "); pr_put(out, np, pr_op(op)); pr_put(out, np, " "); }
        }
        pr_put(out, np, ")");
        return;
    }
    case N_COND:
        pr_find(vm, cc, e.a, 0, out, np);
        pr_find(vm, cc, e.b, 0, out, np);
        pr_find(vm, cc, e.c, 0, out, np);
        return;
    case N_ASSIGN: pr_find(vm, cc, e.a, 1, out, np); return;
    case N_MEMBER: {
        pr_find(vm, cc, e.a, 1, out, np);
        uint32_t s = (e.op & NF_COMPUTED) && !(e.op & NF_PRIVATE) ? pr_str_key(cc, e.b) : e.s;
        if (e.op & NF_PRIVATE) {
            /* (a private name V8's key is a variable) */
            pr_put(out, np, (e.op & NF_OPTIONAL) ? "?.[" : "[");
            pr_atom(vm, out, np, s);
            pr_put(out, np, "]");
            return;
        }
        if (s) {
            if (e.op & NF_OPTIONAL) pr_put(out, np, "?");
            pr_put(out, np, ".");
            pr_atom(vm, out, np, s);
            return;
        }
        pr_put(out, np, (e.op & NF_OPTIONAL) ? "?.[" : "[");
        pr_find(vm, cc, e.b, 1, out, np);
        pr_put(out, np, "]");
        return;
    }
    case N_SUPER_MEMBER: {
        /* super itself prints nothing */
        pr_put(out, np, "(intermediate value)");
        uint32_t s = (e.op & NF_COMPUTED) ? pr_str_key(cc, e.b) : e.s;
        if (s) { pr_put(out, np, "."); pr_atom(vm, out, np, s); return; }
        pr_put(out, np, "[");
        pr_find(vm, cc, e.b, 1, out, np);
        pr_put(out, np, "]");
        return;
    }
    case N_CALL: pr_find(vm, cc, e.a, 1, out, np); if (!cc->pr_bare) pr_put(out, np, "(...)"); return;
    case N_SUPER_CALL: pr_put(out, np, "super"); if (!cc->pr_bare) pr_put(out, np, "(...)"); return;
    case N_NEW: pr_find(vm, cc, e.a, (int)cc->pr_bare, out, np); return;
    case N_PATTERN_ARR:
        pr_put(out, np, "[");
        for (uint32_t i = 0; i < e.b; i++) {
            jnode el = cc->nodes[cc->lists[e.a + i]];
            if (i) pr_put(out, np, ",");
            if (el.op & NF_REST) pr_put(out, np, "(...");
            if (el.a) pr_find(vm, cc, el.a, 1, out, np);
            if (el.op & NF_REST) pr_put(out, np, ")");
        }
        pr_put(out, np, "]");
        return;
    case N_PATTERN_OBJ:
        pr_put(out, np, "{");
        for (uint32_t i = 0; i < e.b; i++) pr_put(out, np, "(intermediate value)");
        pr_put(out, np, "}");
        return;
    case N_SPREAD: pr_put(out, np, "(..."); pr_find(vm, cc, e.a, 1, out, np); pr_put(out, np, ")"); return;
    case N_YIELD: case N_AWAIT: case N_CHAIN: pr_find(vm, cc, e.a, 0, out, np); return;
    case N_IMPORT_CALL:
        pr_put(out, np, "ImportCall(");
        pr_find(vm, cc, e.a, 1, out, np);
        if (e.b) { pr_put(out, np, ", "); pr_find(vm, cc, e.b, 1, out, np); }
        pr_put(out, np, ")");
        return;
    default: return;
    }
}

/* V8's Find: printed, when asked and something prints, else "(intermediate value)" */
static void pr_find(js_vm *vm, js_cc *cc, uint32_t n, int print, vector<char> *out, uint32_t *np) {
    if (print && n && cc->depth < JS_NEST_MAX) {
        uint32_t k = *np;
        cc->depth++;
        pr_visit(vm, cc, n, out, np);
        cc->depth--;
        if (*np != k) return;
    }
    pr_put(out, np, "(intermediate value)");
}

int js_site_text(js_vm *vm, js_site s, vector<char> *out) {
    if (!s.end || s.end <= s.start || (size_t)s.end > len(vm->src)) return 0;
    vector<char> text;
    append_range(text, data(vm->src) + s.start, s.end - s.start);
    js_cc ccs;
    memset(&ccs, 0, sizeof ccs);
    js_cc *cc = &ccs;
    cc->likely = 0xFFFFFFFFu;
    cc->mode = JS_CC_SITE;
    uint32_t sk = s.kind & JSS_KIND;
    int callee = !(s.kind & JSS_ITERATED) && (sk == JSS_CALL || sk == JSS_NEW || (s.kind & JSS_CALLED));
    cc->pr_bare = (s.kind & (JSS_ITERATED | JSS_AWAITED)) == JSS_ITERATED;
    const char *src = data(text);
    uint32_t srcn = (uint32_t)len(text);
    /* read as the code it stands in reads (yield and await operators there), with no scopes */
    jnode n0;
    memset(&n0, 0, sizeof n0);
    push(cc->nodes, n0);
    push(cc->lists, 0);
    jdecl d0;
    memset(&d0, 0, sizeof d0);
    push(cc->decls, d0);
    jref r0 = { 0, 0, 0, 0 };
    push(cc->refs, r0);
    kw_intern(vm, cc);
    jscope s0 = { 0, 0, SC_FUNC, 0, 0, 0, 0, 0, 0 };
    push(cc->scopes, s0);
    jfn f0;
    memset(&f0, 0, sizeof f0);
    f0.flags = ((s.kind & JSS_GENERATOR) ? JF_GENERATOR : 0) | ((s.kind & JSS_ASYNC) ? JF_ASYNC : 0);
    push(cc->fns, f0);
    pat_name(cc, JSS_NONE, JSS_PLAIN, 0, 0);
    cc->line = 1;
    cc->tok.type = T_EOF;
    lx(vm, src, srcn, cc);
    uint32_t e = p_expr(vm, src, srcn, cc, 0);
    if (cc->err || cc->tok.type != T_EOF || !e) return 0;
    /* a callee in an optional chain, which V8 prints as it goes through the chain; a chain as a whole it says nothing of */
    if (callee && cc->nodes[e].k == N_CHAIN && !paren_is(cc, e)) e = cc->nodes[e].a;
    uint32_t np = 0;
    size_t n0len = len(*out);
    cc->depth = 0;
    cc->pr_place = (s.kind & JSS_ITERATED) && cc->nodes[e].k != N_CHAIN ? v8_pos(cc, e) : 0xFFFFFFFFu;
    pr_find(vm, cc, e, 1, out, &np);
    if (len(*out) <= n0len) return 0;
    return cc->pr_call ? 2 : 1;
}
