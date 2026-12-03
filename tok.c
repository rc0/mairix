/*
  mairix - message index builder and finder for maildir folders.

 **********************************************************************
 * Copyright (C) Richard P. Curnow  2002-2004, 2005
 *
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

/* Functions for handling tokens */

#include <assert.h>
#include <ctype.h>
#include "mairix.h"

/* Decode one UTF-8 code point at *pp and advance *pp past it.
   Returns -1 for an invalid or truncated sequence, in which case *pp
   is advanced by one byte so callers can copy the byte verbatim. */
static int utf8_decode(const unsigned char **pp)/*{{{*/
{
  const unsigned char *p = *pp;
  unsigned int c = p[0];
  unsigned int cp;
  int extra, i;

  if (c < 0x80) { *pp = p + 1; return (int) c; }
  if ((c & 0xe0) == 0xc0) { cp = c & 0x1f; extra = 1; }
  else if ((c & 0xf0) == 0xe0) { cp = c & 0x0f; extra = 2; }
  else if ((c & 0xf8) == 0xf0) { cp = c & 0x07; extra = 3; }
  else { *pp = p + 1; return -1; }

  for (i = 1; i <= extra; i++) {
    if ((p[i] & 0xc0) != 0x80) { *pp = p + 1; return -1; }
    cp = (cp << 6) | (p[i] & 0x3f);
  }
  *pp = p + extra + 1;
  return (int) cp;
}
/*}}}*/

/* Encode cp as UTF-8 at out (room for 4 bytes); returns byte count. */
static int utf8_encode(unsigned int cp, unsigned char *out)/*{{{*/
{
  if (cp < 0x80) { out[0] = cp; return 1; }
  if (cp < 0x800) {
    out[0] = 0xc0 | (cp >> 6); out[1] = 0x80 | (cp & 0x3f); return 2;
  }
  if (cp < 0x10000) {
    out[0] = 0xe0 | (cp >> 12); out[1] = 0x80 | ((cp >> 6) & 0x3f);
    out[2] = 0x80 | (cp & 0x3f); return 3;
  }
  out[0] = 0xf0 | (cp >> 18); out[1] = 0x80 | ((cp >> 12) & 0x3f);
  out[2] = 0x80 | ((cp >> 6) & 0x3f); out[3] = 0x80 | (cp & 0x3f);
  return 4;
}
/*}}}*/

/* Simple (1:1, never lengthening) Unicode case folding for the ranges
   below, following the simple mappings of Unicode CaseFolding.txt.
   Anything outside these ranges is left unchanged, which degrades to
   the old exact-byte behaviour rather than corrupting the token.
   Full folding is deliberately not done: folds that change the code
   point count (e.g. U+00DF -> "ss", U+0130 -> "i" + combining dot)
   would have to be applied identically at index and query time and
   are left for a separate, database-versioned change. */
