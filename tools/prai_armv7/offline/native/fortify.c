// Checked Bionic entry points absent from Android 4.1 libc. Build this unit
// without _FORTIFY_SOURCE so calls to the underlying libc do not recurse.
#include <fcntl.h>
#include <limits.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <unistd.h>

// The compiler uses SIZE_MAX when the object size is unknown.
static void check_size(size_t count, size_t capacity) {
    if (count > capacity) abort();
}

static void check_io(size_t count, size_t capacity) {
    if (count > SSIZE_MAX) abort();
    check_size(count, capacity);
}

static void check_fd(int fd, size_t capacity) {
    if (fd < 0 || fd >= FD_SETSIZE || capacity < sizeof(fd_set)) abort();
}

// Bionic's public FD_* macros always call these checked entry points.
void __FD_CLR_chk(int fd, fd_set *set, size_t capacity) {
    check_fd(fd, capacity);
    __FD_CLR(fd, set);
}

int __FD_ISSET_chk(int fd, const fd_set *set, size_t capacity) {
    check_fd(fd, capacity);
    return __FD_ISSET(fd, set);
}

void __FD_SET_chk(int fd, fd_set *set, size_t capacity) {
    check_fd(fd, capacity);
    __FD_SET(fd, set);
}

struct cmsghdr *__cmsg_nxthdr(struct msghdr *msg, struct cmsghdr *current) {
    // Invalid or truncated control data ends iteration, just like a final
    // header. Validate offsets before reading or advancing past the header.
    uintptr_t base = (uintptr_t)msg->msg_control;
    uintptr_t pos = (uintptr_t)current;
    if (!base || pos < base || msg->msg_controllen > UINTPTR_MAX - base) return NULL;
    if (pos % _Alignof(struct cmsghdr) != 0) return NULL;
    size_t offset = pos - base;
    if (offset > msg->msg_controllen) return NULL;
    size_t remaining = msg->msg_controllen - offset;
    if (remaining < sizeof(*current)) return NULL;

    size_t length = current->cmsg_len;
    if (length < sizeof(*current) || length > remaining) return NULL;
    size_t step = CMSG_ALIGN(length);
    if (step < length || step > remaining - sizeof(*current)) return NULL;
    return (struct cmsghdr *)(pos + step);
}

size_t __fwrite_chk(const void *src, size_t size, size_t count, FILE *stream,
                    size_t capacity) {
    size_t bytes;
    if (__builtin_mul_overflow(size, count, &bytes)) abort();
    check_size(bytes, capacity);
    return fwrite(src, size, count, stream);
}

void *__memcpy_chk(void *dst, const void *src, size_t count, size_t capacity) {
    check_size(count, capacity);
    return memcpy(dst, src, count);
}

void *__memmove_chk(void *dst, const void *src, size_t count, size_t capacity) {
    check_size(count, capacity);
    return memmove(dst, src, count);
}

void *__memset_chk(void *dst, int value, size_t count, size_t capacity) {
    check_io(count, capacity);
    return memset(dst, value, count);
}

static void check_open_flags(int flags) {
    // O_DIRECTORY alone is legal and shares a bit with O_TMPFILE.
    if ((flags & O_CREAT) || (flags & O_TMPFILE) == O_TMPFILE) abort();
}

int __open_2(const char *path, int flags) {
    check_open_flags(flags);
    return open(path, flags);
}

int __openat_2(int dirfd, const char *path, int flags) {
    check_open_flags(flags);
    return openat(dirfd, path, flags);
}

ssize_t __pread64_chk(int fd, void *buf, size_t count, off64_t offset, size_t capacity) {
    check_io(count, capacity);
    return pread64(fd, buf, count, offset);
}

ssize_t __pread_chk(int fd, void *buf, size_t count, off_t offset, size_t capacity) {
    check_io(count, capacity);
    return pread(fd, buf, count, offset);
}

ssize_t __pwrite64_chk(int fd, const void *buf, size_t count, off64_t offset,
                       size_t capacity) {
    check_io(count, capacity);
    return pwrite64(fd, buf, count, offset);
}

ssize_t __read_chk(int fd, void *buf, size_t count, size_t capacity) {
    check_io(count, capacity);
    return read(fd, buf, count);
}

ssize_t __sendto_chk(int fd, const void *buf, size_t count, size_t capacity,
                     int flags, const struct sockaddr *addr, socklen_t addrlen) {
    check_io(count, capacity);
    return sendto(fd, buf, count, flags, addr, addrlen);
}

char *__strchr_chk(const char *s, int value, size_t capacity) {
    for (size_t i = 0; i < capacity; ++i) {
        if (s[i] == (char)value) return (char *)(s + i);
        if (s[i] == '\0') return NULL;
    }
    abort();
}

size_t __strlcpy_chk(char *dst, const char *src, size_t size, size_t capacity) {
    check_size(size, capacity);
    return strlcpy(dst, src, size);
}

size_t __strlen_chk(const char *s, size_t capacity) {
    if (capacity == SIZE_MAX) return strlen(s);
    size_t len = strnlen(s, capacity);
    if (len == capacity) abort();
    return len;
}

char *__strncat_chk(char *dst, const char *src, size_t count, size_t capacity) {
    size_t used = __strlen_chk(dst, capacity);
    size_t avail = capacity - used;
    size_t bytes = strnlen(src, count < avail ? count : avail);
    if (bytes == avail) abort();
    memcpy(dst + used, src, bytes);
    dst[used + bytes] = '\0';
    return dst;
}

char *__strncpy_chk2(char *dst, const char *src, size_t count,
                     size_t dst_capacity, size_t src_capacity) {
    check_size(count, dst_capacity);
    if (count <= src_capacity) return strncpy(dst, src, count);
    // A shorter source object is valid when it contains a terminator.
    size_t bytes = strnlen(src, src_capacity);
    if (bytes == src_capacity) abort();
    memcpy(dst, src, bytes);
    memset(dst + bytes, 0, count - bytes);
    return dst;
}

int __vsnprintf_chk(char *dst, size_t size, int flags, size_t capacity,
                     const char *format, va_list args) {
    (void)flags; // Reserved by the Bionic ABI.
    check_size(size, capacity);
    return vsnprintf(dst, size, format, args);
}

ssize_t __write_chk(int fd, const void *buf, size_t count, size_t capacity) {
    check_io(count, capacity);
    return write(fd, buf, count);
}
