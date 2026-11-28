/*
**      cdecl -- C gibberish translator
**      src/config_file.c
**
**      Copyright (C) 2017-2026  Paul J. Lucas, et al.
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
 * Defines functions for reading **cdecl**'s configuration file.
 */

// local
#include "pjl_config.h"                 /* must go first */
#include "cdecl.h"
#include "options.h"
#include "parse.h"
#include "print.h"
#include "strbuf.h"
#include "types.h"
#include "util.h"

/// @cond DOXYGEN_IGNORE

// standard
#include <assert.h>
#include <errno.h>
#if HAVE_PWD_H
# include <pwd.h>                       /* for getpwuid() */
#endif /* HAVE_PWD_H */
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>                     /* for exit(3), getenv(3) */
#include <string.h>
#include <sysexits.h>
#include <unistd.h>                     /* for geteuid(2) */

/// @endcond

/**
 * @defgroup config-file-group Configuration File
 * Functions for reading **cdecl**'s configuration file.
 * @{
 */

////////// enums //////////////////////////////////////////////////////////////

/**
 * Options for the cfg_open() function.
 */
enum cfg_opts {
  CFG_OPT_NONE              = 0,        ///< No options.
  CFG_OPT_ERROR_IS_FATAL    = 1 << 0,   ///< An error is fatal.
  CFG_OPT_IGNORE_NOT_FOUND  = 1 << 1    ///< Ignore file not found.
};

////////// typedefs ///////////////////////////////////////////////////////////

typedef enum cfg_opts cfg_opts_t;

////////// local functions ////////////////////////////////////////////////////

NODISCARD
static FILE*        cfg_open( char const*, cfg_opts_t );

NODISCARD
static char const*  home_dir( void );

////////// local functions ////////////////////////////////////////////////////

/**
 * Finds and opens the configuration file.
 *
 * @remarks
 * @parblock
 * The path of the configuration file is determined as follows (in priority
 * order):
 *
 *  1. The value of either the `--config` or `-c` command-line option; or:
 *  2. The value of `CDECLRC` environment variable or:
 *  3. `~/.cdeclrc`; or:
 *  4. `$XDG_CONFIG_HOME/cdecl` or `~/.config/cdecl`; or:
 *  5. `$XDG_CONFIG_DIRS/cdecl` for each path or `/etc/xdg/cdecl`.
 * @endparblock
 *
 * @param cfg_path The full path to a configuration file.  May be NULL.
 * @param sbuf The strbuf to use. It _must_ be initialized. Upon return, it
 * contains the full path of the configuration file that was found, if any.
 * @return Returns the `FILE*` for the configuration file if found or NULL if
 * not.
 */
NODISCARD
static FILE* cfg_find( char const *cfg_path, strbuf_t *sbuf ) {
  assert( sbuf != NULL );

  FILE *cfg_file;
  char const *home = NULL;

  switch ( 1 ) {
    case 1:
      // Try --config/-c command-line option.
      cfg_file = cfg_open( cfg_path, CFG_OPT_ERROR_IS_FATAL );
      if ( cfg_file != NULL ) {
        strbuf_puts( sbuf, cfg_path );
        break;
      }
      FALLTHROUGH;

    case 2:;
      // 2. Try $CDECLRC.
      char const *const cdeclrc_path = null_if_empty( getenv( "CDECLRC" ) );
      cfg_file = cfg_open( cdeclrc_path, CFG_OPT_NONE );
      if ( cfg_file != NULL ) {
        strbuf_puts( sbuf, cdeclrc_path );
        break;
      }
      FALLTHROUGH;

    case 3:
      // Try $HOME/.cdeclrc.
      if ( (home = home_dir()) != NULL ) {
        // LCOV_EXCL_START
        strbuf_puts( sbuf, home );
        strbuf_paths( sbuf, "." CDECL "rc" );
        cfg_file = cfg_open( sbuf->str, CFG_OPT_IGNORE_NOT_FOUND );
        // LCOV_EXCL_STOP
      }
      FALLTHROUGH;

    case 4:;
      // Try $XDG_CONFIG_HOME/cdecl/cdeclrc or
      // $HOME/.config/cdecl/cdeclrc.
      char const *const cfg_dir = null_if_empty( getenv( "XDG_CONFIG_HOME" ) );
      strbuf_reset( sbuf );
      if ( cfg_dir != NULL ) {
        strbuf_puts( sbuf, cfg_dir );
      }
      else if ( home != NULL ) {
        // LCOV_EXCL_START
        strbuf_puts( sbuf, home );
        strbuf_paths( sbuf, ".config" );
        // LCOV_EXCL_STOP
      }
      if ( sbuf->len > 0 ) {
        strbuf_paths( sbuf, CDECL );
        strbuf_paths( sbuf, CDECL "rc" );
        cfg_file = cfg_open( sbuf->str, CFG_OPT_IGNORE_NOT_FOUND );
        if ( cfg_file != NULL )
          break;
      }
      FALLTHROUGH;

    case 5:;
      // Try $XDG_CONFIG_DIRS/cdecl or /etc/xdg/cdecl.
      char const *cfg_dirs = null_if_empty( getenv( "XDG_CONFIG_DIRS" ) );
      if ( cfg_dirs == NULL )
        cfg_dirs = "/etc/xdg";          // LCOV_EXCL_LINE
      strbuf_reset( sbuf );
      for (;;) {
        char const *const next_sep = strchr( cfg_dirs, ':' );
        size_t const dir_len = next_sep != NULL ?
          STATIC_CAST( size_t, next_sep - cfg_dirs ) : strlen( cfg_dirs );
        if ( dir_len > 0 ) {
          strbuf_putsn( sbuf, cfg_dirs, dir_len );
          strbuf_paths( sbuf, CDECL );
          strbuf_paths( sbuf, CDECL "rc" );
          cfg_file = cfg_open( sbuf->str, CFG_OPT_IGNORE_NOT_FOUND );
          if ( cfg_file != NULL )
            break;
          strbuf_reset( sbuf );
        }
        if ( next_sep == NULL )
          break;
        cfg_dirs = next_sep + 1;
      } // for
  } // switch

  return cfg_file;
}

