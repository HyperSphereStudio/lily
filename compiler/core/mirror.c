/* The structs of the compiler, for programs in Lily: the syntax tree, the words of a source, and Core.

   `use compiler` gives a program the types Node, Tok, Type, Function, Instr and so on, with the names and fields that they have here. Nobody
   writes those types in Lily. This file does, from the tables below, when a program first asks for them: STRUCT names a struct, and for each
   field the C compiler itself says of which type it is, so a field can't be one thing here and another thing there. tests/compiler.py
   looks whether a struct got a field that is missing here.

   The values go over as two lists, one of whole numbers and one of texts, which the functions written here put together again. A pointer
   becomes the number of what it points to, so what is shared stays shared, and circles stay circles. It is a copy: a program may change
   it as it likes, and the compiler keeps its own. */
#include "compile.h"
#include "system.h"
#include <stddef.h>
#include <string.h>

/* ---- what there is */
#define KINDS(X) X(NodeKind) X(TokKind) X(TypeKind) X(AtomKind) X(InstrKind) X(Op)
typedef enum { NUMBER, BIG, TRUTH, REAL_NUMBER, WORDS, KIND, LINK, INSIDE, NEVER } Form;
typedef struct {
    const char *name;
    Form form;
    const char *of;                                       /* a kind or a struct */
    size_t at, count, step;                               /* count: where the number of them is, for a list. step: how far apart they are */
    bool list, gaps, wide;                                /* gaps: some of them may be missing. wide: the count is a long long */
} Field;
typedef struct { const char *name; const Field *field; size_t size; } Struct;

#define STRUCTS(X) X(Node) X(Tok) X(Type) X(Value) X(Atom) X(Data) X(Param) X(Step) X(Instr) X(Block) X(Function) X(Core)
typedef struct Step Step;
#define NAMES(T) T *: #T, T **: #T, const T *: #T, const T **: #T
#define ABOUT(x) _Generic((x), NAMES(Node), NAMES(Type), NAMES(Value), NAMES(Atom), NAMES(Data), NAMES(Param), NAMES(Step), NAMES(Instr), NAMES(Block), NAMES(Function), NAMES(Core), default: NULL)
#define FORM(x) _Generic((x), int: NUMBER, long: sizeof(long) == 8 ? BIG : NUMBER, long long: BIG, bool: TRUTH, double: REAL_NUMBER, const char *: WORDS, char *: WORDS, const char **: WORDS, \
    Node *: LINK, const Node *: LINK, Type *: LINK, Value *: LINK, Data *: LINK, Instr *: LINK, Block *: LINK, Function *: LINK, \
    Node **: LINK, Type **: LINK, Value **: LINK, Data **: LINK, Instr **: LINK, Block **: LINK, Function **: LINK, \
    Atom *: INSIDE, Param *: INSIDE, Step *: INSIDE, int *: NUMBER, default: NEVER)
#define IN(S, f) (((S *)0)->f)
#define ONE(S, f) {.name = #f, .form = FORM(IN(S, f)), .of = ABOUT(IN(S, f)), .at = offsetof(S, f)}
#define ENUM(S, f, K) {.name = #f, .form = sizeof IN(S, f) == sizeof(K) ? KIND : NEVER, .of = #K, .at = offsetof(S, f)}
#define MANY(S, f, n) {.name = #f, .form = FORM(IN(S, f)), .of = ABOUT(IN(S, f)), .at = offsetof(S, f), .count = offsetof(S, n), .step = sizeof *IN(S, f), .list = true, .wide = sizeof IN(S, n) == 8}
#define SOME(S, f, n) {.name = #f, .form = FORM(IN(S, f)), .of = ABOUT(IN(S, f)), .at = offsetof(S, f), .count = offsetof(S, n), .step = sizeof *IN(S, f), .list = true, .gaps = true}
#define END {.name = NULL}
static const Field Node_fields[] = {ENUM(Node, kind, NodeKind), ONE(Node, line), ONE(Node, col), ONE(Node, text), MANY(Node, kid, n), END};
static const Field Tok_fields[] = {ENUM(Tok, kind, TokKind), ONE(Tok, text), ONE(Tok, line), ONE(Tok, col), ONE(Tok, wide), END};
static const Field Type_fields[] = {ENUM(Type, kind, TypeKind), ONE(Type, name), ONE(Type, elem), MANY(Type, field, nfield), MANY(Type, ftype, nfield), ONE(Type, named), ONE(Type, mutable),
    ONE(Type, rules), ONE(Type, def), MANY(Type, arg, narg), ONE(Type, calls), ONE(Type, words), ONE(Type, tuple), ONE(Type, counts), ONE(Type, count), END};