static unsigned int utf8_casefold(unsigned int cp)/*{{{*/
{
  if (cp >= 'A' && cp <= 'Z') return cp + ('a' - 'A');
  if (cp >= 0x00c0 && cp <= 0x00de && cp != 0x00d7) return cp + 0x20;
  if (cp == 0x00b5) return 0x03bc; /* micro sign -> greek small mu */
  if (cp >= 0x0100 && cp <= 0x012e && !(cp & 1)) return cp + 1;
  if (cp == 0x0130) return cp; /* dotted capital I: no simple fold */
  if ((cp >= 0x0139 && cp <= 0x0147 && (cp & 1)) ||
      (cp >= 0x014a && cp <= 0x0176 && !(cp & 1)) ||
      (cp >= 0x0179 && cp <= 0x017d && (cp & 1)))
    return cp + 1;
  if (cp == 0x0178) return 0x00ff;
  if (cp == 0x017f) return 's'; /* long s */
  if (cp == 0x018f) return 0x0259;
  if (cp == 0x01a0 || cp == 0x01a2 || cp == 0x01a7 || cp == 0x01ac ||
      cp == 0x01b5 || cp == 0x01bc)
    return cp + 1;
  if (cp >= 0x01e2 && cp <= 0x01ec && !(cp & 1)) return cp + 1;
  if (cp >= 0x0386) {
    if (cp == 0x0386) return 0x03ac;
    if (cp >= 0x0388 && cp <= 0x038a) return cp + 0x25;
    if (cp == 0x038c) return 0x03cc;
    if (cp >= 0x038e && cp <= 0x038f) return cp + 0x3f;
    if (cp >= 0x0391 && cp <= 0x03a1) return cp + 0x20;
    if (cp >= 0x03a3 && cp <= 0x03ab) return cp + 0x20;
    if (cp == 0x03c2) return 0x03c3; /* final sigma -> sigma */
    if (cp == 0x03cf) return 0x03d7;
  }
  if (cp >= 0x0400 && cp <= 0x040f) return cp + 0x50;
  if (cp >= 0x0410 && cp <= 0x042f) return cp + 0x20;
  if (cp >= 0x0460 && cp <= 0x0481 && !(cp & 1)) return cp + 1;
  if (cp >= 0x0531 && cp <= 0x0556) return cp + 0x30; /* Armenian */
  if (cp == 0x1e9e) return 0x00df; /* capital sharp s -> sharp s */
  if (cp == 0x212a) return 'k'; /* kelvin sign */
  if (cp == 0x212b) return 0x00e5; /* angstrom sign -> a-ring */
  if (cp >= 0x10400 && cp <= 0x10427) return cp + 0x28; /* Deseret */
  if (cp >= 0x104b0 && cp <= 0x104d3) return cp + 0x28; /* Osage */
  if (cp >= 0x10a0 && cp <= 0x10c5) return cp; /* Georgian capitals: lowercase lives in another block, skip */
  return cp;
}
/*}}}*/

/* Fold the case of a UTF-8 string in place.  The result is never
   longer than the input, so no allocation is needed; invalid bytes
   are copied through unchanged.  This one function is used for both
   indexed tokens (tok.c) and query words (search.c) so the two sides
   can never drift apart. */
void utf8_tolower_str(char *str)/*{{{*/
{
  const unsigned char *rp = (const unsigned char *) str;
  unsigned char *wp = (unsigned char *) str;

  while (*rp) {
    const unsigned char *next = rp;
    int cp = utf8_decode(&next);
    if (cp < 0) {
      *wp++ = *rp++;
    } else {
      wp += utf8_encode(utf8_casefold((unsigned int) cp), wp);
      rp = next;
    }
  }
  *wp = '\0';
}
/*}}}*/