/**
 * Tries to open a configuration file given by \a path.
 *
 * @param path The full path to try to open.  May be NULL.
 * @param opts The configuration options, if any.
 * @return Returns a `FILE*` to the open file upon success or NULL upon either
 * error or if \a path is NULL.
 */
NODISCARD
static FILE* cfg_open( char const *path, cfg_opts_t opts ) {
  if ( path == NULL )
    return NULL;

  FILE *const cfg_file = fopen( path, "r" );
  if ( cfg_file == NULL ) {
    switch ( errno ) {
      case ENOENT:
        if ( (opts & CFG_OPT_IGNORE_NOT_FOUND) != 0 )
          break;
        FALLTHROUGH;
      default:
        EPRINTF( "%s: ", prog_name );
        if ( (opts & CFG_OPT_ERROR_IS_FATAL) != 0 ) {
          print_error( /*loc=*/NULL,
            "configuration file \"%s\": %s\n", path, STRERROR()
          );
          exit( EX_NOINPUT );
        }
        print_warning( /*loc=*/NULL,
          "configuration file \"%s\": %s\n", path, STRERROR()
        );
        break;
    } // switch
  }

  return cfg_file;
}

// LCOV_EXCL_START
/**
 * Gets the full path of the user's home directory.
 *
 * @return Returns said directory or NULL if it is not obtainable.
 */
NODISCARD
static char const* home_dir( void ) {
  static char const *home;

  RUN_ONCE {
    if ( (cdecl_test & CDECL_TEST_NO_HOME) == 0 ) {
      home = null_if_empty( getenv( "HOME" ) );
#if HAVE_GETEUID && HAVE_GETPWUID && HAVE_STRUCT_PASSWD_PW_DIR
      if ( home == NULL ) {
        struct passwd const *const pw = getpwuid( geteuid() );
        if ( pw != NULL )
          home = null_if_empty( pw->pw_dir );
      }
#endif /* HAVE_GETEUID && && HAVE_GETPWUID && HAVE_STRUCT_PASSWD_PW_DIR */
    }
  }

  return home;
}
// LCOV_EXCL_STOP

////////// extern functions ///////////////////////////////////////////////////

/**
 * Initializes **cdecl** via a configuration file.
 *
 * @param cfg_path The full path of the configuration file to read. May be
 * NULL.
 *
 * @note This function must be called at most once.
 */
void cfg_init( char const *cfg_path ) {
  ASSERT_RUN_ONCE();

  strbuf_t sbuf = STRBUF_INIT();
  FILE *const cfg_file = cfg_find( cfg_path, &sbuf );
  int rv_parse = EX_OK;

  if ( cfg_file != NULL ) {
    cdecl_input_path = sbuf.str;
    bool const echo_file_markers = opt_echo_commands && !cdecl_is_interactive;
    if ( echo_file_markers )
      PRINTF( "/* begin \"%s\" */\n", cdecl_input_path );
    rv_parse = cdecl_parse_file( cfg_file );
    if ( echo_file_markers && rv_parse == EX_OK )
      PRINTF( "/* end \"%s\" */\n", cdecl_input_path );
    fclose( cfg_file );
    cdecl_input_path = NULL;
  }

  strbuf_cleanup( &sbuf );

  if ( rv_parse != EX_OK )
    exit( rv_parse );
}

///////////////////////////////////////////////////////////////////////////////

/** @} */

/* vim:set et sw=2 ts=2: */
