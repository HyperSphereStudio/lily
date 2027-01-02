/* What the parts of lower.c share. L is the function being made, G the whole program. */

typedef struct TypeBind {
    struct TypeBind *next;
    const char *name;
    Type *type;
} TypeBind;
typedef struct Bind {
    struct Bind *next;
    const char *name;
    Value *v;
    Atom lit;
    bool fixed, shared, ours; /* ours: `last` inside of xs[...] */
    const Node *expr, *type;
    Data *data;
    int state;
} Bind; /* expr: a name of a file whose value is worked out while compiling, if it is needed */
        /* fixed: a loop counter */
typedef struct Def Def;
typedef struct Space Space;
typedef struct Instance {
    struct Instance *next;
    Making making;
    Type **arg;
    Function *fn;
    TypeBind *types;
    Def *def;
    Type *gives; /* what it gives, if that depends on what the caller wanted */
    int state;
    bool queued; /* somebody needs its body */
    struct Instance *busy; /* while it is not known what it gives: the one that is worked out around it */
    Type *guess; /* what it seems to give, because it calls itself: see recursion.c */
    bool guessing, told, dry; /* told: another function relies on the guess. dry: no way out of it gives anything */
} Instance;
struct Def {
    TypeBind *types;
    Def *next;
    Space *home, *from;
    bool open, shared, early;
    const char
        *each; /* this one only looks at what its values really are, and goes to the definition of `each` for that */
    const Space *each_home;
    int each_at;
    bool absent; int sure; /* conditions that the context decides: one does not hold, so this is not there; or so many do */
    bool over; /* the lines after `in context gpu:` */
    bool pass; /* or one pass of a parallel loop */
    bool replaces; /* in the file of a context: a better way for types that are not its own */
    bool signature, open_end; /* a line in a library; open_end: with ... at its end */
    Def *fuller;              /* the same with values for the ... */
    const char *filled;
    Type *gives;
    Bind *outer;
    const char *name;
    Node *node, *params;
    int nparam;
    Instance *made;
};
typedef struct TypeDef {
    struct TypeDef *next;
    Space *from;
    bool shared;
    const char *name;
    Node *node;
    const char **param;
    int nparam;
    struct TypeDef *whole; /* the choice it is a part of, as Some of Option */
    Type **made;
    int nmade, cap;
    bool tuple;
} TypeDef;
typedef struct {
    const char **at;
    int n, cap;
} Names; /* a hash set */
/* The names of one file. Others see only what is marked public, and only if they say `use`. */
typedef struct Concept {
    struct Concept *next;
    const char *name;
    const Node *node;
    Space *from;
    bool shared;
    const char *param[8];
    bool is_op[8];
    int n;
    Type *any; /* a value of any type that claims it: what Array[Shape] holds */
} Concept;
typedef struct Claim {
    struct Claim *next;
    Concept *c;
    Type *type[8];
    const char *op[8];
    const Node *node;
    Space *from;
    bool opaque;
    const char **missing; /* what the concept asks for and nobody has written yet. It matters only where it is needed */
    const Node **asked;   /* and the lines of the concept that ask for it */
    int nmissing;
    TypeBind *types; /* the unknowns of a claim about many types, for the one it became */
} Claim;
struct Space {
    Unit *unit;
    TypeDef *types;
    Concept *concepts;
    Bind *consts, *script;
    bool open; /* a library that is public: whoever uses the file may call it too */
    Space **use, *libraries, *next_library;
    const char *file,
        *finder; /* of a library: the text or expression that says where it is, and the function made of an expression */
};
/* T -> Bool as the type of a field, a list or a var. Which functions can be in it is known once everything has been read, so the
   function that calls them is made last. */
