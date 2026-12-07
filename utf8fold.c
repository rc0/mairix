/*
  mairix - message index builder and finder for maildir folders.

 **********************************************************************
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of version 2 of the GNU General Public License as
 * published by the Free Software Foundation.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License along
 * with this program; if not, write to the Free Software Foundation, Inc.,
 * 51 Franklin Street, Fifth Floor, Boston, MA 02110-1301 USA.
 *
 **********************************************************************
 */

/* Unicode simple case folding for UTF-8 strings.
 *
 * The mapping table in utf8fold_table.inc is generated from the
 * Unicode Character Database (CaseFolding.txt, Unicode 16.0.0) by
 * tools/generate_casefold.py; only the simple (status C and S)
 * mappings are used.
 */

#include "utf8fold.h"

#include "utf8fold_table.inc"

#define ARRAY_LEN(x) (sizeof(x) / sizeof((x)[0]))

/* Look up the simple case folding of a code point.
 * Returns the code point itself if it has no folding mapping. */
static unsigned int fold_codepoint(unsigned int cp)/*{{{*/
{
  unsigned int lo, hi, mid;

  /* Ranges first: they are sorted by first code point and disjoint. */
  lo = 0;
  hi = ARRAY_LEN(fold_ranges);
  while (lo < hi) {
    mid = (lo + hi) / 2;
    if (cp < fold_ranges[mid].first) {
      hi = mid;
    } else if (cp > fold_ranges[mid].last) {
      lo = mid + 1;
    } else {
      return (unsigned int) ((int) cp + fold_ranges[mid].delta);
    }
  }

  /* Then the individual mappings, also sorted. */
  lo = 0;
  hi = ARRAY_LEN(fold_singles);
  while (lo < hi) {
    mid = (lo + hi) / 2;
    if (cp < fold_singles[mid].src) {
      hi = mid;
    } else if (cp > fold_singles[mid].src) {
      lo = mid + 1;
    } else {
      return fold_singles[mid].dst;
    }
  }

  return cp;
}
/*}}}*/

/* Decode the UTF-8 sequence starting at p (which points into a
 * NUL-terminated string, so reads stop at the terminator).
 * On success returns the sequence length (1-4) and stores the code
 * point in *cp.  Returns 0 if the bytes at p are not a valid,
 * non-overlong UTF-8 sequence for a scalar value <= U+10FFFF. */
static int decode_utf8(const unsigned char *p, unsigned int *cp)/*{{{*/
{
  unsigned int b0 = p[0];

  if (b0 < 0x80) {
    *cp = b0;
    return 1;
  }
  if (b0 >= 0xc2 && b0 <= 0xdf) {
    if ((p[1] & 0xc0) != 0x80) return 0;
    *cp = ((b0 & 0x1f) << 6) | (p[1] & 0x3f);
    return 2;
  }
  if (b0 >= 0xe0 && b0 <= 0xef) {
    unsigned int b1 = p[1];
    if ((b1 & 0xc0) != 0x80) return 0;
    if (b0 == 0xe0 && b1 < 0xa0) return 0; /* overlong */
    if (b0 == 0xed && b1 > 0x9f) return 0; /* UTF-16 surrogate */
    if ((p[2] & 0xc0) != 0x80) return 0;
    *cp = ((b0 & 0x0f) << 12) | ((b1 & 0x3f) << 6) | (p[2] & 0x3f);
    return 3;
  }
  if (b0 >= 0xf0 && b0 <= 0xf4) {
    unsigned int b1 = p[1];
    if ((b1 & 0xc0) != 0x80) return 0;
    if (b0 == 0xf0 && b1 < 0x90) return 0; /* overlong */
    if (b0 == 0xf4 && b1 > 0x8f) return 0; /* > U+10FFFF */
    if ((p[2] & 0xc0) != 0x80) return 0;
    if ((p[3] & 0xc0) != 0x80) return 0;
    *cp = ((b0 & 0x07) << 18) | ((b1 & 0x3f) << 12)
        | ((p[2] & 0x3f) << 6) | (p[3] & 0x3f);
    return 4;
  }
  return 0;
}
/*}}}*/

/* Encode a code point as UTF-8 into buf (at least 4 bytes).
 * Returns the number of bytes written (1-4). */
static int encode_utf8(unsigned int cp, unsigned char *buf)/*{{{*/
{
  if (cp < 0x80) {
    buf[0] = (unsigned char) cp;
    return 1;
  }
  if (cp < 0x800) {
    buf[0] = 0xc0 | (unsigned char) (cp >> 6);
    buf[1] = 0x80 | (unsigned char) (cp & 0x3f);
    return 2;
  }
  if (cp < 0x10000) {
    buf[0] = 0xe0 | (unsigned char) (cp >> 12);
    buf[1] = 0x80 | (unsigned char) ((cp >> 6) & 0x3f);
    buf[2] = 0x80 | (unsigned char) (cp & 0x3f);
    return 3;
  }
  buf[0] = 0xf0 | (unsigned char) (cp >> 18);
  buf[1] = 0x80 | (unsigned char) ((cp >> 12) & 0x3f);
  buf[2] = 0x80 | (unsigned char) ((cp >> 6) & 0x3f);
  buf[3] = 0x80 | (unsigned char) (cp & 0x3f);
  return 4;
}
/*}}}*/

void fold_utf8_case(char *s)/*{{{*/
{
  unsigned char *r = (unsigned char *) s;
  unsigned char *w = (unsigned char *) s;

  while (*r) {
    unsigned int cp;
    int len = decode_utf8(r, &cp);
    if (len == 0) {
      /* Not valid UTF-8 (e.g. a raw Latin-1 byte): copy as-is. */
      *w++ = *r++;
    } else {
      unsigned int folded = fold_codepoint(cp);
      unsigned char buf[4];
      int flen = encode_utf8(folded, buf);
      if (flen <= len) {
        int i;
        for (i = 0; i < flen; i++) *w++ = buf[i];
      } else {
        /* Defensive: never let folding lengthen the string. */
        int i;
        for (i = 0; i < len; i++) *w++ = r[i];
      }
      r += len;
    }
  }
  *w = '\0';
}
/*}}}*/
