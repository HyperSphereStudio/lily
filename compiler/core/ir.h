/* Core, Lily's own IR. This file is the whole of it.

   source --lex, parse--> syntax tree --lower--> Core --check--> Core that may be trusted --> a module runs it or writes it out

   Core is small, typed and structured: one operation per instruction, every value has a type, and blocks nest as they do in the
   source. Printed, it is valid Lily (`lily core FILE` shows it), so it can be read, edited and compiled again:

       area(w: f64, h: f64) -> f64:             a Function
           _1: f64 = f64.mul(w, h)              an Instr: I_LET, with the operation O_MUL on two Atoms. It makes the Value _1
           return _1                            an Instr: I_RETURN

   From large to small: Core (compile.h) holds Functions, a Function has a Block, a Block has Instrs, an Instr uses Atoms.

   ir.c prints it. check.c checks it, and shares no code with lower.c, which makes it. A module that does something with Core
   needs this header, and compile.h to get at it. */
#ifndef LILY_IR_H
#define LILY_IR_H
#include "syntax.h"
#include "target.h"

/* ---- types. Two types are the same if they are the same address. */
typedef enum {
    T_I2, T_I4, T_I8, T_I16, T_I32, T_I64,                /* whole numbers. Int is i64, or i32 on small machines */
    T_U2, T_U4, T_U8, T_U16, T_U32, T_U64,                /* the same without a sign, in the same order: see type_bits */
    T_F32, T_F64,                                         /* real numbers. Real is f64, or f32 there; see target.h */
    T_BOOL,
    T_WORDS,                                              /* only the place of Text in ly_type; its kind is T_ARRAY */
    T_NOTHING,                                            /* what a function gives that gives nothing */
    T_ARRAY,                                              /* a list of elem */
    T_STRUCT,                                             /* fields, one after the other. With `mutable`, a thing that everyone who has it shares */
    T_CHOICE                                              /* one of several types. This is also how a function can fail */
} TypeKind;
typedef struct Type Type;
struct Type {
    TypeKind kind;
    const char *name;                                     /* as written in Core, e.g. i32 or Dual[f64] */
    /* a list */
    Type *elem;                                           /* what is in it */
    Type *array_of;                                       /* the list of this type, once somebody has asked for it */
    /* a struct has fields; a choice has the types it can be, in ftype */
    int nfield, id;
    const char **field;
    Type **ftype;
    bool named;                                           /* a choice with a name, such as Figure. Without one it is a result: first what
                                                             was asked for, then the ways it can go wrong */
    bool *boxed, loops;                                   /* boxed: this field leads back to the type itself, so it is kept as a list of
                                                             one. loops: there is such a field, or a list that does the same */
    bool mutable;                                         /* a struct that can change: a value of it is where the fields are, like a list */
    bool rules;                                           /* its fields have conditions, as in value: Int where value > 0 */
    Node *def; Type **arg; int narg;                      /* where a struct came from: Pair[Int, Text] is Pair with two types */
    void *home;                                           /* the file that made it */
    /* special ones */
    const char *calls;                                    /* the value is a function: which one */
    struct Arrow *arrow;                                  /* a value that is some function with this signature, as Int -> Bool: a choice of
                                                             every function that was ever put into one. Each is kept as a list of one */
    struct Layout *layout;                                /* where C keeps its fields, once somebody has asked; see layout.c */
    bool stands;                                          /* a made-up type that stands for any T while a general function is checked */
    /* remembered */
    int cells;                                            /* how many cells the interpreter needs for one; 0 until somebody asks */
    bool shared;                                          /* all of that has been asked, so several threads may look at it */
    int each, align; bool tight;                          /* and in a list, how many bytes; tight: its numbers have their true size there */
    signed char holds;                                    /* does a value of it hold lists? 0 until somebody asks, then 1 no, 2 yes */
    signed char rings;                                    /* can it be part of a circle? The same */
    bool words;                                           /* it is Text */
    bool tuple;                                           /* (1, "a"), see lower/tuples.c */
    bool counts; long long count;                         /* no type of any value, but a whole number in a type: the 3 of NTuple[3, Int] */
    Type *choices, *next_choice;                          /* every unnamed choice that starts with this type */
};
/* ---- a context: what one compiler knows about types, and the machine it makes code for. Each compiler has its own, with its own list
   types, its own copies of generic types and its own table of which function was made for which types. So several can be alive at once
   and never meet, although all of them read the same syntax trees. Names such as ly_int mean those of the context that is at work. */