typedef struct Arrow {
    struct Arrow *next;
    Type *type, **takes, *gives;
    int n, cap, built; /* built: how many functions the one that calls them knows */
    Function *fn;
    const Node **at; /* where each function was put in, for messages */
    Space **from;
} Arrow;
typedef struct {
    Ly *ly;
    Core *m;
    Arena *keep; /* keep outlives every function body */
    Def **defs;  /* for the symbol with number i, its definitions */
    int cdefs;
    Space *space, *now, *base,
        *every; /* every: stands for all files that the present one can see, if several have a function of one name */
    int nspace, code_parts;
    long long early_left;
    bool started;
    Claim *claims, **last_claim;
    Arrow *arrows;
    TypeDef *tuples; /* one for each length that somebody uses */
    Type *counts;    /* the whole numbers that are in types */
    int looked; /* how many functions there were when that was done for what other contexts asked for */
    int marks; /* see Function.mark */
    bool passes; /* there are parallel loops that nobody has looked at yet */
    int instances; /* copies of functions made so far */
    Def *eaches;
    int retries;     /* calls that were read a second time */
    Claim *families; /* claims with unknown types: claim Monoid[Pair[A, B], *] where ... */
    const char *clash;
    struct Crossing *crossings; /* what others asked this context to do: see elsewhere.c */
    Names fn_names, type_names;
    Instance **queue;
    int nq, cq;
    int line;
    Instance *busy; /* those of which nobody knows yet what they give, the innermost first */
    bool sides; /* see recursion.c */
    Def **order;
    int norder, corder; /* definitions as written */
    const Def *general; /* the general function being checked by itself */
} G;
typedef struct Counter {
    struct Counter *up;
    Value *i;
    Atom last, by;
    bool down, reached, whole; /* down: by is taken off. reached: the loop ends after the pass with `last`, and not before it */
} Counter;
typedef struct {
    G *g;
    Ly *ly;
    Function *fn;
    Block *out;
    Bind *env;
    TypeBind *types;
    bool within_bounds; /* the place in a tuple is surely in there */
    const TypeDef *unknown; /* whose unknown types are being worked out */
    Names names;
    Counter *loop;
    const char *newest;
    int temps;
    const Space *via;
    const Def *self; /* the one being made */
    bool widen; /* the next call may make numbers wider to fit: see promotion in values.c */
    const Def *only; /* of all definitions of the function that is called next, this one */
    const Node *ask; /* of this call: would a function of Lily's own fit as well? */
    struct Settled {
        struct Settled *up;
        const Node *call;
    } *settled; /* calls for which that is clear: it is Lily's own */
    const Claim *law;
    const Node *where, *whole;
    Type *asked; /* the type a name should have, if two promises give one of that name */
    bool loose;
    const Node *handed;
    Type *within;
    Bind *outer;
    struct Bound *bound;
    bool
        trusted; /* handed: the values of a call as they were written. within: the type this copy of sameas or writeout is for. whole: all of the function, to see what is done with a name later */
                 /* law: the claim being tested. loose: real numbers may differ by rounding */
    bool dead, open_ret, script;
    bool elsewhere; /* dead only because the machine decided an `if`: the next lines are for other machines */
    struct Exit *exits;
    struct Region *region; /* the try blocks around this place */
    int trying, peeled, calls, finals;
    bool generic; /* trying: a call that fails passes its failure on. generic: one of several copies */
    struct Caught *caught;
    Type *result, **given, **fails;
    int ngiven, cgiven, nfail, cfail;
} L; /* when the result type is worked out: what is given back, and what fails */
typedef struct Caught {
    struct Caught *next;
    Value *v;
    int calls;
} Caught; /* a failure being dealt with, and how many calls were made before */
typedef struct Bound {
    struct Bound *up;
    const Node *names;
} Bound;
typedef enum { DROP, RETURN, VALUE } Mode;
#define NOTHING (&ly_type[T_NOTHING])
#define FLAG (&ly_type[T_BOOL])
#define INT ly_int
#define REAL ly_real
#define AT(l, node, ...) ly_fail((l)->ly, (node)->line, (node)->col, __VA_ARGS__)

