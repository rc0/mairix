/* Exhaustive checker for fold_utf8_case().
 *
 * Usage: check_casefold /path/to/CaseFolding.txt
 *
 * For every Unicode code point 0..0x10FFFF (excluding the UTF-16
 * surrogate range, which cannot appear in valid UTF-8), this program
 * encodes the code point as UTF-8, runs fold_utf8_case() on it, and
 * compares the result against the simple case folding (status C and
 * S) given in CaseFolding.txt.  It also checks that folding never
 * makes the byte string longer.
 *
 * Exit status is 0 if and only if every code point folds correctly.
 *
 * Build: cc -I.. -o check_casefold check_casefold.c ../utf8fold.c
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "utf8fold.h"

static unsigned int expected[0x110000];
static char has_mapping[0x110000];

static int encode(unsigned int cp, char *buf)
{
  unsigned char *b = (unsigned char *) buf;
  if (cp < 0x80) {
    b[0] = (unsigned char) cp;
    return 1;
  }
  if (cp < 0x800) {
    b[0] = 0xc0 | (unsigned char) (cp >> 6);
    b[1] = 0x80 | (unsigned char) (cp & 0x3f);
    return 2;
  }
  if (cp < 0x10000) {
    b[0] = 0xe0 | (unsigned char) (cp >> 12);
    b[1] = 0x80 | (unsigned char) ((cp >> 6) & 0x3f);
    b[2] = 0x80 | (unsigned char) (cp & 0x3f);
    return 3;
  }
  b[0] = 0xf0 | (unsigned char) (cp >> 18);
  b[1] = 0x80 | (unsigned char) ((cp >> 12) & 0x3f);
  b[2] = 0x80 | (unsigned char) ((cp >> 6) & 0x3f);
  b[3] = 0x80 | (unsigned char) (cp & 0x3f);
  return 4;
}

static unsigned int decode(const char *buf, int len)
{
  const unsigned char *b = (const unsigned char *) buf;
  if (len == 1) return b[0];
  if (len == 2) return ((b[0] & 0x1f) << 6) | (b[1] & 0x3f);
  if (len == 3) return ((b[0] & 0x0f) << 12) | ((b[1] & 0x3f) << 6) | (b[2] & 0x3f);
  return ((b[0] & 0x07) << 18) | ((b[1] & 0x3f) << 12) | ((b[2] & 0x3f) << 6) | (b[3] & 0x3f);
}

static void load_casefolding(const char *path)
{
  FILE *fh = fopen(path, "r");
  char line[512];
  if (!fh) {
    perror(path);
    exit(2);
  }
  while (fgets(line, sizeof(line), fh)) {
    char *hash = strchr(line, '#');
    char *save = NULL;
    char *f0, *f1, *f2;
    if (hash) *hash = '\0';
    f0 = strtok_r(line, ";", &save);
    f1 = strtok_r(NULL, ";", &save);
    f2 = strtok_r(NULL, ";", &save);
    if (!f0 || !f1 || !f2) continue;
    while (*f1 == ' ') f1++;
    if (f1[0] != 'C' && f1[0] != 'S') continue;
    if (f1[1] != ' ' && f1[1] != '\t' && f1[1] != '\0') continue;
    {
      unsigned int src = (unsigned int) strtoul(f0, NULL, 16);
      unsigned int dst = (unsigned int) strtoul(f2, NULL, 16);
      if (src < 0x110000) {
        expected[src] = dst;
        has_mapping[src] = 1;
      }
    }
  }
  fclose(fh);
}

int main(int argc, char **argv)
{
  unsigned int cp;
  unsigned long checked = 0, mapped = 0, failures = 0, exceptions = 0;

  if (argc != 2) {
    fprintf(stderr, "Usage: %s /path/to/CaseFolding.txt\n", argv[0]);
    return 2;
  }
  load_casefolding(argv[1]);

  for (cp = 0; cp <= 0x10ffff; cp++) {
    char buf[8];
    int len, newlen;
    unsigned int want, got;
    if (cp >= 0xd800 && cp <= 0xdfff) continue; /* surrogates: not valid UTF-8 */
    len = encode(cp, buf);
    buf[len] = '\0';
    fold_utf8_case(buf);
    newlen = (int) strlen(buf);
    if (newlen > len) {
      printf("FAIL U+%04X: folding lengthened %d -> %d bytes\n", cp, len, newlen);
      failures++;
      continue;
    }
    want = has_mapping[cp] ? expected[cp] : cp;
    got = decode(buf, newlen);
    /* U+023A and U+023E are the only two code points whose simple
     * case folding (to U+2C65 and U+2C66) would lengthen the UTF-8
     * encoding (2 bytes -> 3 bytes).  fold_utf8_case() never lengthens
     * a string, so both are intentionally left unchanged; count them
     * as documented exceptions, not failures. */
    if ((cp == 0x023a || cp == 0x023e) && got == cp && want != cp) {
      exceptions++;
      checked++;
      mapped++;
      continue;
    }
    if (got != want) {
      printf("FAIL U+%04X: got U+%04X, want U+%04X\n", cp, got, want);
      failures++;
    }
    checked++;
    if (has_mapping[cp]) mapped++;
  }

  printf("checked %lu code points, %lu with mappings, %lu failures, "
         "%lu documented exceptions (U+023A, U+023E)\n",
         checked, mapped, failures, exceptions);
  return failures ? 1 : 0;
}