typedef struct Context {
    const Target *target;
    Type base[T_NOTHING + 1], lists[T_NOTHING + 1], none; /* lists: one array type per element type, so types compare by address */
} Context;
extern PER_THREAD Context *ly_context;
void context_begin(Context *, const Target *);            /* it must not move afterwards */
Context *context_enter(Context *);                        /* gives the one before, to go back to, also after a mistake jumped out of the middle */
#define ly_target (ly_context->target)
#define ly_type (ly_context->base)
#define ly_none (ly_context->none)                        /* the only value of the type `none` */
/* Text is a list of bytes that nobody can change, in UTF-8. Being a list, it is kept, copied and let go like one. */
#define ly_text (&ly_type[T_WORDS])
#define ly_int (&ly_type[ly_target->whole])
#define ly_real (&ly_type[ly_target->real])
static inline bool is_text(const Type *t) { return t && t->words; }
static inline bool is_list(const Type *t) { return t && t->kind == T_ARRAY && !t->words; }     /* a list to the people who write programs */
const char *core_words(Arena *, const char *s, size_t n); /* text as the interpreter wants it: in front of the letters is the list, two cells */
Type *type_array(Ly *, Type *elem);
Type *type_base(const char *name);                        /* NULL if not a built-in type */
static inline bool can_fail(const Type *t) { return t && t->kind == T_CHOICE && !t->named; }
static inline bool is_int(const Type *t) { return t->kind <= T_U64; }
static inline bool is_signed(const Type *t) { return t->kind <= T_I64; }
static inline bool is_float(const Type *t) { return t->kind == T_F32 || t->kind == T_F64; }
static inline bool is_num(const Type *t) { return t->kind <= T_F64; }
static inline int type_bits(const Type *t) { return is_int(t) ? 2 << (t->kind % T_U2) : t->kind == T_F32 ? 32 : 64; }
/* i2 and i4 alone take a whole byte, as _BitInt(4) does in C; packed.lil puts several into one */
static inline int type_bytes(const Type *t) { return type_bits(t) < 8 ? 1 : type_bits(t) / 8; }
bool int_fits(int64_t v, bool big, const Type *t);       /* big: the value is above every i64, and v has the bits of it as a u64 */

/* ---- a struct as C has it, see layout.c */
enum { LOW_FIRST = -1, HIGH_FIRST = 1 };
enum { MOST_BYTES_IN_C = 1 << 24 };                      /* a struct of 16 MB; with this limit no place in one can run over */
enum { BYTES_POINTER = -1, BYTES_LONG = -2, NO_NUMBER = -3 };
enum { MOST_CELLS = 65536 };                              /* no single value is larger; what is more goes into a list */
int core_cells(const Type *);                             /* at least 1, and MOST_CELLS + 1 for anything that is too large */
typedef struct Layout {
    int pack, asked_align, bytes, *want, *count;      /* what the program asks for. want and count are -1 where it says nothing */
    signed char *order;                                   /* of the bytes of a number: HIGH_FIRST, LOW_FIRST, or 0, as this machine has them */
    int size, align, *at; const char *wrong;              /* what follows from that; wrong: why there can be no such struct */
} Layout;
Layout *core_asked(Arena *, Type *);                      /* to note down what is asked for */
const Layout *core_layout(Arena *, Type *);
bool core_in_c(Arena *, const Type *, int *size, int *align, const char **wrong);      /* for anything that C can have: a number, a Bool, a struct */
bool core_narrow(const Type *);                           /* one number, as wide as C has it on this machine */
int core_word_size(int bytes);
void core_layout_words(Buf *, const Type *, int field);