static const Field Value_fields[] = {ONE(Value, name), ONE(Value, type), ONE(Value, id), ONE(Value, var), ONE(Value, element), ONE(Value, lent), END};
static const Field Atom_fields[] = {ENUM(Atom, kind, AtomKind), ONE(Atom, type), ONE(Atom, v), ONE(Atom, i), ONE(Atom, big), ONE(Atom, f), ONE(Atom, b), ONE(Atom, text), END};
static const Field Data_fields[] = {ONE(Data, type), ONE(Data, i), ONE(Data, f), ONE(Data, text), ONE(Data, n), ONE(Data, which), END};
static const Field Param_fields[] = {ONE(Param, v), ONE(Param, size), ONE(Param, fixed), END};
static const Field Step_fields[] = {MANY(Step, path, npath), END};
static const Field Instr_fields[] = {ENUM(Instr, kind, InstrKind), ENUM(Instr, op, Op), ONE(Instr, line), ONE(Instr, out), ONE(Instr, type), MANY(Instr, arg, narg), MANY(Instr, path, npath),
    ONE(Instr, callee), ONE(Instr, yes), ONE(Instr, no), SOME(Instr, arm, narm), SOME(Instr, bind, narm), ONE(Instr, to), ONE(Instr, slot), ONE(Instr, data), MANY(Instr, where, nwhere), ONE(Instr, text), END};
static const Field Block_fields[] = {MANY(Block, at, n), END};
static const Field Function_fields[] = {ONE(Function, name), ONE(Function, called), ONE(Function, file), ONE(Function, line), MANY(Function, param, nparam), ONE(Function, ret), ONE(Function, result),
    MANY(Function, where, nwhere), ONE(Function, body), ONE(Function, library), ONE(Function, symbol), ONE(Function, before_dots), ONE(Function, done), ONE(Function, proven), ONE(Function, exported),
    ONE(Function, shared), ONE(Function, away), ONE(Function, deep), ONE(Function, early), END};
static const Field Core_fields[] = {MANY(Core, fn, nfn), MANY(Core, structs, nstruct), ONE(Core, entry), END};
enum {
#define X(S) S##_number,
    STRUCTS(X)
#undef X
    NSTRUCT
};
static const Struct structs[] = {
#define X(S) {#S, S##_fields, sizeof(S)},
    STRUCTS(X)
#undef X
};
static int struct_number(const char *name) {
    for (int i = 0; name && i < NSTRUCT; i++)
        if (!strcmp(structs[i].name, name)) return i;
    return -1;
}

/* ---- the names of the kinds. Without a default, the C compiler says if one is missing */
#define C(x) case x: return #x;
static const char *NodeKind_name(NodeKind k) {
    switch (k) {
#define X(a, b) C(N_##a)
    NODE_KINDS(X)
#undef X
    case N_COUNT: break;
    }
    return NULL;
}
static const char *TokKind_name(TokKind k) {
    switch (k) {
    C(K_NAME) C(K_WORD) C(K_NUM) C(K_STR) C(K_OP) C(K_NL) C(K_INDENT) C(K_DEDENT)
    C(K_GAP) C(K_ROW) C(K_EOF)
    }
    return NULL;
}
static const char *TypeKind_name(TypeKind k) {
    switch (k) {
    C(T_I2) C(T_I4) C(T_I8) C(T_I16) C(T_I32) C(T_I64) C(T_U2) C(T_U4)
    C(T_U8) C(T_U16) C(T_U32) C(T_U64) C(T_F32) C(T_F64) C(T_BOOL) C(T_WORDS)
    C(T_NOTHING) C(T_ARRAY) C(T_STRUCT) C(T_CHOICE)
    }
    return NULL;
}
static const char *AtomKind_name(AtomKind k) {
    switch (k) {
    C(A_VALUE) C(A_INT) C(A_FLOAT) C(A_BOOL) C(A_TEXT)
    }
    return NULL;
}
static const char *InstrKind_name(InstrKind k) {
    switch (k) {
    C(I_LET) C(I_SET) C(I_SETFIELD) C(I_STORE) C(I_ADD) C(I_SHORTEN) C(I_IF) C(I_LOOP)
    C(I_BREAK) C(I_CONTINUE) C(I_RETURN) C(I_BLOCK) C(I_LEAVE) C(I_MATCH) C(I_CALL) C(I_WRITE)
    C(I_CHECK) C(I_GATHER) C(I_TRAIL) C(I_DIVERT) C(I_STOP) C(I_NAMES)
    }
    return NULL;
}
static const char *const op_names[] = {
#define X(a, b) "O_" #a,
    OPS(X)
#undef X
};
static const char *Op_name(Op k) { return (size_t)k < sizeof op_names / sizeof *op_names ? op_names[k] : NULL; }

