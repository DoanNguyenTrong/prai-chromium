// Android 4.1 has no locale objects. The two supported locales share the
// device's C number and time formats. Only character handling differs.
#include <errno.h>
#include <float.h>
#include <locale.h>
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <strings.h>
#include <time.h>
#include <wchar.h>
#include <wctype.h>

// Immutable, interned handles make replacing a base locale and freeing
// independent instances harmless. Never dereference a foreign handle.
static int c_token, utf8_token;
#define C_LOCALE ((locale_t)&c_token)
#define UTF8_LOCALE ((locale_t)&utf8_token)

static int valid(locale_t l) {
    if (l == C_LOCALE || l == UTF8_LOCALE || l == LC_GLOBAL_LOCALE) return 1;
    errno = EINVAL;
    return 0;
}

locale_t newlocale(int mask, const char *name, locale_t base) {
    if ((mask & ~LC_ALL_MASK) || !name || (base && base != C_LOCALE && base != UTF8_LOCALE)) {
        errno = EINVAL;
        return NULL;
    }
    locale_t next;
    if (!strcasecmp(name, "C") || !strcasecmp(name, "POSIX")) {
        next = C_LOCALE;
    } else if (!*name || !strcasecmp(name, "C.UTF-8") || !strcasecmp(name, "C.UTF8") ||
               !strcasecmp(name, "UTF-8") || !strcasecmp(name, "UTF8")) {
        next = UTF8_LOCALE;
    } else {
        errno = ENOENT;
        return NULL;
    }
    return (mask & LC_CTYPE_MASK) ? next : (base ? base : C_LOCALE);
}

void freelocale(locale_t l) { (void)l; }

// Use API 16 pthread keys. ELF thread-local variables need a newer loader.
struct thread_state {
    locale_t locale;
    mbstate_t decoder;
};
static pthread_once_t key_once = PTHREAD_ONCE_INIT;
static pthread_key_t key;
static int key_error;

static void make_key(void) { key_error = pthread_key_create(&key, free); }

static struct thread_state *thread_state(int create) {
    int err = pthread_once(&key_once, make_key);
    if (err || key_error) {
        errno = err ? err : key_error;
        return NULL;
    }
    struct thread_state *state = pthread_getspecific(key);
    if (!state && create) {
        state = calloc(1, sizeof(*state));
        if (!state) return NULL;
        state->locale = LC_GLOBAL_LOCALE;
        err = pthread_setspecific(key, state);
        if (err) {
            free(state);
            errno = err;
            return NULL;
        }
    }
    return state;
}

locale_t uselocale(locale_t l) {
    if (l && !valid(l)) return NULL;
    struct thread_state *state = thread_state(l != NULL);
    if (!state) return l ? NULL : LC_GLOBAL_LOCALE;
    locale_t old = state->locale;
    if (l && old != l) {
        state->locale = l;
        state->decoder = (mbstate_t){0};
    }
    return old;
}

size_t __ctype_get_mb_cur_max(void) { return uselocale(NULL) == C_LOCALE ? 1 : 4; }