static void init_matches(struct matches *m) {/*{{{*/
  m->msginfo = NULL;
  m->n = 0;
  m->max = 0;
  m->highest = 0;
}
/*}}}*/
struct token *new_token(void)/*{{{*/
{
  struct token *result = new(struct token);
  result->text = NULL;
  init_matches(&result->match0);
  return result;
}
/*}}}*/
struct token2 *new_token2(void)/*{{{*/
{
  struct token2 *result = new(struct token2);
  result->text = NULL;
  init_matches(&result->match0);
  init_matches(&result->match1);
  return result;
}
/*}}}*/
void free_token(struct token *x)/*{{{*/
{
  if (x->text) free(x->text);
  if (x->match0.msginfo) free(x->match0.msginfo);
  free(x);
}
/*}}}*/
void free_token2(struct token2 *x)/*{{{*/
{
  if (x->text) free(x->text);
  if (x->match0.msginfo) free(x->match0.msginfo);
  if (x->match1.msginfo) free(x->match1.msginfo);
  free(x);
}
/*}}}*/
struct toktable *new_toktable(void)/*{{{*/
{
  struct toktable *result = new(struct toktable);
  result->tokens = NULL;
  result->n = 0;
  result->hwm = 0;
  result->size = 0;
  return result;
}
/*}}}*/
struct toktable2 *new_toktable2(void)/*{{{*/
{
  struct toktable2 *result = new(struct toktable2);
  result->tokens = NULL;
  result->n = 0;
  result->hwm = 0;
  result->size = 0;
  return result;
}
/*}}}*/
void free_toktable(struct toktable *x)/*{{{*/
{
  if (x->tokens) {
    int i;
    for (i=0; i<x->size; i++) {
      if (x->tokens[i]) {
        free_token(x->tokens[i]);
      }
    }
    free(x->tokens);
  }
  free(x);
}
/*}}}*/
void free_toktable2(struct toktable2 *x)/*{{{*/
{
  if (x->tokens) {
    int i;
    for (i=0; i<x->size; i++) {
      if (x->tokens[i]) {
        free_token2(x->tokens[i]);
      }
    }
    free(x->tokens);
  }
  free(x);
}
/*}}}*/
/* FIXME : This stuff really needs cleaning up. */
static void enlarge_toktable(struct toktable *table)/*{{{*/
{
  if (table->size == 0) {
    int i;
    /* initial allocation */
    table->size = 1024;
    table->mask = table->size - 1;
    table->tokens = new_array(struct token *, table->size);
    for (i=0; i<table->size; i++) {
      table->tokens[i] = NULL;
    }
  } else {
    struct token **old_tokens;
    int old_size = table->size;
    int i;
    /* reallocate */
    old_tokens = table->tokens;
    table->size <<= 1;
    table->mask = table->size - 1;
    table->tokens = new_array(struct token *, table->size);
    for (i=0; i<table->size; i++) {
      table->tokens[i] = NULL;
    }
    for (i=0; i<old_size; i++) {
      unsigned long new_index;
      if (old_tokens[i]) {
        new_index = old_tokens[i]->hashval & table->mask;
        while (table->tokens[new_index]) {
          new_index++;
          new_index &= table->mask;
        }
        table->tokens[new_index] = old_tokens[i];
      }
    }
    free(old_tokens);
  }
  table->hwm = (table->size >> 2) + (table->size >> 3); /* allow 3/8 of nodes to be used */
}
/*}}}*/
static void enlarge_toktable2(struct toktable2 *table)/*{{{*/
{
  if (table->size == 0) {
    int i;
    /* initial allocation */
    table->size = 1024;
    table->mask = table->size - 1;
    table->tokens = new_array(struct token2 *, table->size);
    for (i=0; i<table->size; i++) {
      table->tokens[i] = NULL;
    }
  } else {
    struct token2 **old_tokens;
    int old_size = table->size;
    int i;
    /* reallocate */
    old_tokens = table->tokens;
    table->size <<= 1;
    table->mask = table->size - 1;
    table->tokens = new_array(struct token2 *, table->size);
    for (i=0; i<table->size; i++) {
      table->tokens[i] = NULL;
    }
    for (i=0; i<old_size; i++) {
      unsigned long new_index;
      if (old_tokens[i]) {
        new_index = old_tokens[i]->hashval & table->mask;
        while (table->tokens[new_index]) {
          new_index++;
          new_index &= table->mask;
        }
        table->tokens[new_index] = old_tokens[i];
      }
    }
    free(old_tokens);
  }
  table->hwm = (table->size >> 2) + (table->size >> 3); /* allow 3/8 of nodes to be used */
}
/*}}}*/
static int insert_value(unsigned char *x, int val)/*{{{*/
{
  assert(val >= 0);
  if (val <= 127) {
    *x = val;
    return 1;
  } else if (val <= 16383) {
    *x++ = (val >> 8) | 0x80;
    *x   = (val & 0xff);
    return 2;
  } else {
    int a = (val >> 24);
    assert (a <= 63);
    *x++ = a | 0xc0;
    *x++ = ((val >> 16) & 0xff);
    *x++ = ((val >>  8) & 0xff);
    *x   = (val         & 0xff);
    return 4;
  }
}
/*}}}*/
void check_and_enlarge_encoding(struct matches *m)/*{{{*/
{
  if (m->n + 4 >= m->max) {
    if (m->max == 0) {
      m->max = 16;
    } else {
      m->max += (m->max >> 1);
    }
    m->msginfo = grow_array(unsigned char, m->max, m->msginfo);
  }
}
/*}}}*/
void insert_index_on_encoding(struct matches *m, int idx)/*{{{*/
{
  if (m->n == 0) {
    /* Always encode value */
    m->n += insert_value(m->msginfo + m->n, idx);
  } else {
    assert(idx >= m->highest);
    if (idx > m->highest) {
      int increment = idx - m->highest;
      m->n += insert_value(m->msginfo + m->n, increment);
    } else {
      /* token has already been seen in this file */
    }
  }
  m->highest = idx;
}
/*}}}*/
void add_token_in_file(int file_index, unsigned int hash_key, char *tok_text, struct toktable *table)/*{{{*/
{
  unsigned long hash;
  int index;
  struct token *tok;
  char *lc_tok_text;
  char *p;

  lc_tok_text = new_string((char*)tok_text);
  utf8_tolower_str(lc_tok_text);
  p = lc_tok_text + strlen(lc_tok_text);
  /* 2nd arg is string length */
  hash = hashfn((unsigned char *) lc_tok_text, p - lc_tok_text, hash_key);

  if (table->n >= table->hwm) {
    enlarge_toktable(table);
  }

  index = hash & table->mask;
  while (table->tokens[index]) {
    /* strcmp ok as text has been tolower'd earlier */
    if (!strcmp(lc_tok_text, table->tokens[index]->text))
      break;
    index++;
    index &= table->mask;
  }

  if (!table->tokens[index]) {
    /* Allocate new */
    struct token *new_tok = new_token();
    /* New token takes ownership of lc_tok_text, no need to free that later. */
    new_tok->text = (char *) lc_tok_text;
    new_tok->hashval = hash; /* save full width for later */
    table->tokens[index] = new_tok;
    ++table->n;
  } else {
    free(lc_tok_text);
  }

  tok = table->tokens[index];

  check_and_enlarge_encoding(&tok->match0);
  insert_index_on_encoding(&tok->match0, file_index);
}
/*}}}*/
void add_token2_in_file(int file_index, unsigned int hash_key, char *tok_text, struct toktable2 *table, int add_to_chain1)/*{{{*/
{
  unsigned long hash;
  int index;
  struct token2 *tok;
  char *lc_tok_text;
  char *p;

  lc_tok_text = new_string(tok_text);
  utf8_tolower_str(lc_tok_text);
  p = lc_tok_text + strlen(lc_tok_text);
  /* 2nd arg is string length */
  hash = hashfn((unsigned char *) lc_tok_text, p - lc_tok_text, hash_key);

  if (table->n >= table->hwm) {
    enlarge_toktable2(table);
  }

  index = hash & table->mask;
  while (table->tokens[index]) {
    /* strcmp ok as text has been tolower'd earlier */
    if (!strcmp(lc_tok_text, table->tokens[index]->text))
      break;
    index++;
    index &= table->mask;
  }

  if (!table->tokens[index]) {
    /* Allocate new */
    struct token2 *new_tok = new_token2();
    /* New token takes ownership of lc_tok_text, no need to free that later. */
    new_tok->text = lc_tok_text;
    new_tok->hashval = hash; /* save full width for later */
    table->tokens[index] = new_tok;
    ++table->n;
  } else {
    free(lc_tok_text);
  }

  tok = table->tokens[index];

  check_and_enlarge_encoding(&tok->match0);
  insert_index_on_encoding(&tok->match0, file_index);
  if (add_to_chain1) {
    check_and_enlarge_encoding(&tok->match1);
    insert_index_on_encoding(&tok->match1, file_index);
  }
}
/*}}}*/



