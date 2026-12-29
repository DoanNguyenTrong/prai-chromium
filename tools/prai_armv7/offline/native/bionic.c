// Bionic bridge for the pinned ARM32 library in the isolated offline probe.
// Every loaded DSO stays mapped for the lifetime of this worker.
#define _GNU_SOURCE
#include <android/log.h>
#include <errno.h>
#include <fcntl.h>
#include <link.h>
#include <math.h>
#define in6addr_any local_in6_any
#define in6addr_loopback local_in6_loopback
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/auxv.h>
#include <sys/epoll.h>
#include <sys/syscall.h>
#include <sys/system_properties.h>
#include <sys/time.h>
#include <sys/timerfd.h>
#include <unistd.h>

_Static_assert(sizeof(void *) == 4 && sizeof(FILE) == 84, "requires ARM32 Bionic FILE ABI");
FILE *in_stream __asm__("stdin") = stdin;
FILE *out_stream __asm__("stdout") = stdout;
FILE *err_stream __asm__("stderr") = stderr;
const struct in6_addr v6_any __asm__("in6addr_any") = IN6ADDR_ANY_INIT;
const struct in6_addr v6_loopback __asm__("in6addr_loopback") = IN6ADDR_LOOPBACK_INIT;
extern char *__progname;
const char *getprogname(void) { return __progname; }
int getpagesize(void) { return sysconf(_SC_PAGESIZE); }
void _Exit(int status) { _exit(status); }
double log2(double x) { return log(x) * 0x1.71547652b82fep+0; }
float log2f(float x) { return (float)log2(x); }
int rand(void) { return (int)lrand48(); }
void srand(unsigned seed) { srand48((long)seed); }

char *__gnu_strerror_r(int code, char *dst, size_t length) {
    if (!strerror_r(code, dst, length)) return dst;
    return strerror(code);
}

int epoll_create1(int flags) { return syscall(__NR_epoll_create1, flags); }
int timerfd_create(int clock, int flags) { return syscall(__NR_timerfd_create, clock, flags); }
int timerfd_settime(int fd, int flags, const struct itimerspec *v, struct itimerspec *old) {
    return syscall(__NR_timerfd_settime, fd, flags, v, old);
}
int futimes(int fd, const struct timeval t[2]) {
    return syscall(__NR_futimesat, fd, NULL, t);
}
int posix_fadvise(int fd, off_t off, off_t len, int advice) {
    if (off < 0 || len < 0) return EINVAL;
    int saved = errno;
    int result = syscall(__NR_arm_fadvise64_64, fd, advice, off, 0, len, 0);
    int error = result < 0 ? errno : 0;
    errno = saved;
    return error;
}
int execvpe(const char *file, char *const argv[], char *const env[]) {
    // This process has no child-launch authority. Use Android isolated services.
    (void)file; (void)argv; (void)env;
    errno = EPERM;
    return -1;
}

unsigned long getauxval(unsigned long type) {
    unsigned long pair[2];
    int fd = open("/proc/self/auxv", O_RDONLY | O_CLOEXEC);
    if (fd < 0) return 0;
    while (TEMP_FAILURE_RETRY(read(fd, pair, sizeof pair)) == sizeof pair && pair[0]) {
        if (pair[0] == type) { close(fd); return pair[1]; }
    }
    close(fd);
    errno = ENOENT;
    return 0;
}

void android_set_abort_message(const char *msg) {
    // Old Android has no tombstone message API. Do not log message contents.
    (void)msg;
    __android_log_write(ANDROID_LOG_ERROR, "PrAIChromium", "Native abort requested");
}
void __system_property_read_callback(const prop_info *pi,
        void (*fn)(void *, const char *, const char *, uint32_t), void *cookie) {
    char name[PROP_NAME_MAX], value[PROP_VALUE_MAX];
    // The legacy public API provides a consistent value but no serial.
    if (__system_property_read(pi, name, value) >= 0) fn(cookie, name, value, 0);
}