// API 16 iswlower only checks the low byte. Avoid classifying unrelated
// Unicode characters as ASCII. Ranges are the maximal runs of single
// code points accepted by Python str.islower (Unicode 17.0), greedily
// grouped at constant stride 1 or 2 for interleaved case pairs.
int iswlower_l(wint_t wc, locale_t l) {
    if (!valid(l)) return 0;
    uint32_t cp = (uint32_t)wc;
    if (cp < 128) return cp >= 'a' && cp <= 'z';
    if (l == C_LOCALE || cp > 0x10ffff) return 0;
    static const struct { uint32_t first, last, step; } lower[] = {
        {0x00aa, 0x00aa, 1}, {0x00b5, 0x00b5, 1}, {0x00ba, 0x00ba, 1}, {0x00df, 0x00f6, 1},
        {0x00f8, 0x00ff, 1}, {0x0101, 0x0137, 2}, {0x0138, 0x0148, 2}, {0x0149, 0x0177, 2},
        {0x017a, 0x017e, 2}, {0x017f, 0x0180, 1}, {0x0183, 0x0185, 2}, {0x0188, 0x0188, 1},
        {0x018c, 0x018d, 1}, {0x0192, 0x0192, 1}, {0x0195, 0x0195, 1}, {0x0199, 0x019b, 1},
        {0x019e, 0x019e, 1}, {0x01a1, 0x01a5, 2}, {0x01a8, 0x01aa, 2}, {0x01ab, 0x01ad, 2},
        {0x01b0, 0x01b0, 1}, {0x01b4, 0x01b6, 2}, {0x01b9, 0x01ba, 1}, {0x01bd, 0x01bf, 1},
        {0x01c6, 0x01c6, 1}, {0x01c9, 0x01c9, 1}, {0x01cc, 0x01dc, 2}, {0x01dd, 0x01ef, 2},
        {0x01f0, 0x01f0, 1}, {0x01f3, 0x01f5, 2}, {0x01f9, 0x0233, 2}, {0x0234, 0x0239, 1},
        {0x023c, 0x023c, 1}, {0x023f, 0x0240, 1}, {0x0242, 0x0242, 1}, {0x0247, 0x024f, 2},
        {0x0250, 0x0293, 1}, {0x0296, 0x02b8, 1}, {0x02c0, 0x02c1, 1}, {0x02e0, 0x02e4, 1},
        {0x0345, 0x0345, 1}, {0x0371, 0x0373, 2}, {0x0377, 0x0377, 1}, {0x037a, 0x037d, 1},
        {0x0390, 0x0390, 1}, {0x03ac, 0x03ce, 1}, {0x03d0, 0x03d1, 1}, {0x03d5, 0x03d7, 1},
        {0x03d9, 0x03ef, 2}, {0x03f0, 0x03f3, 1}, {0x03f5, 0x03f5, 1}, {0x03f8, 0x03f8, 1},
        {0x03fb, 0x03fc, 1}, {0x0430, 0x045f, 1}, {0x0461, 0x0481, 2}, {0x048b, 0x04bf, 2},
        {0x04c2, 0x04ce, 2}, {0x04cf, 0x052f, 2}, {0x0560, 0x0588, 1}, {0x10d0, 0x10fa, 1},
        {0x10fc, 0x10ff, 1}, {0x13f8, 0x13fd, 1}, {0x1c80, 0x1c88, 1}, {0x1c8a, 0x1c8a, 1},
        {0x1d00, 0x1dbf, 1}, {0x1e01, 0x1e95, 2}, {0x1e96, 0x1e9d, 1}, {0x1e9f, 0x1eff, 2},
        {0x1f00, 0x1f07, 1}, {0x1f10, 0x1f15, 1}, {0x1f20, 0x1f27, 1}, {0x1f30, 0x1f37, 1},
        {0x1f40, 0x1f45, 1}, {0x1f50, 0x1f57, 1}, {0x1f60, 0x1f67, 1}, {0x1f70, 0x1f7d, 1},
        {0x1f80, 0x1f87, 1}, {0x1f90, 0x1f97, 1}, {0x1fa0, 0x1fa7, 1}, {0x1fb0, 0x1fb4, 1},
        {0x1fb6, 0x1fb7, 1}, {0x1fbe, 0x1fbe, 1}, {0x1fc2, 0x1fc4, 1}, {0x1fc6, 0x1fc7, 1},
        {0x1fd0, 0x1fd3, 1}, {0x1fd6, 0x1fd7, 1}, {0x1fe0, 0x1fe7, 1}, {0x1ff2, 0x1ff4, 1},
        {0x1ff6, 0x1ff7, 1}, {0x2071, 0x2071, 1}, {0x207f, 0x207f, 1}, {0x2090, 0x209c, 1},
        {0x210a, 0x210a, 1}, {0x210e, 0x210f, 1}, {0x2113, 0x2113, 1}, {0x212f, 0x212f, 1},
        {0x2134, 0x2134, 1}, {0x2139, 0x2139, 1}, {0x213c, 0x213d, 1}, {0x2146, 0x2149, 1},
        {0x214e, 0x214e, 1}, {0x2170, 0x217f, 1}, {0x2184, 0x2184, 1}, {0x24d0, 0x24e9, 1},
        {0x2c30, 0x2c5f, 1}, {0x2c61, 0x2c61, 1}, {0x2c65, 0x2c66, 1}, {0x2c68, 0x2c6c, 2},
        {0x2c71, 0x2c73, 2}, {0x2c74, 0x2c76, 2}, {0x2c77, 0x2c7d, 1}, {0x2c81, 0x2ce3, 2},
        {0x2ce4, 0x2ce4, 1}, {0x2cec, 0x2cee, 2}, {0x2cf3, 0x2cf3, 1}, {0x2d00, 0x2d25, 1},
        {0x2d27, 0x2d27, 1}, {0x2d2d, 0x2d2d, 1}, {0xa641, 0xa66d, 2}, {0xa681, 0xa69b, 2},
        {0xa69c, 0xa69d, 1}, {0xa723, 0xa72f, 2}, {0xa730, 0xa731, 1}, {0xa733, 0xa76f, 2},
        {0xa770, 0xa778, 1}, {0xa77a, 0xa77c, 2}, {0xa77f, 0xa787, 2}, {0xa78c, 0xa78e, 2},
        {0xa791, 0xa793, 2}, {0xa794, 0xa795, 1}, {0xa797, 0xa7a9, 2}, {0xa7af, 0xa7af, 1},
        {0xa7b5, 0xa7c3, 2}, {0xa7c8, 0xa7ca, 2}, {0xa7cd, 0xa7db, 2}, {0xa7f1, 0xa7f4, 1},
        {0xa7f6, 0xa7f8, 2}, {0xa7f9, 0xa7fa, 1}, {0xab30, 0xab5a, 1}, {0xab5c, 0xab69, 1},
        {0xab70, 0xabbf, 1}, {0xfb00, 0xfb06, 1}, {0xfb13, 0xfb17, 1}, {0xff41, 0xff5a, 1},
        {0x10428, 0x1044f, 1}, {0x104d8, 0x104fb, 1}, {0x10597, 0x105a1, 1}, {0x105a3, 0x105b1, 1},
        {0x105b3, 0x105b9, 1}, {0x105bb, 0x105bc, 1}, {0x10780, 0x10780, 1}, {0x10783, 0x10785, 1},
        {0x10787, 0x107b0, 1}, {0x107b2, 0x107ba, 1}, {0x10cc0, 0x10cf2, 1}, {0x10d70, 0x10d85, 1},
        {0x118c0, 0x118df, 1}, {0x16e60, 0x16e7f, 1}, {0x16ebb, 0x16ed3, 1}, {0x1d41a, 0x1d433, 1},
        {0x1d44e, 0x1d454, 1}, {0x1d456, 0x1d467, 1}, {0x1d482, 0x1d49b, 1}, {0x1d4b6, 0x1d4b9, 1},
        {0x1d4bb, 0x1d4bd, 2}, {0x1d4be, 0x1d4c3, 1}, {0x1d4c5, 0x1d4cf, 1}, {0x1d4ea, 0x1d503, 1},
        {0x1d51e, 0x1d537, 1}, {0x1d552, 0x1d56b, 1}, {0x1d586, 0x1d59f, 1}, {0x1d5ba, 0x1d5d3, 1},
        {0x1d5ee, 0x1d607, 1}, {0x1d622, 0x1d63b, 1}, {0x1d656, 0x1d66f, 1}, {0x1d68a, 0x1d6a5, 1},
        {0x1d6c2, 0x1d6da, 1}, {0x1d6dc, 0x1d6e1, 1}, {0x1d6fc, 0x1d714, 1}, {0x1d716, 0x1d71b, 1},
        {0x1d736, 0x1d74e, 1}, {0x1d750, 0x1d755, 1}, {0x1d770, 0x1d788, 1}, {0x1d78a, 0x1d78f, 1},
        {0x1d7aa, 0x1d7c2, 1}, {0x1d7c4, 0x1d7c9, 1}, {0x1d7cb, 0x1d7cb, 1}, {0x1df00, 0x1df09, 1},
        {0x1df0b, 0x1df1e, 1}, {0x1df25, 0x1df2a, 1}, {0x1e030, 0x1e06d, 1}, {0x1e922, 0x1e943, 1},
    };
    size_t lo = 0, hi = sizeof(lower) / sizeof(lower[0]);
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        if (cp < lower[mid].first) hi = mid;
        else if (cp > lower[mid].last) lo = mid + 1;
        else return lower[mid].step == 1 || !((cp - lower[mid].first) & 1);
    }
    return 0;
}

