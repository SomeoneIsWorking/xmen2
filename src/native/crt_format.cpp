#include "crt_format.h"

#include "crt_internal.h"
#include "guest_memory.h"
#include "x2_log.h"
#include "x86rt.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <algorithm>
#include <utility>
#include <vector>

namespace x2::native {

/* ---- the format walker -------------------------------------------------
 *
 * A va_list on x86-32 cdecl IS a pointer into the guest stack: arguments are
 * pushed right-to-left, each padded to 4 bytes, doubles taking 8. So the
 * varargs family does not need a synthesised va_list at all -- it needs this,
 * a walk of the format string that pulls each argument from guest memory by
 * hand and formats it one directive at a time with the host's snprintf.
 *
 * Everything it cannot handle STOPS by name. That matters more here than
 * usual: the alternative to refusing an unknown conversion is emitting
 * something plausible into a string the game then uses as a path, a key or a
 * displayed line, and the damage would surface far away from the cause.
 */
static uint32_t g_vfmt_va; /* the walking guest va pointer */

static uint32_t va_dword(void) {
  uint32_t v = RD32(g_vfmt_va);
  g_vfmt_va += 4u;
  return v;
}
static uint64_t va_qword(void) {
  uint64_t lo = RD32(g_vfmt_va), hi = RD32(g_vfmt_va + 4u);
  g_vfmt_va += 8u;
  return lo | (hi << 32);
}
static double va_double(void) {
  union {
    uint64_t u;
    double d;
  } u;
  u.u = va_qword();
  return u.d;
}

/*
 * Whether MSVCR71's _output classifies ch as CH_OTHER. Its __lookuptable
 * (msvcr71.dll file offset 0x40958, ' '..'x') sends CH_OTHER from every
 * directive state back to ST_NORMAL, which writes the character literally;
 * characters outside the table are CH_OTHER too. Everything else after '%' is
 * a flag, width, precision, size or type the walker must handle by name.
 */
static int msvcr71_printf_other(char ch) {
  return ch != 0 && !strchr("%.*0123456789 #+-"    /* directive syntax */
                            "FILNhlw"              /* CH_SIZE */
                            "BCEGSXZcdefginopsux", /* CH_TYPE */
                            ch);
}

/* The guest buffer a printf fills: counts everything, stores what fits. */
struct FormatOutput {
  char *out;
  size_t cap;
  size_t used = 0;