extern sighandler_t bsd_signal(int, sighandler_t);
sighandler_t signal(int sig, sighandler_t fn) { return bsd_signal(sig, fn); }
_Static_assert(sizeof(sigset_t) == 4, "only legacy 32-bit sigsets");
int sigemptyset(sigset_t *s) { *s = 0; return 0; }
int sigfillset(sigset_t *s) { *s = ~0UL; return 0; }
int sigaddset(sigset_t *s, int n) {
    if (n < 1 || n > 32) { errno = EINVAL; return -1; }
    *s |= 1UL << (n - 1);
    return 0;
}
int sigismember(const sigset_t *s, int n) {
    if (n < 1 || n > 32) { errno = EINVAL; return -1; }
    return (*s >> (n - 1)) & 1;
}
int __register_atfork(void (*prepare)(void), void (*parent)(void),
                      void (*child)(void), void *dso) {
    (void)dso;
    return pthread_atfork(prepare, parent, child);
}
int pthread_condattr_setclock(pthread_condattr_t *attr, clockid_t clock) {
    (void)attr;
    // Bionic 4.1 uses real time for POSIX timed waits.
    return clock == CLOCK_REALTIME ? 0 : clock == CLOCK_MONOTONIC ? ENOTSUP : EINVAL;
}

struct cleanup { void (*destroy)(void *); void *object; struct cleanup *next; };
static pthread_key_t destructors;
static pthread_once_t once = PTHREAD_ONCE_INIT;
static void on_exit_thread(void *head) {
    while (head) {
        struct cleanup *entry = head;
        head = entry->next;
        entry->destroy(entry->object);
        free(entry);
    }
}
static void make_key(void) {
    if (pthread_key_create(&destructors, on_exit_thread)) abort();
}
int __cxa_thread_atexit_impl(void (*destroy)(void *), void *object, void *dso) {
    (void)dso;
    if (pthread_once(&once, make_key)) return -1;
    struct cleanup *item = malloc(sizeof *item);
    if (!item) return -1;
    *item = (struct cleanup){destroy, object, pthread_getspecific(destructors)};
    if (!pthread_setspecific(destructors, item)) return 0;
    free(item);
    return -1;
}

// API 16 has no public dynamic-loader iterator. Only inspect the worker's
// own readable, file-backed ELF mappings while the probe owns its libraries.
int dl_iterate_phdr(int (*fn)(struct dl_phdr_info *, size_t, void *), void *arg) {
    FILE *maps = fopen("/proc/self/maps", "r");
    if (!maps) return -1;
    char line[1024];
    int result = 0;
    while (fgets(line, sizeof line, maps)) {
        unsigned start, end, offset;
        int path = 0;
        if (sscanf(line, "%x-%x r%*3s %x %*s %*s %n", &start, &end, &offset, &path) != 3 ||
            offset || !path || line[path] != '/' || end <= start || end - start < sizeof(Elf32_Ehdr))
            continue;
        char *name = line + path;
        name[strcspn(name, "\n")] = 0;
        size_t len = strlen(name);
        if (len < 4 || strcmp(name + len - 3, ".so")) continue;
        const Elf32_Ehdr *eh = (const Elf32_Ehdr *)start;
        if (memcmp(eh->e_ident, ELFMAG, SELFMAG) || eh->e_machine != EM_ARM ||
            eh->e_phentsize != sizeof(Elf32_Phdr) || eh->e_phoff > end - start ||
            eh->e_phnum > (end - start - eh->e_phoff) / sizeof(Elf32_Phdr)) continue;
        struct dl_phdr_info info = {.dlpi_addr = start, .dlpi_name = name,
            .dlpi_phdr = (Elf32_Phdr *)(start + eh->e_phoff), .dlpi_phnum = eh->e_phnum};
        result = fn(&info, sizeof info, arg);
        if (result) break;
    }
    fclose(maps);
    return result;
}