static size_t invalid_sequence(void) {
    errno = EILSEQ;
    return (size_t)-1;
}

// Store a canonical UTF-8 prefix in the first 1..3 bytes of an otherwise
// zero mbstate_t. A continuation is never NUL. Reject impossible prefixes
// immediately, even when the caller has not supplied the last byte yet.
_Static_assert(sizeof(mbstate_t) >= 4, "UTF-8 decoder needs four bytes");
static size_t decode(wchar_t *out, const char *s, size_t n, mbstate_t *state, int utf8) {
    unsigned char *prefix = (unsigned char *)state;
    size_t used = 0;
    unsigned first = prefix[0];
    if (!first) first = (unsigned char)s[used++];
    if (first < 0x80) {
        if (prefix[0]) return invalid_sequence();
        *out = (wchar_t)first;
        return used;
    }
    if (!utf8 || first < 0xc2 || first > 0xf4) return invalid_sequence();
    unsigned width = first < 0xe0 ? 2 : first < 0xf0 ? 3 : 4;
    uint32_t cp = first & (0x7fu >> width);
    prefix[0] = (unsigned char)first;
    for (unsigned i = 1; i < width; ++i) {
        unsigned byte = prefix[i];
        if (byte == 0) {
            if (used == n) return 0; // Prefix retained for the next chunk.
            byte = (unsigned char)s[used++];
        }
        if (byte < 0x80 || byte > 0xbf ||
            (i == 1 && ((first == 0xe0 && byte < 0xa0) || (first == 0xed && byte >= 0xa0) ||
                        (first == 0xf0 && byte < 0x90) || (first == 0xf4 && byte >= 0x90))))
            return invalid_sequence();
        prefix[i] = (unsigned char)byte;
        cp = (cp << 6) | (byte & 63u);
    }
    *state = (mbstate_t){0};
    *out = (wchar_t)cp;
    return used;
}

