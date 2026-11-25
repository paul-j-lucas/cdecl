/*
**      cdecl -- C gibberish translator
**      src/util.c
**
**      Copyright (C) 2017-2026  Paul J. Lucas
**
**      This program is free software: you can redistribute it and/or modify
**      it under the terms of the GNU General Public License as published by
**      the Free Software Foundation, either version 3 of the License, or
**      (at your option) any later version.
**
**      This program is distributed in the hope that it will be useful,
**      but WITHOUT ANY WARRANTY; without even the implied warranty of
**      MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
**      GNU General Public License for more details.
**
**      You should have received a copy of the GNU General Public License
**      along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

/**
 * @file
 * Defines utility functions.
 */

// local
#include "pjl_config.h"                 /* must go first */
#include "util.h"
#include "cdecl.h"

/// @cond DOXYGEN_IGNORE

// standard
#include <assert.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>                     /* for UCHAR_MAX, ULLONG_MAX */
#ifndef NDEBUG
#include <signal.h>                     /* for raise(3) */
#endif /* NDEBUG */
#include <stdarg.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sysexits.h>
#include <unistd.h>                     /* for getpid(2) */

/// @endcond

////////// extern constants ///////////////////////////////////////////////////

/// @cond DOXYGEN_IGNORE
/// Otherwise Doxygen generates two entries.

char const IDENT_CHARS[] =        "ABCDEFGHIJKLMNOPQRSTUVWXYZ_" \
                                  "abcdefghijklmnopqrstuvwxyz" \
                                  "0123456789";

char const WS_CHARS[] =           " \n\t\r\f\v";

/// @endcond

/**
 * @addtogroup util-group
 * @{
 */

////////// inline functions ///////////////////////////////////////////////////

/**
 * Checks whether \a s contains only decimal digit characters.
 *
 * @param s The null-terminated string to check.
 * @return Returns `true` only if \a s contains only decimal digits.
 */
NODISCARD
static inline bool str_is_digits( char const *s ) {
  return *SKIP_CHARS( s, "0123456789" ) == '\0';
}

////////// local functions ////////////////////////////////////////////////////

/**
 * Helper function for fput_list() that, given a pointer to a pointer to an
 * array of pointer to `char`, returns the pointer to the associated string.
 *
 * @param ppelt A pointer to the pointer to the element to get the string of.
 * On return, it is incremented by the size of the element.
 * @return Returns said string or NULL if none.
 */
NODISCARD
static char const* fput_list_apc_gets( void const **ppelt ) {
  char const *const *const ps = *ppelt;
  *ppelt = ps + 1;
  return *ps;
}

/**
 * Prints \a s as a string with special characters escaped with backslashes
 * presumably to be printed within quotes.
 *
 * @param s The string to put.  If NULL, prints `null` (unquoted).
 * @param fout The `FILE` to print to.
 *
 * @sa fputs_quoted()
 */
static void fputs_escaped( char const *s, FILE *fout ) {
  assert( fout != NULL );

  if ( s == NULL ) {
    fputs( "null", fout );
    return;
  }

  for ( ; *s != '\0'; ++s ) {
    unsigned char const c = STATIC_CAST( unsigned char, *s );
    switch ( c ) {
      case '"' : fputs( "\\\"", fout ); break;
      case '\\': fputs( "\\\\", fout ); break;
      case '\a': fputs( "\\a",  fout ); break;
      case '\b': fputs( "\\b",  fout ); break;
      case '\f': fputs( "\\f",  fout ); break;
      case '\n': fputs( "\\n",  fout ); break;
      case '\r': fputs( "\\r",  fout ); break;
      case '\t': fputs( "\\t",  fout ); break;
      case '\v': fputs( "\\v",  fout ); break;

      default:
        if ( likely( c >= 0x20 && c < 0x7F ) )
          fputc( c, fout );
        else
          fprintf( fout, "\\x%02x", c );
        break;
    } // switch
  } // for
}

/**
 * Checks whether \a s is any one of \a matches, case-insensitive.
 *
 * @param s The null-terminated string to check or null.  May be NULL.
 * @param matches The null-terminated array of values to check against.
 * @return Returns `true` only if \a s is among \a matches.
 */
NODISCARD
static bool str_is_any( char const *s, char const *const matches[static 2] ) {
  if ( s != NULL ) {
    for ( char const *const *match = matches; *match != NULL; ++match ) {
      if ( strcasecmp( s, *match ) == 0 )
        return true;
    } // for
  }
  return false;
}

////////// extern functions ///////////////////////////////////////////////////

void fatal_error( int status, char const *format, ... ) {
  assert( status != EX_OK );
  assert( format != NULL );

  EPRINTF( "%s: error: ", prog_name );
  va_list args;
  va_start( args, format );

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wformat-nonliteral"
  vfprintf( stderr, format, args );
#pragma GCC diagnostic pop

  va_end( args );
  exit( status );
}

