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

#ifndef UTF8FOLD_H
#define UTF8FOLD_H

/* Fold a NUL-terminated UTF-8 string to lowercase in place, using the
 * Unicode simple case folding mappings (CaseFolding.txt, status C and
 * S).  The same function is used both when indexing tokens and when
 * canonicalising search terms, so the two sides always agree.
 *
 * Properties:
 *  - Bytes that are not part of a valid UTF-8 sequence (e.g. raw
 *    Latin-1 bytes in old mail) are passed through unchanged.
 *  - The folded string is never longer, in bytes, than the original:
 *    a character whose folded form would need more bytes is left
 *    unchanged.  For most characters simple case folding preserves
 *    the UTF-8 length anyway (a few, such as U+212A KELVIN SIGN,
 *    become shorter); the only two code points in Unicode 16 whose
 *    simple folding would grow the UTF-8 encoding, U+023A and
 *    U+023E, are therefore left unfolded.  Indexing and searching use
 *    this same function, so behaviour stays consistent.
 *  - No heap allocation is performed.
 */
void fold_utf8_case(char *s);

#endif