  void put(const char *text, size_t n) {
    if (used + 1 < cap) {
      memcpy(out + used, text, std::min(n, cap - 1 - used));
    }
    used += n;
  }
  void put(char ch) { put(&ch, 1); }
};

/* One directive through the host's snprintf. Most fit the stack buffer; a long
   %s or a wide field is formatted again into one of its own length. */
template <class T>
static bool put_directive(FormatOutput &to, const char *spec, T value) {
  char fixed[512];
  const int n = snprintf(fixed, sizeof fixed, spec, value);
  if (n < 0) {
    return false;
  }
  if ((size_t)n < sizeof fixed) {
    to.put(fixed, (size_t)n);
    return true;
  }
  std::vector<char> whole((size_t)n + 1u);
  const int again = snprintf(whole.data(), whole.size(), spec, value);
  if (again < 0) {
    return false;
  }
  to.put(whole.data(), std::min((size_t)again, whole.size() - 1u));
  return true;
}

/* A width or precision, from the format or from the argument list. The digits
   are bounded because spec is: 9 of them already exceed any real field. */
static int spec_number(char *spec, int si, const char **p) {
  int digits = 0;
  while (**p >= '0' && **p <= '9') {
    if (digits++ < 9) {
      spec[si++] = **p;
    }
    ++*p;
  }
  return si;
}

/*
 * Returns the length that WOULD have been written (snprintf semantics), and
 * writes at most cap bytes including the NUL. MSVC's _snprintf family differs
 * from C99 -- it returns -1 on truncation and does not always NUL-terminate --
 * so the callers below adjust rather than this doing it two ways.
 */
int guest_vformat(char *out, size_t cap, const char *fmt, uint32_t va) {
  FormatOutput to{out, cap};
  const char *p = fmt;
  g_vfmt_va = va;
  if (!fmt) {
    crt_unimpl("_vsnprintf", "the format string pointer is NULL");
    return -1;
  }
  while (*p) {
    /* '%', 8 flags, a signed width, '.', a precision, "ll", the type. */
    char spec[48];
    int si = 0, flags = 0, lng = 0;
    bool ok = true;
    if (*p != '%') {
      const size_t literal = strcspn(p, "%");
      to.put(p, literal);
      p += literal;
      continue;
    }
    spec[si++] = *p++; /* '%' */
    if (*p == '%') {
      to.put(*p++);
      continue;
    }
    while (*p && strchr("-+ #0", *p)) {
      if (flags++ < 8) {
        spec[si++] = *p;
      }
      p++;
    }
    if (*p == '*') {
      p++;
      si +=
          snprintf(spec + si, sizeof spec - (size_t)si, "%d", (int)va_dword());
    } else {
      si = spec_number(spec, si, &p);
    }
    if (*p == '.') {
      p++;
      if (*p == '*') {
        const int precision = (int)va_dword();
        p++;
        /* A negative one counts as absent. */
        if (precision >= 0) {
          si += snprintf(spec + si, sizeof spec - (size_t)si, ".%d", precision);
        }
      } else {
        spec[si++] = '.';
        si = spec_number(spec, si, &p);
      }
    }
    /* length modifiers; MSVC also spells 64-bit as I64 */
    if (p[0] == 'I' && p[1] == '6' && p[2] == '4') {
      lng = 2;
      p += 3;
    } else if (p[0] == 'l' && p[1] == 'l') {
      lng = 2;
      p += 2;
    } else if (*p == 'l' || *p == 'L' || *p == 'h') {
      p++;
    }
    const char type = *p;
    if (lng == 2 && type && strchr("diuxXo", type)) {
      spec[si++] = 'l';
      spec[si++] = 'l';
    }
    spec[si++] = type;
    spec[si] = 0;
    switch (type) {
    case 'd':
    case 'i':
    case 'u':
    case 'x':
    case 'X':
    case 'o':
      ok = lng == 2 ? put_directive(to, spec, (long long)va_qword())
                    : put_directive(to, spec, (int)va_dword());
      break;
    case 'f':
    case 'F':
    case 'e':
    case 'E':
    case 'g':
    case 'G':
      ok = put_directive(to, spec, va_double());
      break;
    case 'c':
      ok = put_directive(to, spec, (int)(va_dword() & 0xFF));
      break;
    case 'p':
      ok = put_directive(to, spec, (void *)(uintptr_t)va_dword());
      break;
    case 's': {
      const uint32_t text = va_dword();
      /* A NULL string is printed as MSVC prints it rather than crashing
         the host on a guest bug. */
      ok = put_directive(to, spec,
                         text ? guest_memory_as<const char>(text) : "(null)");
      break;
    }
    default:
      if (msvcr71_printf_other(type)) {
        /* MSVCR71 drops the pending directive and prints the character
           itself (XMen2.exe's "%s%[%s]%s" relies on this for a literal
           '['). Star arguments were already consumed, as MSVCR71 does. */
        to.put(type);
        break;
      }
      /* Refuse: see the header comment. The conversion is named so the
         next one can be added deliberately. */
      x2_log_error("crt: format walker met %%%c, which it does not "
                   "implement -- refusing rather than inventing "
                   "output for it\n",
                   type ? type : '?');
      crt_unimpl("_vsnprintf", "unimplemented printf conversion");
      return -1;
    }
    if (!ok) {
      return -1;
    }
    p++;
  }
  if (cap) {
    out[std::min(to.used, cap - 1u)] = 0;
  }
  return (int)to.used;
}

/* No input is this long, and a width at the limit times ten still fits. */
constexpr int kScanWidthLimit = 100000000;

/* The characters a scanset, `%[abc]` or `%[^\n]`, accepts. `]` is a member
   right after `[` or `[^`; `end` is the closing one, NULL without one. */
struct ScanSet {
  bool has[256] = {};
  const char *end = NULL;
};

static ScanSet parse_scan_set(const char *q) {
  ScanSet set;
  const bool negated = *q == '^';
  if (negated)
    q++;
  const char *const first = q;
  while (*q && (*q != ']' || q == first)) {
    unsigned low = (unsigned char)*q, high = low;
    if (q[1] == '-' && q[2] && q[2] != ']') {
      high = (unsigned char)q[2];
      q += 2;
    }
    if (high < low)
      std::swap(low, high);
    for (; low <= high; low++)
      set.has[low] = true;
    q++;
  }
  if (*q == ']')
    set.end = q;
  if (negated)
    for (bool &member : set.has)
      member = !member;
  return set;
}

/* How many leading characters `accepts` takes, up to `width` when given. */
template <class Accepts>
static int scan_run(const char *in, int width, Accepts accepts) {
  int length = 0;
  while (in[length] && (!width || length < width) &&
         accepts((unsigned char)in[length]))
    length++;
  return length;
}

/* Straight from the input to the guest's own buffer: the guest chose its size,
   and no host buffer stands between for a long input to overrun. */
static void store_scanned(uint32_t to, const char *text, int length) {
  memmove(guest_memory_pointer(to), text, (size_t)length);
  WR8(to + (uint32_t)length, 0);
}

/* ---- the scanf walker --------------------------------------------------
 *
 * The mirror of guest_vformat: one directive at a time, with the host's sscanf
 * doing the actual conversion and "%n" reporting how much input it consumed, so
 * the position advances by what really matched rather than by a guess.
 *
 * The results go to POINTERS pulled from the guest stack, and the width of each
 * store matters -- writing four bytes for a %hd would corrupt whatever follows
 * it in the guest's struct. So each conversion writes exactly its own size.
 *
 * As with the printf side, a conversion this does not implement STOPS by name.
 * A scanf that silently matches nothing returns a count the caller believes,
 * and the caller then uses uninitialised locals.
 */
int guest_vsscanf(const char *in, const char *fmt, uint32_t va) {
  int filled = 0, pos = 0, n;
  const char *p = fmt;
  char spec[32];
  if (!in || !fmt) {
    crt_unimpl("sscanf", "the input or format pointer is NULL");
    return -1;
  }
  g_vfmt_va = va;
  while (*p) {
    if (isspace((unsigned char)*p)) {
      while (isspace((unsigned char)in[pos]))
        pos++;
      p++;
      continue;
    }
    if (*p != '%') {
      /* A literal must match, and a mismatch ends the scan -- that is
         how the caller learns the input was not what it expected. */
      if (in[pos] != *p)
        return filled;
      pos++;
      p++;
      continue;
    }
    p++;
    if (*p == '%') {
      if (in[pos] != '%')
        return filled;
      pos++;
      p++;
      continue;
    }
    {
      int suppress = 0, width = 0, lng = 0, si = 0, consumed = 0;
      if (*p == '*') {
        suppress = 1;
        p++;
      }
      while (*p >= '0' && *p <= '9')
        width = std::min(width * 10 + (*p++ - '0'), kScanWidthLimit);
      if (p[0] == 'l' && p[1] == 'l') {
        lng = 2;
        p += 2;
      } else if (*p == 'l' || *p == 'L') {
        lng = 1;
        p++;
      } else if (*p == 'h') {
        lng = -1;
        p++;
      }

      spec[si++] = '%';
      if (width)
        si += snprintf(spec + si, sizeof spec - si, "%d", width);

      switch (*p) {
      case 'd':
      case 'i':
      case 'u':
      case 'x':
      case 'X':
      case 'o': {
        long long v = 0;
        spec[si++] = 'l';
        spec[si++] = 'l';
        spec[si++] = *p;
        snprintf(spec + si, sizeof spec - si, "%%n");
        n = sscanf(in + pos, spec, &v, &consumed);
        if (n < 1)
          return filled;
        pos += consumed;
        if (!suppress) {
          uint32_t dst = va_dword();
          if (lng == 2) {
            WR32(dst, (uint32_t)v);
            WR32(dst + 4u, (uint32_t)((uint64_t)v >> 32));
          } else if (lng == -1)
            WR16(dst, (uint16_t)v);
          else
            WR32(dst, (uint32_t)v);
          filled++;
        }
        break;
      }
      case 'f':
      case 'e':
      case 'g':
      case 'E':
      case 'G': {
        double v = 0;
        spec[si++] = 'l';
        spec[si++] = 'f';
        snprintf(spec + si, sizeof spec - si, "%%n");
        n = sscanf(in + pos, spec, &v, &consumed);
        if (n < 1)
          return filled;
        pos += consumed;
        if (!suppress) {
          uint32_t dst = va_dword();
          /* `%f` stores a float and `%lf` a double -- a four-byte
             store for a double would leave half the value behind. */
          if (lng) {
            double dv = v;
            memcpy(guest_memory_pointer(dst), &dv, 8);
          } else {
            float fv = (float)v;
            memcpy(guest_memory_pointer(dst), &fv, 4);
          }
          filled++;
        }
        break;
      }
      case 's': {
        while (isspace((unsigned char)in[pos]))
          pos++;
        const int length = scan_run(
            in + pos, width, [](unsigned char ch) { return !isspace(ch); });
        if (!length)
          return filled;
        if (!suppress) {
          store_scanned(va_dword(), in + pos, length);
          filled++;
        }
        pos += length;
        break;
      }
      case '[': {
        const ScanSet set = parse_scan_set(p + 1);
        if (!set.end) {
          x2_log_error("crt: scanf walker met an unterminated "
                       "%%[ scanset in format \"%s\" -- "
                       "refusing\n",
                       fmt);
          crt_unimpl("sscanf", "unterminated scanset");
          return -1;
        }
        const int length = scan_run(
            in + pos, width, [&set](unsigned char ch) { return set.has[ch]; });
        if (!length)
          return filled;
        if (!suppress) {
          store_scanned(va_dword(), in + pos, length);
          filled++;
        }
        pos += length;
        p = set.end; /* the switch advances past the ']' below */
        break;
      }
      case 'c': {
        int w = width ? width : 1, k;
        if (!in[pos])
          return filled;
        if (!suppress) {
          uint32_t dst = va_dword();
          for (k = 0; k < w && in[pos + k]; k++)
            WR8(dst + (uint32_t)k, (uint8_t)in[pos + k]);
          filled++;
        }
        for (k = 0; k < w && in[pos]; k++)
          pos++;
        break;
      }
      default:
        x2_log_error("crt: scanf walker met %%%c in format \"%s\", "
                     "which it does not implement -- refusing rather "
                     "than reporting a match it did not make\n",
                     *p ? *p : '?', fmt);
        crt_unimpl("sscanf", "unimplemented scanf conversion");
        return -1;
      }
      p++;
    }
  }
  return filled;
}

} // namespace x2::native
