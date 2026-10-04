// libc functions picoM8 needs that Circle's lib/util.cpp does not have.
//
// Circle builds with STDLIB_SUPPORT=1 (libgcc only): newlib's headers are
// visible, but the implementations of memcpy/strlen/malloc/... come from
// Circle itself. What is missing is added here, kept small:
//   vsnprintf/snprintf  flags - 0 + space, width, precision, * and the
//                       length modifiers hh h l ll z; conversions
//                       d i u x X o c s p %. No floating point.
//   qsort, strrchr, strcspn.
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    char *buf;
    size_t size;
    size_t len;          // characters that would have been written
} out_t;

static void out_char(out_t *o, char c) {
    if (o->len + 1 < o->size) o->buf[o->len] = c;
    ++o->len;
}

static void out_pad(out_t *o, char c, int n) {
    while (n-- > 0) out_char(o, c);
}

int vsnprintf(char *buf, size_t size, const char *fmt, va_list ap) {
    out_t o = { buf, size, 0 };

    for (; *fmt; ++fmt) {
        if (*fmt != '%') {
            out_char(&o, *fmt);
            continue;
        }
        ++fmt;

        int left = 0, zero = 0, plus = 0, space = 0;
        for (;; ++fmt) {
            if (*fmt == '-') left = 1;
            else if (*fmt == '0') zero = 1;
            else if (*fmt == '+') plus = 1;
            else if (*fmt == ' ') space = 1;
            else if (*fmt == '#') { /* ignored */ }
            else break;
        }

        int width = 0;
        if (*fmt == '*') {
            width = va_arg(ap, int);
            if (width < 0) { left = 1; width = -width; }
            ++fmt;
        } else {
            while (*fmt >= '0' && *fmt <= '9') width = width * 10 + (*fmt++ - '0');
        }

        int prec = -1;
        if (*fmt == '.') {
            ++fmt;
            prec = 0;
            if (*fmt == '*') {
                prec = va_arg(ap, int);
                ++fmt;
            } else {
                while (*fmt >= '0' && *fmt <= '9') prec = prec * 10 + (*fmt++ - '0');
            }
        }

        int lng = 0;                        // 1 = l, 2 = ll, -1 = h, -2 = hh
        if (*fmt == 'l') { lng = 1; if (*++fmt == 'l') { lng = 2; ++fmt; } }
        else if (*fmt == 'h') { lng = -1; if (*++fmt == 'h') { lng = -2; ++fmt; } }
        else if (*fmt == 'z') { lng = sizeof(size_t) > sizeof(long) ? 2 : 1; ++fmt; }

        char conv = *fmt;
        if (!conv) break;

        if (conv == '%') { out_char(&o, '%'); continue; }

        if (conv == 'c') {
            if (!left) out_pad(&o, ' ', width - 1);
            out_char(&o, (char)va_arg(ap, int));
            if (left) out_pad(&o, ' ', width - 1);
            continue;
        }

        if (conv == 's') {
            const char *s = va_arg(ap, const char *);
            if (!s) s = "(null)";
            int n = 0;
            while (s[n] && (prec < 0 || n < prec)) ++n;
            if (!left) out_pad(&o, ' ', width - n);
            for (int i = 0; i < n; ++i) out_char(&o, s[i]);
            if (left) out_pad(&o, ' ', width - n);
            continue;
        }

        // Integers.
        unsigned long long v;
        int neg = 0;
        unsigned base = 10;
        int upper = 0;

        if (conv == 'd' || conv == 'i') {
            long long sv;
            if (lng == 2) sv = va_arg(ap, long long);
            else if (lng == 1) sv = va_arg(ap, long);
            else sv = va_arg(ap, int);
            if (lng == -1) sv = (short)sv;
            if (lng == -2) sv = (signed char)sv;
            if (sv < 0) { neg = 1; v = (unsigned long long)(-(sv + 1)) + 1u; }
            else v = (unsigned long long)sv;
        } else if (conv == 'u' || conv == 'x' || conv == 'X' || conv == 'o' || conv == 'p') {
            if (conv == 'p') { v = (uintptr_t)va_arg(ap, void *); lng = 0; }
            else if (lng == 2) v = va_arg(ap, unsigned long long);
            else if (lng == 1) v = va_arg(ap, unsigned long);
            else v = va_arg(ap, unsigned int);
            if (lng == -1) v = (unsigned short)v;
            if (lng == -2) v = (unsigned char)v;
            if (conv == 'x' || conv == 'p') base = 16;
            if (conv == 'X') { base = 16; upper = 1; }
            if (conv == 'o') base = 8;
        } else {
            // Unknown conversion: print it verbatim.
            out_char(&o, '%');
            out_char(&o, conv);
            continue;
        }

        char digits[24];
        int nd = 0;
        const char *set = upper ? "0123456789ABCDEF" : "0123456789abcdef";
        do {
            digits[nd++] = set[v % base];
            v /= base;
        } while (v);
        if (prec == 0 && nd == 1 && digits[0] == '0') nd = 0;

        char sign = neg ? '-' : plus ? '+' : space ? ' ' : 0;
        const char *prefix = conv == 'p' ? "0x" : "";
        int npre = (int)strlen(prefix) + (sign ? 1 : 0);
        int nzero = prec > nd ? prec - nd : 0;
        int total = npre + nzero + nd;

        if (zero && !left && prec < 0) {
            nzero += width - total;
            if (nzero < 0) nzero = 0;
            total = npre + nzero + nd;
        }

        if (!left) out_pad(&o, ' ', width - total);
        if (sign) out_char(&o, sign);
        for (const char *p = prefix; *p; ++p) out_char(&o, *p);
        out_pad(&o, '0', nzero);
        while (nd) out_char(&o, digits[--nd]);
        if (left) out_pad(&o, ' ', width - total);
    }

    if (size) buf[o.len < size ? o.len : size - 1] = '\0';
    return (int)o.len;
}

int snprintf(char *buf, size_t size, const char *fmt, ...) {
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(buf, size, fmt, ap);
    va_end(ap);
    return n;
}

char *strrchr(const char *s, int c) {
    const char *last = NULL;
    do {
        if (*s == (char)c) last = s;
    } while (*s++);
    return (char *)last;
}

size_t strcspn(const char *s, const char *reject) {
    size_t n = 0;
    for (; s[n]; ++n)
        for (const char *r = reject; *r; ++r)
            if (s[n] == *r) return n;
    return n;
}

// Insertion sort: picoM8 sorts at most SD_FILE_LIST_MAX (64) directory
// entries, where this beats anything clever and needs no scratch memory
// beyond one element.
void qsort(void *base, size_t count, size_t size,
           int (*compar)(const void *, const void *)) {
    if (count < 2 || !size) return;
    unsigned char *a = (unsigned char *)base;
    unsigned char *tmp = (unsigned char *)malloc(size);
    if (!tmp) return;

    for (size_t i = 1; i < count; ++i) {
        memcpy(tmp, a + i * size, size);
        size_t j = i;
        while (j > 0 && compar(a + (j - 1) * size, tmp) > 0) {
            memcpy(a + j * size, a + (j - 1) * size, size);
            --j;
        }
        memcpy(a + j * size, tmp, size);
    }
    free(tmp);
}
