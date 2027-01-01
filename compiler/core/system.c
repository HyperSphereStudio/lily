/* Everything the compiler asks of the computer it runs on, for Windows and for everything that follows POSIX. No other file knows. */
#define _GNU_SOURCE
#include "system.h"
#include <errno.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
enum { MOST_BYTES = 16 << 20, THREAD_STACK = 16 << 20 };
volatile sig_atomic_t
    sys_stopped; /* somebody pressed Ctrl+C. Only C can be told about that, in the middle of anything */
const char *sys_name(void) {
#if defined(LILY_BARE)
    return "bare";
#elif defined(_WIN32)
    return "windows";
#elif defined(__APPLE__)
    return "macos";
#else
    return "linux";
#endif
}
#ifdef LILY_BARE
/* A chip without an operating system: no folders, no keyboard, and as much memory as there is. Programs come with lily_carry. */
enum { BARE_LISTS = 256 << 10 }; /* bytes for lists, unless built with -DLILY_LISTS=... */
#ifndef LILY_LISTS
#define LILY_LISTS BARE_LISTS
#endif
void sys_begin(void) {}
char *sys_slurp(Arena *a, const char *path, size_t *len, const char **why) {
    (void)a;
    (void)path;
    *len = 0;
    *why = "";
    return NULL;
}
const char *sys_full(Arena *a, const char *path) {
    (void)a;
    return path;
}
int sys_folder(const char *path) {
    (void)path;
    return 0;
}
FILE *sys_temp(char *path, size_t size, const char *beside) {
    (void)path;
    (void)size;
    (void)beside;
    return NULL;
}
bool sys_finish(FILE *f) { return !fclose(f); }
bool sys_replace(const char *from, const char *to) {
    (void)from;
    (void)to;
    return false;
}
void sys_remove(const char *path) { (void)path; }
void *sys_space(size_t *n) {
    *n = LILY_LISTS;
    return malloc(*n);
}
bool sys_use(void *p, size_t n) {
    (void)p;
    (void)n;
    return true;
}
void sys_space_gone(void *p, size_t n) {
    (void)n;
    free(p);
}
int sys_cores(void) { return 1; }
void *sys_thread(void (*f)(void *), void *x) {
    (void)f;
    (void)x;
    return NULL;
}
void sys_join(void *t) { (void)t; }
int64_t sys_clock(void) { return 0; }
int64_t sys_last_error(void) { return errno; }
size_t sys_memory(void) { return 0; }
#ifndef LILY_STACK_END
#define LILY_STACK_END NULL /* the board says where its stack ends: -DLILY_STACK_END='(const char *)0x20000000' */
#endif
const char *sys_stack_end(void) { return LILY_STACK_END; }
#elif defined(_WIN32)
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <io.h>
#include <fcntl.h>
static BOOL WINAPI asked_to_stop(DWORD k);
void sys_begin(void) {
    _setmode(1, _O_BINARY);
    _setmode(2, _O_BINARY);
    SetConsoleOutputCP(CP_UTF8);
    SetConsoleCP(CP_UTF8);
    SetConsoleCtrlHandler(asked_to_stop, TRUE);
}
size_t sys_memory(void) {
    MEMORYSTATUSEX m = {.dwLength = sizeof m};
    return GlobalMemoryStatusEx(&m) ? (size_t)m.ullTotalPhys : 0;
}
const char *
sys_stack_end(void) { /* the memory around a local variable: where the whole piece that was set aside begins */
    MEMORY_BASIC_INFORMATION m = {0};
    return VirtualQuery(&m, &m, sizeof m) ? (const char *)m.AllocationBase : NULL;
}
char *sys_slurp(Arena *a, const char *path, size_t *len, const char **why) {
    *why = NULL;
    HANDLE f = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING,
                           FILE_FLAG_OPEN_REPARSE_POINT | FILE_FLAG_BACKUP_SEMANTICS, NULL);
    if (f == INVALID_HANDLE_VALUE) {
        DWORD e = GetLastError();
        *why = e == ERROR_FILE_NOT_FOUND || e == ERROR_PATH_NOT_FOUND ? "" : "Windows does not allow it";
        return NULL;
    }
    BY_HANDLE_FILE_INFORMATION i;
    if (!GetFileInformationByHandle(f, &i)) *why = "it cannot be read";
    else if (i.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) *why = "it is a link to somewhere else";
    else if (GetFileType(f) != FILE_TYPE_DISK || i.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
        *why = "it is not a plain file";
    else if (i.nFileSizeHigh || i.nFileSizeLow > MOST_BYTES) *why = "it is larger than 16 MB";
    if (*why) {
        CloseHandle(f);
        return NULL;
    }
    char *s = arena_get(a, (size_t)i.nFileSizeLow + 1);
    size_t n = 0;
    DWORD k = 0;
    bool ok = true;
    while (n < i.nFileSizeLow && (ok = ReadFile(f, s + n, (DWORD)(i.nFileSizeLow - n), &k, NULL)) && k) n += k;
    CloseHandle(f);
    if (!ok) {
        *why = "it cannot be read";
        return NULL;
    }
    *len = n;
    return s;
}
const char *sys_full(Arena *a, const char *path) {
    char s[4096];
    DWORD n = GetFullPathNameA(path, sizeof s, s, NULL);
    return n && n < sizeof s ? arena_text(a, s, n) : path;
}
int sys_folder(const char *path) {
    DWORD k = GetFileAttributesA(path);
    return k == INVALID_FILE_ATTRIBUTES                                          ? 0
           : k & FILE_ATTRIBUTE_REPARSE_POINT || !(k & FILE_ATTRIBUTE_DIRECTORY) ? -1
                                                                                 : 1;
}
FILE *sys_temp(char *path, size_t size, const char *beside) {
    char folder[MAX_PATH + 1];
    if (beside) snprintf(folder, sizeof folder, "%s\\", beside);
    else if (!GetTempPathA(sizeof folder, folder)) return NULL;
    char s[MAX_PATH + 1];
    if (!GetTempFileNameA(folder, "lly", 0, s) || strlen(s) >= size) return NULL;
    strcpy(path, s);
    return fopen(path, "wb");
}
bool sys_finish(FILE *f) {
    bool ok = !ferror(f) && !fflush(f) && !_commit(_fileno(f));
    return !fclose(f) && ok;
}
bool sys_replace(const char *from, const char *to) {
    return MoveFileExA(from, to, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
}
void sys_remove(const char *path) { DeleteFileA(path); }
void *sys_space(size_t *n) {
    for (; *n >= 1 << 20; *n /= 2) {
        void *p = VirtualAlloc(NULL, *n, MEM_RESERVE, PAGE_READWRITE);
        if (p) return p;
    }
    return NULL;
}
bool sys_use(void *p, size_t n) { return VirtualAlloc(p, n, MEM_COMMIT, PAGE_READWRITE) != NULL; }
void sys_space_gone(void *p, size_t n) {
    (void)n;
    VirtualFree(p, 0, MEM_RELEASE);
}
int sys_cores(void) {
    DWORD_PTR mine = 0, all = 0;
    int n = 0;
    if (GetProcessAffinityMask(GetCurrentProcess(), &mine, &all))
        for (; mine; mine &= mine - 1) n++;
    return n ? n : 1;
}
typedef struct Start { void (*f)(void *); void *x; } Start;
static DWORD WINAPI started(LPVOID p) {
    const Start s = *(Start *)p;
    free(p);
    s.f(s.x);
    return 0;
}
void *sys_thread(void (*f)(void *), void *x) {
    Start *s = malloc(sizeof *s);
    if (!s) return NULL;
    *s = (Start){f, x};
    void *t = CreateThread(NULL, THREAD_STACK, started, s, STACK_SIZE_PARAM_IS_A_RESERVATION, NULL);
    if (!t) free(s);
    return t;
}
void sys_join(void *t) {
    WaitForSingleObject(t, INFINITE);
    CloseHandle(t);
}
int64_t sys_clock(void) {
    LARGE_INTEGER now, each;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&each);
    return now.QuadPart / each.QuadPart * 1000000000 + now.QuadPart % each.QuadPart * 1000000000 / each.QuadPart;
}
int64_t sys_last_error(void) { return GetLastError(); }
static BOOL WINAPI asked_to_stop(DWORD k) {
    if (k != CTRL_C_EVENT || sys_stopped) return FALSE;
    sys_stopped = 1;
    return TRUE;
}
#else
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include <unistd.h>
#include <sys/resource.h>
#include <pthread.h>
#include <sched.h>
#include <time.h>
size_t sys_memory(void) {
    long pages = sysconf(_SC_PHYS_PAGES), page = sysconf(_SC_PAGESIZE);
    size_t most = pages > 0 && page > 0 ? (size_t)pages * (size_t)page : 0;
    struct rlimit r;
    if (!getrlimit(RLIMIT_AS, &r) && r.rlim_cur != RLIM_INFINITY && (!most || r.rlim_cur < most))
        most = (size_t)r.rlim_cur;
    FILE *f = fopen("/sys/fs/cgroup/memory.max", "r"); /* a container may have less than its computer */
    unsigned long long box;
    if (f && fscanf(f, "%llu", &box) == 1 && box && (!most || box < most)) most = (size_t)box;
    if (f) fclose(f);
    return most;
}
const char *sys_stack_end(void) {
    static PER_THREAD const char *low, *high; /* asking takes a while */
    const char *now = __builtin_frame_address(0);
    if (low && now > low && now < high) return low;
    void *at = NULL;
    size_t size = 0;
#ifdef __APPLE__
    size = pthread_get_stacksize_np(pthread_self());
    at = (char *)pthread_get_stackaddr_np(pthread_self()) - size;
#elif defined(__linux__)
    pthread_attr_t a;
    if (!pthread_getattr_np(pthread_self(), &a)) {
        pthread_attr_getstack(&a, &at, &size);
        pthread_attr_destroy(&a);
    }
#endif
    enum { USUAL = 8 << 20 };
    if (!size || now < (char *)at || now >= (char *)at + size) { /* nobody knows, so count from here */
        struct rlimit r;
        size = !getrlimit(RLIMIT_STACK, &r) && r.rlim_cur != RLIM_INFINITY && r.rlim_cur < USUAL ? (size_t)r.rlim_cur
                                                                                                 : USUAL;
        size = size / 4 * 3;
        at = (char *)((uintptr_t)now - size);
    }
    if (size > 64 * (size_t)USUAL) { /* "no limit" is not a promise */
        at = (char *)at + (size - 64 * (size_t)USUAL);
        size = 64 * (size_t)USUAL;
    }
    low = at;
    high = (const char *)at + size;
    return low;
}
static void asked_to_stop(int s) {
    if (sys_stopped) {
        signal(s, SIG_DFL);
        raise(s);
    }
    sys_stopped = 1;
}
void sys_begin(void) {
    struct sigaction a = {.sa_handler = asked_to_stop};
    sigaction(SIGINT, &a, NULL);
}
char *sys_slurp(Arena *a, const char *path, size_t *len, const char **why) {
    int fd = open(path, O_RDONLY | O_NOFOLLOW | O_CLOEXEC | O_NONBLOCK);
    struct stat st;
    *why = NULL;
    if (fd < 0) {
        *why = errno == ELOOP                        ? "it is a link to somewhere else"
               : errno == ENOENT || errno == ENOTDIR ? ""
                                                     : strerror(errno);
        return NULL;
    }
    if (fstat(fd, &st) || !S_ISREG(st.st_mode)) *why = "it is not a plain file";
    else if (st.st_size > MOST_BYTES) *why = "it is larger than 16 MB";
    if (*why) {
        close(fd);
        return NULL;
    }
    char *s = arena_get(a, (size_t)st.st_size + 1);
    size_t n = 0;
    ssize_t k = 0;
    while (n < (size_t)st.st_size && (k = read(fd, s + n, (size_t)st.st_size - n)) > 0) n += (size_t)k;
    close(fd);
    if (k < 0) {
        *why = "it cannot be read";
        return NULL;
    }
    *len = n;
    return s;
}
const char *sys_full(Arena *a, const char *path) {
    char *s = realpath(path, NULL);
    if (!s) return path;
    const char *r = arena_text(a, s, strlen(s));
    free(s);
    return r;
}
int sys_folder(const char *path) {
    struct stat st;
    return lstat(path, &st) ? 0 : S_ISDIR(st.st_mode) ? 1 : -1;
}
FILE *sys_temp(char *path, size_t size, const char *beside) {
    const char *t = beside ? beside : getenv("TMPDIR");
    if (snprintf(path, size, "%s/lily-XXXXXX", t && *t ? t : "/tmp") >= (int)size) return NULL;
    int fd = mkstemp(path);
    if (fd < 0) return NULL;
    if (beside) fchmod(fd, 0644);
    return fdopen(fd, "w");
}
bool sys_finish(FILE *f) {
    bool ok = !ferror(f) && !fflush(f) && !fsync(fileno(f));
    return !fclose(f) && ok;
}
bool sys_replace(const char *from, const char *to) { return !rename(from, to); }
void sys_remove(const char *path) { unlink(path); }
#ifndef MAP_NORESERVE
#define MAP_NORESERVE 0
#endif
void *sys_space(size_t *n) {
    for (; *n >= 1 << 20; *n /= 2) {
        void *p = mmap(NULL, *n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
        if (p != MAP_FAILED) return p;
    }
    return NULL;
}
bool sys_use(void *p, size_t n) {
    (void)p;
    (void)n;
    return true;
}
void sys_space_gone(void *p, size_t n) { munmap(p, n); }
int sys_cores(void) {
#ifdef __linux__
    cpu_set_t mine; /* a container or taskset may give us fewer than there are */
    if (!sched_getaffinity(0, sizeof mine, &mine)) return CPU_COUNT(&mine);
#endif
    long n = sysconf(_SC_NPROCESSORS_ONLN);
    return n > 0 ? (int)n : 1;
}
typedef struct Start { void (*f)(void *); void *x; pthread_t id; } Start;
static void *started(void *p) {
    const Start *s = p;
    s->f(s->x);
    return NULL;
}
void *sys_thread(void (*f)(void *), void *x) {
    Start *s = malloc(sizeof *s);
    pthread_attr_t a;
    if (!s) return NULL;
    s->f = f;
    s->x = x;
    bool good = !pthread_attr_init(&a);
    if (good) {
        pthread_attr_setstacksize(&a, THREAD_STACK);
        good = !pthread_create(&s->id, &a, started, s);
        pthread_attr_destroy(&a);
    }
    if (good) return s;
    free(s);
    return NULL;
}
void sys_join(void *t) {
    Start *s = t;
    pthread_join(s->id, NULL);
    free(s);
}
int64_t sys_clock(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000000000 + t.tv_nsec;
}
int64_t sys_last_error(void) { return errno; }
#endif