/* ---- values and atoms. A Value is made once, by an instruction or as a parameter. An Atom is what instructions use: a value or a constant. */
typedef struct {
    const char *name;
    Type *type;
    int id;                                               /* 0, 1, 2 ... within the function */
    bool var;                                             /* the name can get another value */
    bool element;                                         /* one thing out of a list that a loop goes through */
    bool lent;                                            /* a parameter: a new value goes back to the caller's own var */
} Value;
typedef enum { A_VALUE, A_INT, A_FLOAT, A_BOOL, A_TEXT } AtomKind;
typedef struct {
    AtomKind kind;
    Type *type;
    Value *v;                                             /* A_VALUE */
    int64_t i; bool big;                                  /* A_INT: see int_fits. A_TEXT: where the letters are, from core_words */
    double f;                                             /* A_FLOAT */
    bool b;                                               /* A_BOOL */
    const char *text;                                     /* as it was written */
} Atom;
/* A value that was worked out while compiling. It becomes part of the program, in memory that nothing can change. */
typedef struct Data {
    Type *type;
    int64_t i; uint64_t u; double f;                      /* a number, by what its type is */
    const char *text; long long n;                        /* a Text and its length; otherwise n counts kid */
    int which;                                            /* a choice: which one it is */
    struct Data **kid;                                    /* fields, or what is in the list */
    void *cells;
} Data;

/* ---- operations: what an I_LET can work out. X(name here, name in Core): O_ADD is i64.add(a, b) */
#define OPS(X) \
    /* numbers. A whole number that does not fit stops the program */ \
    X(COPY, "copy") X(LATER, "...") \
    X(ADD, "add") X(SUB, "sub") X(MUL, "mul") X(DIV, "div") X(MOD, "mod") X(NEG, "neg") \
    X(EQ, "eq") X(NE, "ne") X(LT, "lt") X(LE, "le") X(GT, "gt") X(GE, "ge") \
    X(AND, "and") X(NOT, "not") \
    X(MIN, "min") X(MAX, "max") X(ABS, "abs") \
    X(SQRT, "sqrt") X(SIN, "sin") X(COS, "cos") X(EXP, "exp") X(LOG, "log") X(ROUND, "round") \
    X(TAN, "tan") X(ASIN, "asin") X(ACOS, "acos") X(ATAN, "atan") X(SINH, "sinh") X(COSH, "cosh") X(TANH, "tanh") \
    X(EXPM1, "expm1") X(LOG1P, "log1p") X(CBRT, "cbrt") X(ERF, "erf") X(ERFC, "erfc") X(GAMMA, "gamma") X(LGAMMA, "lgamma") \
    X(FLOOR, "floor") X(ATAN2, "atan2") X(HYPOT, "hypot") \
    /* bits. Only the wrap_ ones may run over the end */ \
    X(BAND, "bitand") X(BOR, "bitor") X(BXOR, "bitxor") X(SHL, "shiftleft") X(SHR, "shiftright") \
    X(WADD, "wrapadd") X(WMUL, "wrapmul") \
    X(POW, "pow") \
    X(FROM, "from")         /* from one kind of number to another: f64.from_i32(n) */ \
    /* parts of values */ \
    X(LOAD, "load")         /* one element of a list: xs[i] */ \
    X(SIZE, "length") \
    X(GET, "get")           /* a field, along path */ \
    X(MAKE, "make")         /* a struct from its fields */ \
    X(LIST, "list")         /* [a, b, c] */ \
    X(FILL, "fill")         /* n times the same value */ \
    X(CLONE, "copy")        /* shares nothing with it. slot: and nobody can change it, which is frozen(x) */ \
    X(EITHER, "either")     /* a value as one of the things a choice can be; slot says which */ \
    /* text */ \
    X(WRITTEN, "written")   /* what was written since the last I_GATHER */ \
    X(BYTES, "bytes") X(WORDS, "words") \
    X(TO_BYTES, "tobytes")      /* a value as C has it in memory, with the layout of its type: a list of u8 */ \
    X(FROM_BYTES, "frombytes")  /* and back */ \
    /* and the rest */ \
    X(EACH, "each")         /* callee for every whole number from arg[0] to arg[1], all at the same time; slot: arg[1] too. The other
                               values are handed to each, and what they give is the list */ \
    X(ON, "on")             /* a function of another context: callee, which has its core */ \
    X(HOST, "host")         /* asks the program around it; only for Lily's own library */ \
    X(HASH, "hash")        /* a u64 that is the same for values that are ==; for numbers, Bool and Text */ \
    X(MADE_UP, "made_up")   /* any value of a made-up type, while a general function is checked */ \
    X(DATA, "data")         /* a value worked out while compiling */ \
    X(CALL, "call")