void fput_list( FILE *out, void const *elt,
                char const* (*gets)( void const** ) ) {
  assert( out != NULL );
  assert( elt != NULL );

  if ( gets == NULL )
    gets = &fput_list_apc_gets;

  char const *s = (*gets)( &elt );
  for ( size_t i = 0; s != NULL; ++i ) {
    char const *const next_s = (*gets)( &elt );
    if ( i > 0 )
      FPUTS( next_s != NULL ? ", " : i > 1 ? ", or " : " or ", out );
    FPUTS( s, out );
    s = next_s;
  } // for
}

void fput_sep( char const *sep, bool *sep_flag, FILE *fout ) {
  if ( true_or_set( sep_flag ) )
    FPUTS( sep, fout );
}

void fputs_quoted( char const *s, FILE *fout ) {
  assert( fout != NULL );

  if ( s == NULL ) {
    fputs( "null", fout );
  }
  else {
    fputc( '"', fout );
    fputs_escaped( s, fout );
    fputc( '"', fout );
  }
}

void fputs_sp( char const *s, FILE *out ) {
  assert( s != NULL );
  assert( out != NULL );
  if ( s[0] != '\0' )
    FPRINTF( out, "%s ", s );
}

void fputsp_s( char const *s, FILE *out ) {
  assert( s != NULL );
  assert( out != NULL );
  if ( s[0] != '\0' )
    FPRINTF( out, " %s", s );
}

char const* parse_identifier( char const *s ) {
  assert( s != NULL );
  if ( !is_ident_first( s[0] ) )
    return NULL;
  while ( is_ident( *++s ) )
    ;
  return s;
}

char const* path_basename( char const *path_name ) {
  assert( path_name != NULL );
  char const *const slash = strrchr( path_name, '/' );
  if ( slash != NULL )
    return slash[1] != '\0' ? slash + 1 : path_name;
  return path_name;
}

// LCOV_EXCL_START
void perror_exit( int status ) {
  perror( prog_name );
  exit( status );
}
// LCOV_EXCL_STOP

void* realloc_or_exit( void *p, size_t size ) {
  assert( size > 0 );
  p = realloc( p, size );
  PERROR_EXIT_IF( p == NULL, EX_OSERR );
  return p;
}

void snprintf_or_exit( char *buf, size_t buf_size, char const *format, ... ) {
  assert( buf != NULL );
  assert( format != NULL );

  va_list args;
  va_start( args, format );
  int const raw_len = vsnprintf( buf, buf_size, format, args );
  va_end( args );

  PERROR_EXIT_IF( raw_len < 0, EX_OSERR );
  PERROR_EXIT_IF( STATIC_CAST( size_t, raw_len ) >= buf_size, EX_SOFTWARE );
}

char* strdup_or_exit( char const *s ) {
  if ( s == NULL )
    return NULL;                        // LCOV_EXCL_LINE
  char *const dup_s = strdup( s );
  PERROR_EXIT_IF( dup_s == NULL, EX_OSERR );
  return dup_s;
}

char* strdup_prefix_or_exit( char const *prefix, size_t prefix_len,
                             char const *s ) {
  assert( prefix != NULL );
  assert( s != NULL );

  char *const dup_s = MALLOC( char, prefix_len + strlen( s ) + 1/*\0*/ );
  strncpy( dup_s, prefix, prefix_len );
  strcpy( dup_s + prefix_len, s );
  return dup_s;
}

char* strdup_suffix_or_exit( char const *s, char const *suffix,
                             size_t suffix_len ) {
  assert( s != NULL );
  assert( suffix != NULL );

  size_t const s_len = strlen( s );
  size_t const dup_len = s_len + suffix_len;
  char *const dup_s = MALLOC( char, dup_len + 1/*\0*/ );
  strcpy( dup_s, s );
  strncpy( dup_s + s_len, suffix, suffix_len );
  dup_s[ dup_len ] = '\0';
  return dup_s;
}

char* strdup_tolower_or_exit( char const *s ) {
  if ( s == NULL )
    return NULL;                        // LCOV_EXCL_LINE
  char *const dup_s = MALLOC( char, strlen( s ) + 1/*\0*/ );
  for ( char *p = dup_s; (*p++ = STATIC_CAST( char, tolower( *s++ ) )); )
    ;
  return dup_s;
}

bool str_equal( char const *is, char const *js ) {
  if ( is == js )
    return true;
  if ( is == NULL || js == NULL )
    return false;
  return strcmp( is, js ) == 0;
}

bool str_is_affirmative( char const *s ) {
  static char const *const AFFIRMATIVES[] = {
    "1",
    "t",
    "true",
    "y",
    "yes",
    NULL
  };
  return str_is_any( s, AFFIRMATIVES );
}

bool str_is_ident_prefix( char const *ident, size_t ident_len, char const *s,
                          size_t s_len ) {
  assert( ident != NULL );
  assert( s != NULL );
  if ( ident_len > s_len || strncmp( s, ident, ident_len ) != 0 )
    return false;
  return !is_ident( s[ ident_len ] );
}