/* ---- the same in Lily */
static void kinds(Buf *b) {
#define X(K) \
    buf_fmt(b, "public type " #K ":\n    number: Int\n"); \
    for (int i = 0; K##_name((K)i); i++) buf_fmt(b, "public %s = " #K "(%d)\n", K##_name((K)i), i); \
    buf_fmt(b, "names" #K " = ["); \
    for (int i = 0; K##_name((K)i); i++) buf_fmt(b, "%s\"%s\"", i ? ", " : "", K##_name((K)i)); \
    buf_fmt(b, "]\nextend show(k: " #K "): write(names" #K "[k.number])\n");
    KINDS(X)
#undef X
}
static const char *name_of(const Field *f) { /* type, var and where are words of Lily, and get a _ */
    static char name[64];
    snprintf(name, sizeof name, "%s%s", f->name, ly_is_word(f->name) ? "_" : "");
    return name;
}
static const char *lower_name(const Struct *s, char out[40]) {
    snprintf(out, 40, "all%s", s->name);
    return out;
}
void mirror_types(Buf *b) { /* goes behind library/compiler.lil */
    char of[40];
    buf_fmt(b, "\n# ---- written by core/mirror.c, from the structs of the compiler in C\n");
    kinds(b);
    for (int i = 0; i < NSTRUCT; i++) {
        buf_fmt(b, "public mutable type %s:\n", structs[i].name);
        for (const Field *f = structs[i].field; f->name; f++) {
            static const char *const plain[] = {"Int", "Int", "Bool", "Real", "Text"}, *const start[] = {"0", "0", "false", "0.0", "\"\""};
            const char *type = f->form <= WORDS ? plain[f->form] : f->of;
            if (f->list) buf_fmt(b, "    %s: Array[%s%s] = []\n", name_of(f), type, f->gaps ? "?" : "");
            else if (f->form == LINK) buf_fmt(b, "    %s: %s? = none\n", name_of(f), type);
            else if (f->form == KIND) buf_fmt(b, "    %s: %s = %s(0)\n", name_of(f), type, type);
            else buf_fmt(b, "    %s: %s = %s\n", name_of(f), type, start[f->form]);
        }
    }
    buf_fmt(b, "mutable type Everything:\n");
    for (int i = 0; i < NSTRUCT; i++) buf_fmt(b, "    %s: Array[%s]\n", lower_name(&structs[i], of), structs[i].name);
    buf_fmt(b, "together(r: Parts) -> Everything:\n    e = Everything(");
    for (int i = 0; i < NSTRUCT; i++) buf_fmt(b, "%sfor i in 0..<next(r): %s()", i ? ", " : "", structs[i].name);
    buf_fmt(b, ")\n");
    for (int i = 0; i < NSTRUCT; i++) {
        buf_fmt(b, "    for x in e.%s:\n", lower_name(&structs[i], of));
        for (const Field *f = structs[i].field; f->name; f++) {
            char one[120];
            const int k = struct_number(f->of);
            if (f->form == LINK && (!f->list || f->gaps)) snprintf(one, sizeof one, "linked(e.%s, next(r))", lower_name(&structs[k], of));
            else if (f->form == LINK || f->form == INSIDE) snprintf(one, sizeof one, "e.%s[next(r) - 1]", lower_name(&structs[k], of));
            else if (f->form == KIND) snprintf(one, sizeof one, "%s(next(r))", f->of);
            else snprintf(one, sizeof one, f->form == TRUTH ? "next(r) == 1" : f->form == WORDS ? "r.texts[next(r)]" : f->form == REAL_NUMBER ? "read(Real, r.texts[next(r)]) catch 0.0" : "next(r)");
            if (f->list) buf_fmt(b, "        x.%s = for i in 0..<next(r): %s\n", name_of(f), one);
            else buf_fmt(b, "        x.%s = %s\n", name_of(f), one);
        }
    }
    buf_fmt(b, "    e\n");
}

/* ---- values on their way */
typedef struct { const void *at; int number; } Met;
typedef struct {
    Arena *a;
    struct Seen { const void **at; int n, cap; Met *met; size_t room; } seen[NSTRUCT + 1];      /* the last one is for texts */
    Buf numbers, texts;
} Mirror;
static int met(Mirror *m, int kind, const void *p) { /* its number, from 1 on. What is new gets in line */
    struct Seen *s = &m->seen[kind];
    if (!p) return 0;
    if ((size_t)s->n * 2 >= s->room) {
        const size_t room = s->room ? s->room * 2 : 256;
        Met *more = arena_get(m->a, room * sizeof *more);
        for (size_t i = 0; i < s->room; i++)
            if (s->met[i].at) {
                size_t k = ((uintptr_t)s->met[i].at >> 3) * 0x9E3779B97F4A7C15u >> 20 & (room - 1);
                while (more[k].at) k = (k + 1) & (room - 1);
                more[k] = s->met[i];
            }
        s->met = more;
        s->room = room;
    }
    size_t k = ((uintptr_t)p >> 3) * 0x9E3779B97F4A7C15u >> 20 & (s->room - 1);
    for (; s->met[k].at; k = (k + 1) & (s->room - 1))
        if (s->met[k].at == p) return s->met[k].number;
    PUSH(m->a, s->at, s->n, s->cap, p);
    s->met[k] = (Met){p, s->n};
    return s->n;
}
static void value(Mirror *m, Buf *b, const Field *f, const char *at) {
    switch (f->form) {
    case NUMBER: buf_fmt(b, "%d ", *(const int *)at); break;
    case BIG: buf_fmt(b, "%lld ", (long long)*(const int64_t *)at); break;
    case TRUTH: buf_fmt(b, "%d ", *(const bool *)at); break;
    case REAL_NUMBER: buf_fmt(b, "%d ", met(m, NSTRUCT, arena_fmt(m->a, "%.17g", *(const double *)at))); break;
    case WORDS: {
        const char *s = *(const char *const *)at;
        buf_fmt(b, "%d ", s && *s ? met(m, NSTRUCT, s) : 0);
        break;
    }
    case KIND: buf_fmt(b, "%d ", *(const int *)at); break;
    case LINK: buf_fmt(b, "%d ", met(m, struct_number(f->of), *(const void *const *)at)); break;
    case INSIDE: buf_fmt(b, "%d ", met(m, struct_number(f->of), at)); break;
    case NEVER: break;
    }
}
static void gather(Mirror *m, int kind, const void *first, int n, Buf *to) { /* everything that can be reached from there */
    Buf of[NSTRUCT] = {0};
    int done[NSTRUCT] = {0};
    for (int i = 0; i < n; i++) met(m, kind, (const char *)first + (size_t)i * structs[kind].size);
    for (bool more = true; more;) {
        more = false;
        for (int k = 0; k < NSTRUCT; k++)
            for (; done[k] < m->seen[k].n; done[k]++, more = true) {
                const char *it = m->seen[k].at[done[k]];
                for (const Field *f = structs[k].field; f->name; f++) {
                    if (!f->list) {
                        value(m, &of[k], f, it + f->at);
                        continue;
                    }
                    const char *list = *(const char *const *)(const void *)(it + f->at);
                    const long long many = !list ? 0 : f->wide ? *(const long long *)(const void *)(it + f->count) : *(const int *)(const void *)(it + f->count);
                    buf_fmt(&of[k], "%lld ", many);
                    for (long long i = 0; i < many; i++) value(m, &of[k], f, list + (size_t)i * f->step);
                }
            }
    }
    for (int k = 0; k < NSTRUCT; k++) buf_fmt(to, "%d ", m->seen[k].n);
    for (int k = 0; k < NSTRUCT; k++) {
        if (of[k].len) buf_add(to, of[k].data, of[k].len);
        buf_free(&of[k]);
    }
    buf_fmt(to, "\n"); /* then the texts, with a 1 behind each. A 1 in one of them goes as 2 3, and a 2 as 2 4 */
    for (int i = 0; i < m->seen[NSTRUCT].n; i++) {
        for (const char *s = m->seen[NSTRUCT].at[i]; *s; s++)
            if (*s == 1 || *s == 2) buf_fmt(to, "%c%c", 2, *s + 2);
            else buf_add(to, s, 1);
        buf_fmt(to, "%c", 1);
    }
}
/* what: tree, words, or core. The answer is F and the value, or R and why not */
char mirror_ask(Core *by, const char *what, const char *file, const char *text, Buf *out, Buf *why) {
    Program own = {0}, *const w = &own;
    Source *const s = !strcmp(what, "core") ? source_read(file, text, strlen(text), why) : NULL;
    if (!strcmp(what, "core") && !s) return 'R';
    if (s) program_share(w, s, by->context->target, by->runner);
    else program_begin(w, file, text, strlen(text), by->runner);
    if (s) source_leave(s);
    w->core.host = by->host;
    Arena *const room = arena_new();
    Mirror m = {.a = room};
    char how = 'F';
    if (setjmp(w->ly.escape)) {
        ly_tell(&w->ly, why);
        how = 'R';
    } else if (s) {
        w->core.whole = true;
        program_compile(w);
        gather(&m, Core_number, &w->core, 1, out);
    } else if (!strcmp(what, "tree")) gather(&m, Node_number, ly_parse(&w->ly, text, strlen(text)), 1, out);
    else {
        int n;
        w->ly.scratch = arena_new();
        const Tok *t = ly_lex(&w->ly, text, strlen(text), 1, ly_is_brief(file), &n);
        gather(&m, Tok_number, t, n, out);
        arena_free(w->ly.scratch);
        w->ly.scratch = NULL;
    }
    arena_free(room);
    program_end(w);
    return how;
}