#define X(a, b) O_##a,
typedef enum { OPS(X) O_COUNT } Op;
#undef X
extern const char *const op_name[O_COUNT];

/* ---- instructions. Control flow is nested blocks; there are no jumps to anywhere else */
typedef struct Block Block;
typedef struct Function Function;
typedef struct Instr Instr;
typedef enum {
    /* values */
    I_LET,                                                /* out = op(arg...), in the type `type` */
    I_SET,                                                /* a var gets a new value: out = arg[0] */
    I_SETFIELD,                                           /* a field of a var, along path: out.a.b = arg[0] */
    I_STORE,                                              /* an element of a list: arg[0][arg[1]] = arg[2] */
    I_ADD,                                                /* a list gets longer by one: add(arg[0], arg[1]) */
    I_SHORTEN,                                            /* and shorter, to the length arg[1] */
    /* where it goes on */
    I_IF,                                                 /* arg[0] decides between yes and no */
    I_LOOP,                                               /* yes, again and again, until an I_BREAK */
    I_BREAK, I_CONTINUE,
    I_RETURN,                                             /* with arg[0], if the function gives something */
    I_BLOCK,                                              /* yes, once. An I_LEAVE inside goes to its end */
    I_LEAVE,
    I_MATCH,                                              /* one of the arms, by what the choice arg[0] is */
    /* doing */
    I_CALL,                                               /* a function that gives nothing */
    I_WRITE,                                              /* prints arg[0], or adds it to the text being built */
    I_CHECK,                                              /* stops the program if arg[0] is not true */
    I_GATHER,                                             /* from here on, I_WRITE builds a text; O_WRITTEN ends that */
    /* failing without anybody to catch it: say where it began and who passed it on, and stop */
    I_TRAIL, I_DIVERT, I_STOP, /* slot of stop: 0 or STOP_MISTAKE */
    I_NAMES                                               /* notes what the names of the program hold, for the conversation */
} InstrKind;
enum { TRAIL_START, TRAIL_PASS, TRAIL_HOLD, TRAIL_RESUME };      /* what an I_TRAIL does, in slot */
enum { STOP_FAILURE, STOP_MISTAKE };                         /* why an I_STOP stops, in slot: only a failure has a trail */
struct Instr {
    InstrKind kind;
    Op op;                                                /* I_LET, I_CALL */
    int line;                                             /* in the source */
    Value *out;                                           /* the value made or changed */
    Type *type;                                           /* the type the operation works in */
    Atom *arg; int narg;
    int *path, npath;                                     /* a place inside a value: field positions, outermost first. A negative step -k
                                                             goes to an element, whose index is arg[k - 1] */
    Function *callee;                                     /* a call */
    struct Step { int *path, npath; } *in;                /* a call: for each value handed over to be changed, its place in the var */
    Block *yes, *no;                                      /* if: both arms. loop, block: yes is the body. match: no is the else */
    Block **arm; Value **bind; int narm;                  /* match: one arm for each thing it can be, or NULL to use the else */
    Instr *to;                                            /* leave: the block it goes to the end of */
    int slot;                                             /* either: which one. trail: what to do. host: the question. list: kept by
                                                             whatever runs it */
    bool brief;                                           /* only the next instruction looks at what this gives. Also kept by whatever runs it */
    Data *data;                                           /* O_DATA */
    Node **where; int nwhere;                             /* loop: facts that hold on every pass */
    const char *text;                                     /* check: what failed. trail: what to say */
};
struct Block {
    Instr **at; int n, cap;
    int label; bool left;                                 /* for a module that turns blocks into jumps */
};

