/* Where the functions of other libraries are found. There are two ways.

   A bridge is a small C function that a compiler made beforehand, with the true types of the function it calls. The module export-c
   writes them, and any C compiler for any chip can build them. It is the way for a microchip, which has nothing to load from.

   Where a library can be loaded while a program runs, as on a laptop, Lily looks the function up by its name, and c_calls.c knows
   how to call it. Build with -DLILY_BRIDGES_ONLY to leave this way out.

   A name without a folder, such as "z", is looked for only where the system keeps its libraries, never in the folder you are in.
   A program that wants the one beside it says so: foreign("./libmine.so"). */
#define _GNU_SOURCE
#include "inside.h"
#include <stdlib.h>
#include <string.h>

/* ---- bridges */
static struct Known {
    const char *name;
    LilyBridge call;
    struct Known *next;
} *known;
void lily_bridge(const char *name, LilyBridge call) {
    struct Known *k = malloc(sizeof *k);
    if (!k) {
        fputs("lily: the computer has run out of memory, so I have to stop here\n", stderr);
        exit(1);
    }
    *k = (struct Known){name, call, known};
    known = k;
}
LilyBridge c_bridge(const char *name) {
    for (struct Known *k = known; k; k = k->next)
        if (!strcmp(k->name, name)) return k->call;
    return NULL;
}

/* ---- libraries that are loaded while the program runs */
#ifdef LILY_BRIDGES_ONLY
void *c_find(const char *libraries, const char *name, bool *library) {
    (void)libraries;
    (void)name;
    *library = false;
    return NULL;
}
#else
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
/* Without a folder in its name, a library is looked for only where Windows keeps its own and beside lily.exe. Otherwise anybody who can
   put a file into the folder you are in could run what they like. */
static void *open_library(const char *file) {
    bool folder = strpbrk(file, "/\\") != NULL;
    return (void *)LoadLibraryExA(file, NULL, folder ? 0 : 0x1000 /* LOAD_LIBRARY_SEARCH_DEFAULT_DIRS */);
}
static void *look_up(void *library, const char *name) {
    return (void *)(uintptr_t)GetProcAddress((HMODULE)library, name);
}
static void *in_c_itself(const char *name) {
    HMODULE m = GetModuleHandleA("msvcrt.dll");
    return m ? look_up((void *)m, name) : NULL;
}
static const char *const file_names[] = {"%s", "%s.dll", "lib%s.dll"};
#else
#include <dlfcn.h>
static void *open_library(const char *file) { return dlopen(file, RTLD_NOW | RTLD_LOCAL); }
static void *look_up(void *library, const char *name) { return dlsym(library, name); }
static void *in_c_itself(const char *name) {
#if defined(__APPLE__) && defined(__x86_64__)
    char newer[256]; /* an Intel Mac keeps the functions of 2005 under their plain names */
    if (snprintf(newer, sizeof newer, "%s$INODE64", name) < (int)sizeof newer) {
        void *f = dlsym(RTLD_DEFAULT, newer);
        if (f) return f;
    }
#endif
    return dlsym(RTLD_DEFAULT, name);
}
#ifdef __APPLE__
static const char *const file_names[] = {
    "/usr/lib/lib%s.dylib",
    "/opt/homebrew/lib/lib%s.dylib",
    "/usr/local/lib/lib%s.dylib",
    "/usr/lib/%s",
    "/opt/homebrew/lib/%s",
    "/usr/local/lib/%s",
    "/System/Library/Frameworks/%s.framework/%s",
    "/Library/Frameworks/%s.framework/%s"}; /* whole paths: a Mac may look into the folder you are in */
#else
static const char *const file_names[] = {"%s",         "lib%s.so",   "lib%s.so.0", "lib%s.so.1",
                                         "lib%s.so.2", "lib%s.so.3", "lib%s.so.4", "lib%s.so.5",
                                         "lib%s.so.6", "lib%s.so.7", "lib%s.so.8"};
#endif
#endif
/* libraries: one name, or several with commas, of which the first that is there counts. "c" and "m" are the C library itself. */
void *c_find(const char *libraries, const char *name, bool *library) {
    *library = false;
    for (const char *s = libraries; *s;) {
        char one[1024], file[2200];
        while (*s == ' ') s++;
        size_t n = strcspn(s, ",");
        if (n >= sizeof one) return NULL;
        memcpy(one, s, n);
        one[n] = 0;
        s += n + (s[n] == ',');
        if (!strcmp(one, "c") || !strcmp(one, "m")) {
            *library = true;
            void *f = in_c_itself(name);
            if (f) return f;
            continue;
        }
        bool folder = strchr(one, '/') != NULL; /* then it says exactly which one */
        for (size_t i = 0; i < (folder ? 1 : sizeof file_names / sizeof *file_names); i++) {
            if (snprintf(file, sizeof file, folder ? "%s" : file_names[i], one, one) >= (int)sizeof file) continue;
            void *opened = open_library(file);
            if (!opened) continue;
            *library = true;
            void *f = look_up(opened, name);
            if (f) return f;
            break;
        }
    }
    return NULL;
}
#endif