bool str_is_prefix( char const *si, char const *sj ) {
  assert( si != NULL );
  assert( sj != NULL );
  if ( si[0] == '\0' )
    return false;
  do {
    if ( *si++ != *sj++ )
      return false;
  } while ( *si != '\0' );
  return true;
}

char* strndup_or_exit( char const *s, size_t n ) {
  if ( s == NULL )
    return NULL;                        // LCOV_EXCL_LINE
  char *const dup_s = strndup( s, n );
  PERROR_EXIT_IF( dup_s == NULL, EX_OSERR );
  return dup_s;
}

int str_ptr_cmp( char const **psi, char const **psj ) {
  return strcmp( *psi, *psj );
}

char* str_realloc_cat( char *dst, char const *sep, char const *src ) {
  assert( dst != NULL );
  assert( sep != NULL );
  assert( src != NULL );

  size_t const dst_len = strlen( dst );
  size_t const sep_len = strlen( sep );
  size_t const src_len = strlen( src );

  REALLOC( dst, dst_len + sep_len + src_len + 1/*\0*/ );
  strcpy( dst + dst_len, sep );
  strcpy( dst + dst_len + sep_len, src );
  return dst;
}

char* str_realloc_pcat( char const *src, char const *sep, char *dst ) {
  assert( src != NULL );
  assert( sep != NULL );
  assert( dst != NULL );

  size_t const dst_len = strlen( dst );
  size_t const sep_len = strlen( sep );
  size_t const src_len = strlen( src );

  REALLOC( dst, src_len + sep_len + dst_len + 1/*\0*/ );
  // use memmove() due to overlapping ranges
  memmove( dst + src_len + sep_len, dst, dst_len + 1/*\0*/ );
  // use memcpy() so as not to write a \0
  memcpy( dst, src, src_len );
  memcpy( dst + src_len, sep, sep_len );
  return dst;
}

int strncmp_in_set( char const *si, char const *sj, size_t n,
                    char const *charset ) {
  assert( si != NULL );
  assert( sj != NULL );
  assert( charset != NULL );
  assert( charset[0] != '\0' );

  if ( n == 0 )
    return 0;

  bool in_set[UCHAR_MAX + 1] = { true };  // always put '\0' in the set
  while ( *charset != 0 )
    in_set[ STATIC_CAST( unsigned char, *charset++ ) ] = true;

  for ( size_t i = 0, j = 0; i < n && j < n; ) {
    if ( !in_set[ STATIC_CAST( unsigned char, si[i] ) ] )
      ++i;
    else if ( !in_set[ STATIC_CAST( unsigned char, sj[j] ) ] )
      ++j;
    else if ( si[i] != sj[j] )
      return strncmp( si, sj, n );
    else if ( si[i] == '\0' )             // sj[j] == '\0' also
      break;
    else {
      ++i;
      ++j;
    }
  } // for

  return 0;
}

void strn_rtrim( char const *s, size_t *s_len ) {
  assert( s != NULL );
  assert( s_len != NULL );

  while ( *s_len > 0 && strchr( WS_CHARS, s[ *s_len - 1 ] ) != NULL )
    --*s_len;
}

size_t strnspn( char const *s, char const *charset, size_t n ) {
  assert( s != NULL );
  assert( charset != NULL );

  char const *const s0 = s;
  while ( n-- > 0 && strchr( charset, *s ) != NULL )
    ++s;
  return STATIC_CAST( size_t, s - s0 );
}

unsigned long long strtoull_or_exit( char const *s, unsigned long long min,
                                     unsigned long long max ) {
  assert( s != NULL );

  if ( !str_is_digits( s ) ) {
    errno = EILSEQ;
    return ULLONG_MAX;
  }

  errno = 0;
  unsigned long long const rv = strtoull( s, /*endptr=*/NULL, 10 );
  if ( errno != 0 )
    return ULLONG_MAX;
  if ( rv >= min && rv <= max )
    return rv;
  errno = ERANGE;
  return ULLONG_MAX;
}

#ifndef NDEBUG
// LCOV_EXCL_START
void wait_for_debugger_attach( void ) {
  EPRINTF(
    "%s: pid=%d: waiting for debugger to attach...\n",
    prog_name, STATIC_CAST( int, getpid() )
  );
  PERROR_EXIT_IF( raise( SIGSTOP ) == -1, EX_OSERR );
}
// LCOV_EXCL_STOP
#endif /* NDEBUG */

///////////////////////////////////////////////////////////////////////////////

/** @} */

// See comment for NONCONST_OVERLOAD regarding ().
extern inline char const* (empty_if_null)( char const* );

extern inline bool false_set( bool* );
extern inline bool is_ident( char );
extern inline bool is_ident_first( char );
extern inline char* nonconst_null_if_empty( char* );
extern inline char* nonconst_empty_if_null( char* );

// See comment for NONCONST_OVERLOAD regarding ().
extern inline char const* (null_if_empty)( char const* );

extern inline size_t round_up_pow_2( size_t, size_t );
extern inline bool str_is_empty( char const* );
extern inline bool true_or_set( bool* );
extern inline bool true_clear( bool* );

/* vim:set et sw=2 ts=2: */