int mbtowc(wchar_t *out, const char *s, size_t n) {
    if (!s) return 0;
    if (!n) return (int)invalid_sequence();
    mbstate_t state = {0};
    wchar_t wc;
    size_t used = decode(&wc, s, n, &state, __ctype_get_mb_cur_max() > 1);
    if (!used || used == (size_t)-1) return (int)invalid_sequence();
    if (out) *out = wc;
    return wc ? (int)used : 0;
}

size_t mbsnrtowcs(wchar_t *dst, const char **src, size_t n, size_t limit, mbstate_t *state) {
    if (!src || !*src || !n || (dst && !limit)) return 0;
    if (!state) {
        struct thread_state *thread = thread_state(1);
        if (!thread) return (size_t)-1;
        state = &thread->decoder;
    }
    // In sizing mode do not consume either the input or the restart state.
    mbstate_t saved = *state;
    if (!dst) state = &saved;
    const char *s = *src;
    int utf8 = __ctype_get_mb_cur_max() > 1;
    size_t count = 0;
    while (n && (!dst || count < limit)) {
        wchar_t wc;
        size_t used = decode(&wc, s, n, state, utf8);
        if (used == (size_t)-1) {
            *state = (mbstate_t){0};
            if (dst) *src = s;
            return used;
        }
        if (!used) {
            s += n;
            break;
        }
        if (dst) dst[count] = wc;
        if (!wc) {
            s = NULL;
            break;
        }
        ++count;
        s += used;
        n -= used;
    }
    if (dst) *src = s;
    return count;
}

size_t wcsnrtombs(char *dst, const wchar_t **src, size_t n, size_t limit, mbstate_t *state) {
    if (!src || !*src || !n || (dst && !limit)) return 0;
    const wchar_t *s = *src;
    int utf8 = __ctype_get_mb_cur_max() > 1;
    size_t count = 0;
    while (n && (!dst || count < limit)) {
        uint32_t cp = (uint32_t)*s;
        if ((!utf8 && cp >= 0x80) || cp > 0x10ffff || (cp >= 0xd800 && cp <= 0xdfff)) {
            if (dst) *src = s;
            return invalid_sequence();
        }
        unsigned width = cp < 0x80 ? 1 : cp < 0x800 ? 2 : cp < 0x10000 ? 3 : 4;
        if (dst) {
            if (limit - count < width) break;
            uint32_t bits = cp;
            for (unsigned i = width - 1; i; --i) {
                dst[count + i] = (char)(0x80 | (bits & 63));
                bits >>= 6;
            }
            unsigned lead = width == 1 ? 0 : width == 2 ? 0xc0 : width == 3 ? 0xe0 : 0xf0;
            dst[count] = (char)(lead | bits);
        }
        if (!cp) {
            s = NULL;
            break;
        }
        count += width;
        ++s;
        --n;
    }
    if (dst) {
        if (state) *state = (mbstate_t){0};
        *src = s;
    }
    return count;
}

double atof(const char *s) { return strtod(s, NULL); }

float strtof(const char *s, char **end) {
    double value = strtod(s, end);
    float result = (float)value;
    if (__builtin_isfinite(value) && (!__builtin_isfinite(result) ||
        (__builtin_fabsf(result) < FLT_MIN && (double)result != value))) errno = ERANGE;
    return result;
}

// On 32-bit Android long double has the same precision as double.
long double strtold_l(const char *s, char **end, locale_t l) {
    return valid(l) ? strtod(s, end) : 0;
}
// Before API 26 the NDK declares static inline versions. Give the exported
// functions distinct C names while type-checking against those declarations.
__typeof__(strtod_l) prai_strtod_l __asm__("strtod_l");
__typeof__(strtof_l) prai_strtof_l __asm__("strtof_l");
double prai_strtod_l(const char *s, char **end, locale_t l) {
    return valid(l) ? strtod(s, end) : 0;
}
float prai_strtof_l(const char *s, char **end, locale_t l) {
    return valid(l) ? strtof(s, end) : 0;
}
long long strtoll_l(const char *s, char **end, int base, locale_t l) {
    return valid(l) ? strtoll(s, end, base) : 0;
}
unsigned long long strtoull_l(const char *s, char **end, int base, locale_t l) {
    return valid(l) ? strtoull(s, end, base) : 0;
}
size_t strftime_l(char *dst, size_t n, const char *fmt, const struct tm *tm, locale_t l) {
    return valid(l) ? strftime(dst, n, fmt, tm) : 0;
}