/* ---- functions: one for each set of types a function of the source is used with */
typedef struct {
    Value *v;
    Value *size; long long fixed;                         /* a list with its length: the name given to it, or the number, or -1 */
} Param;
struct Function {
    const char *name;                                     /* in Core: area, area_2 */
    const char *called, *file; int line;                  /* in the source */
    Param *param; int nparam;
    Type *ret; const char *result;                        /* result: its name in conditions, or NULL */
    Node **where; int nwhere;                             /* its conditions */
    Block *body; Arena *arena;                            /* the body has its own arena, so it can be forgotten */
    int nvalue;
    /* a function of another library has no body: where it is, its name there, and how many values come before the ... in C */
    const char *library, *symbol; int before_dots;
    Function *finder;                                     /* gives the file of the library when it is first needed, or NULL: library says it */
    const char *answer; bool asking;                      /* for a finder: what it said, and whether it is at work. Kept by whatever runs it */
    bool done;                                            /* the body is complete */
    void *waiting;                                        /* its lines are still a syntax tree, and this is what they are to become; see core_need */
    bool proven, exported;
    bool pass;                                            /* one pass of a parallel loop */
    int mark; long long room;                             /* for whoever goes through all functions once; see lower/room.c */
    bool shared;                                          /* public, in the program's own file */
    bool away;                                            /* it is not in the program's own file */
    bool deep;                                            /* it may call itself, perhaps through others */
    bool early;                                           /* it runs only while compiling */
    enum { AS_ITS_CALLER, MAY_WRITE, MAY_NOT_WRITE } voice;      /* may it write on the screen? Lily's own library: if its caller may */
    struct Core *core;                                    /* of O_ON: what it belongs to */
    void *plan;                                           /* kept here by whatever runs it */
};

/* ---- questions about Core (ir.c) */
static inline bool core_in_place(const Instr *x) { return x->kind == I_SETFIELD || x->kind == I_STORE || x->kind == I_ADD || x->kind == I_SHORTEN; }
static inline const Value *core_root(const Instr *x) { return x->kind == I_SETFIELD ? x->out : x->arg[0].v; }
bool core_holds(const Type *);                            /* lists, or something that has lists in it */
bool core_shared_way(const Type *, const int *path, int n);      /* does the way to this place go through something that is shared? Then no var is needed */
bool core_rings(const Type *);                            /* can a thing of this type be part of a circle, such as a node that knows its parent? */
void core_print(Buf *, const Function *);
void core_quoted(Buf *, const char *, size_t n);
void core_print_type(Buf *, const Type *);
void core_forget(Function *);
const char *type_said(const Type *);
void type_say(Buf *, const Type *);                       /* a type as people write it */
static inline bool core_owns(const Value *v) { return v->var && core_holds(v->type); }      /* what it holds stays until it gets another value */
static inline bool core_thing(const Type *t) { return is_list(t) || t->mutable; }          /* shared: whoever has it sees its changes */
bool core_leaves(const Block *loop_body);
bool core_makes_lists(const Block *);                     /* does it use the list stack? */
void core_data(Buf *, const Data *);                      /* a value as people would write it */
/* A list whose length is written in the program */
static inline bool in_frame(const Instr *x, const Function *f) { return x->op == O_LIST || (x->op == O_FILL && x->arg[0].kind == A_INT && x->arg[0].i >= 1 && x->arg[0].i <= (f->proven ? 1 << 20 : 64)); }
void core_trap(Buf *, const char *file, const Instr *, bool zero);
void core_sizes(Buf *, const char *file, const Function *, const Param *, bool too_long);

/* ---- the checker (check.c) */
void core_check(Ly *, Function *);                        /* refuses any body that breaks a rule of Core */
#endif
