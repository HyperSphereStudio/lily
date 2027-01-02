/* What export.lil has to know about a program: its public functions, the functions of other libraries it uses, and its files, all in
   the words of Core. Writing C from that is Lily's work. */
#include "../../core/module.h"
#include <string.h>

/* How a struct lies in C, for the bridges: a line for the type, and one for each field: how many it holds and of what, if it is
   an NTuple, which is an array inside the struct in C, how many bytes lie unused in front of it, and where it is. core/layout.c works that out. */
static void show_layout(Core *m, Buf *b, const Type *k) {
    int size, align, end = 0;
    const char *wrong;
    if (!core_in_c(m->ly->arena, k, &size, &align, &wrong)) return;
    const Layout *l = k->layout;
    bool narrow = core_narrow(k);
    for (int j = 0; j < k->nfield && !narrow; j++) {
        const Type *w = k->ftype[j];
        bool row = w->tuple;
        for (int i = 1; i < w->nfield && row; i++) row = w->ftype[i] == w->ftype[0];
        int each, a, gap = l->want[j] >= 0 ? l->at[j] - end : 0;
        core_in_c(m->ly->arena, w, &each, &a, &wrong);
        if (gap > 0) { /* only what C would not leave free by itself */
            if (l->pack && a > l->pack) a = l->pack;
            if ((end + a - 1) / a * a == l->at[j]) gap = 0;
        }
        buf_fmt(b, "field %s.%s %d %d %d ", k->name, k->field[j], row ? w->nfield : -1, gap, l->at[j]);
        core_print_type(b, row ? w->ftype[0] : w);
        buf_fmt(b, "\n");
        end = l->at[j] + each;
    }
    bool longer = l->bytes && !narrow && (end + align - 1) / align * align < size;
    buf_fmt(b, "layout %s %d %d %d %s %d\n", k->name, l->pack, l->asked_align, longer ? size - end : 0,
            !narrow                     ? "struct"
            : l->bytes == BYTES_POINTER ? (is_signed(k->ftype[0])      ? "ptrdiff_t"
                                           : strcmp(k->field[0], "at") ? "size_t"
                                                                       : "void~*")
            : l->bytes == BYTES_LONG    ? (is_signed(k->ftype[0]) ? "long" : "unsigned~long")
                                        : "number",
            size);
}
static void show_shared(Core *m, Buf *b) {
    for (int i = 0; i < m->nstruct; i++) {
        const Type *k = m->structs[i];
        if (k->kind != T_STRUCT || !k->nfield || !k->home) continue;
        buf_fmt(b, "type %s:", k->name);
        for (int j = 0; j < k->nfield; j++) {
            buf_fmt(b, "%s %s: ", j ? "," : "", k->field[j]);
            core_print_type(b, k->ftype[j]);
        }
        buf_fmt(b, "\n");
        show_layout(m, b, k);
    }
    for (int i = 0; i < m->nfn; i++)
        if (m->fn[i]->library) { /* a C compiler is told where a library is, so nobody has to look for it */
            Function g = *m->fn[i];
            g.finder = NULL;
            core_print(b, &g);
        }
    for (int i = 0; i < m->nfn; i++) {
        Function *f = m->fn[i], g = *f;
        if (!f->shared || f->library) continue;
        g.exported = false;
        g.library = "-";
        g.symbol = "";
        g.before_dots = g.nparam;
        g.nwhere = 0;
        Buf one = {0};
        core_print(&one, &g);
        buf_add(b, one.data, (size_t)(strstr(one.data, " = foreign(") - one.data));
        buf_fmt(b, "\n");
        buf_free(&one);
    }
}
static void work(Program *p, Buf *answer) {
    static Buf files;
    files.len = 0;
    p->ly.files = &files;
    p->core.whole = true; /* C can call any of it */
    program_compile(p);
    p->ly.files = NULL; /* a program in C has no files beside it, so all of them go along */
    show_shared(&p->core, answer);
    buf_add(answer, files.data ? files.data : "", files.len);
}
const LilyModule lily_module_export_c = {
    .name = "export-c",
    .command = "export",
    .script = "export",
    .work = work,
    .about = "write a C header and a C file, so that C and others can call its public functions"};