typedef struct Exit {
    struct Exit *next;
    const char *name;
    Instr *x;
    bool left;
} Exit; /* a named block, when Core is read back */
static Atom expr(L *, const Node *, Type *want);
static Atom block(L *, const Node *, Mode, Type *want);
static Atom call(L *, const Node *at, const char *name, Atom *arg, const char **label, int n, Type *want, bool must);
static Atom coerce(L *, const Node *, Atom, Type *);
static Atom get(L *, const Node *, Atom, int);
static Atom part_at(L *, const Node *, Atom tuple, Atom i);
static Atom ntuple(L *, const Node *, const Node *args);
static Atom tuple_of(L *, const Node *, Atom *, int many);
static Node *ones(L *, const Node *, int), *number_node(L *, const Node *, long long);
static int dims_in(const L *, const Type *);
static bool is_position(const Type *);
static void right_many(L *, const Node *, const Type *, int places);
static Atom place_atom(L *, const Node *, Atom, int which, int many), one_place(L *, const Node *, Atom, Atom *, int many), cells_of(L *, const Node *, Atom), shape_of(L *, const Node *, Atom);
static Atom condition(L *, const Node *);
static Atom attempt(L *, const Node *, Mode, Type *want);
static Function *instance(G *, Def *, Type **arg, TypeBind *, const Node *at, L *from);
static void body(G *g, Instance *in);
static void gives_for_now(G *, Instance *, const Node *at, L *from);
static Function *new_function(G *, const char *name, int nparam, int line);
static Atom make(L *, const Node *, Type *, Atom *);
static bool has_rules(const Type *);
static void hold_rules(L *, const Node *, Atom, const char *from, Value *held);
static void check_rules(L *, const Node *, Atom, const char *from);
static bool plain_int(const Node *, long long *);
static int layout_word(const Node *, const Node *fields, bool on_type);
static void not_both(L *, const Node *, const Node *fields);
static void note_layout(L *, Type *, const Node *on_type, const Node *fields);
static bool layout_question(L *, const Node *, const char *, const Node *args, Type *want, Atom *);
static bool has_values(const char *);
static const char *open_type(L *, const Node *, const TypeBind *);
static const Node *pattern(const Node *, bool *var);
static Concept *concept_of(L *, const Node *);
static bool accepts(const Type *, const Type *);
static Type *any_of(L *, Concept *, const Node *);
static Concept *about_one(L *, const Node *);
static bool can_be_several(const Type *);
static bool has_special(L *, const char *, const Space *home, int n, int k, const Type *);
static bool defines_for_one(L *, const char *, const Space *home, bool op, int n, int k, const Type *);
static Atom jump(L *, const Node *, const char *, const Space *home, Atom *, const char **label, int n, int k,
                 Type *want);
static Atom call_each(L *, const Node *, const char *, const Space *home, Atom *, const char **label, int n, int k,
                      Type *want);
static bool as_lists(L *, const Node *, const char *, const Space *home, Atom *, int n, Atom *);
static bool promotes(const L *);
static Type *wider(Type *, Type *);
static bool is_builtin(const G *, const char *), knows(const char *), no_base(const G *);
static void add_library(G *, Space *, const Node *);
static Space *library_named(const G *, const char *);
static Space *library_with(L *, const Node *, const char *name, const char *function);
static Atom library_call(L *, const Node *, const Space *, const char *, Type *want);

static void letters(L *, const Node *, TypeBind **, const Node *);
static bool from_promise(L *, const Node *, const char *, const Atom *, int, Atom *);
static bool is_order(const char *);
static void write_plain(L *, const Node *, const char *);
_Noreturn static void not_promised(L *, const Node *, const char *, const Atom *, int);
static Atom made_up(L *, const Node *, Type *);
static Atom hash_of(L *, const Node *, Atom);
static Atom ordered(L *, const Node *, Atom, Atom, bool sorting);
static Atom on_place(L *, const Node *, Mode);
static void not_in_a_pass(L *, const Node *name);
static Atom at_once(L *, const Node *, Type *want);
static bool asked(L *, const Node *, const char *, Atom *, int, Type *, Atom *);
