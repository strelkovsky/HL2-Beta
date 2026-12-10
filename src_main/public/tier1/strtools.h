//=========== (C) Copyright 1999 Valve, L.L.C. All rights reserved. ===========
//
// The copyright to the contents herein is the property of Valve, L.L.C.
// The contents may be used and/or copied only with the written permission of
// Valve, L.L.C., or in accordance with the terms and conditions stipulated in
// the agreement/contract under which the contents have been supplied.
//
// $Header: $
// $NoKeywords: $
//
// Contains string tools somehow missing from CRT
//=============================================================================

#ifndef VSTDLIB_STRTOOLS_H
#define VSTDLIB_STRTOOLS_H

#ifdef _WIN32
#pragma once
#elif _LINUX
#include <ctype.h>
#endif

#include <string.h>
#include <stdlib.h>
#include "vstdlib/vstdlib.h"

// Newly compiled modules link the SE2007-style V_ symbols from tier1.
// vstdlib keeps the Q_ exports for older prebuilt modules.
#ifdef VSTDLIB_DLL_EXPORT
#define STRTOOLS_INTERFACE VSTDLIB_INTERFACE
#define STRTOOLS_OVERLOAD VSTDLIB_OVERLOAD
#else
#define STRTOOLS_INTERFACE extern "C"
#define STRTOOLS_OVERLOAD
#define _Q_memset _V_memset
#define _Q_memcpy _V_memcpy
#define _Q_memmove _V_memmove
#define _Q_memcmp _V_memcmp
#define _Q_strlen _V_strlen
#define _Q_strcpy _V_strcpy
#define _Q_strrchr _V_strrchr
#define _Q_strcmp _V_strcmp
#define _Q_stricmp _V_stricmp
#define _Q_strstr _V_strstr
#define _Q_strupr _V_strupr
#define _Q_strlower _V_strlower
#define Q_strncmp V_strncmp
#define Q_strcat V_strcat
#define Q_strcasecmp V_strcasecmp
#define Q_strncasecmp V_strncasecmp
#define Q_strnicmp V_strnicmp
#define Q_atoi V_atoi
#define Q_atof V_atof
#define Q_stristr V_stristr
#define Q_strncpy V_strncpy
#define Q_snprintf V_snprintf
#define Q_strncat V_legacy_strncat
#define Q_strnlwr V_strnlwr
#define Q_vsnprintf V_vsnprintf
#define Q_pretifymem V_pretifymem
#endif

// SE2007 spelling for the small helpers that remain inline or debug macros.
#define V_memset Q_memset
#define V_memcpy Q_memcpy
#define V_memmove Q_memmove
#define V_memcmp Q_memcmp
#define V_strlen Q_strlen
#define V_strcpy Q_strcpy
#define V_strrchr Q_strrchr
#define V_strcmp Q_strcmp
#define V_stricmp Q_stricmp
#define V_strstr Q_strstr
#define V_strupr Q_strupr
#define V_strlower Q_strlower

//-----------------------------------------------------------------------------
// Portable versions of standard string functions
//-----------------------------------------------------------------------------
STRTOOLS_INTERFACE void	_Q_memset (const char* file, int line, void *dest, int fill, int count);
STRTOOLS_INTERFACE void	_Q_memcpy (const char* file, int line, void *dest, const void *src, int count);
STRTOOLS_INTERFACE void  _Q_memmove(const char* file, int line, void *dest, const void *src, int count);
STRTOOLS_INTERFACE int	_Q_memcmp (const char* file, int line, void *m1, void *m2, int count);
STRTOOLS_INTERFACE int	_Q_strlen (const char* file, int line, const char *str);
STRTOOLS_INTERFACE void	_Q_strcpy (const char* file, int line, char *dest, const char *src);
STRTOOLS_INTERFACE char*	_Q_strrchr (const char* file, int line, const char *s, char c);
STRTOOLS_INTERFACE int	_Q_strcmp (const char* file, int line, const char *s1, const char *s2);
STRTOOLS_INTERFACE int	_Q_stricmp( const char* file, int line, const char *s1, const char *s2 );
STRTOOLS_INTERFACE char*	_Q_strstr( const char* file, int line, const char *s1, const char *search );
STRTOOLS_INTERFACE char*	_Q_strupr (const char* file, int line, char *start);
STRTOOLS_INTERFACE char*	_Q_strlower (const char* file, int line, char *start);

#ifdef _DEBUG

	#define Q_memset(dest, fill, count)		_Q_memset   (__FILE__, __LINE__, (dest), (fill), (count))
	#define Q_memcpy(dest, src, count)		_Q_memcpy	(__FILE__, __LINE__, (dest), (src), (count))
	#define Q_memmove(dest, src, count)		_Q_memmove	(__FILE__, __LINE__, (dest), (src), (count))
	#define Q_memcmp(m1, m2, count)			_Q_memcmp	(__FILE__, __LINE__, (m1), (m2), (count))
	#define Q_strlen(str)					_Q_strlen	(__FILE__, __LINE__, (str))
	#define Q_strcpy(dest, src)				_Q_strcpy	(__FILE__, __LINE__, (dest), (src))
	#define Q_strrchr(s, c)					_Q_strrchr	(__FILE__, __LINE__, (s), (c))
	#define Q_strcmp(s1, s2)				_Q_strcmp	(__FILE__, __LINE__, (s1), (s2))
	#define Q_stricmp(s1, s2 )				_Q_stricmp	(__FILE__, __LINE__, (s1), (s2) )
	#define Q_strstr(s1, search )			_Q_strstr	(__FILE__, __LINE__, (s1), (search) )
	#define Q_strupr(start)					_Q_strupr	(__FILE__, __LINE__, (start))
	#define Q_strlower(start)				_Q_strlower (__FILE__, __LINE__, (start))

#else

#ifdef _LINUX
inline char *strupr( char *start )
{
      char *str = start;
      while( str && *str )
      {
              *str = (char)toupper(*str);
              str++;
      }
      return start;
}

inline char *strlwr( char *start )
{
      char *str = start;
      while( str && *str )
      {
              *str = (char)tolower(*str);
              str++;
      }
      return start;
}

#endif

inline void		Q_memset (void *dest, int fill, int count)			{ memset( dest, fill, count ); }
inline void		Q_memcpy (void *dest, const void *src, int count)	{ memcpy( dest, src, count ); }
inline void		Q_memmove (void *dest, const void *src, int count)	{ memmove( dest, src, count ); }
inline int		Q_memcmp (void *m1, void *m2, int count)			{ return memcmp( m1, m2, count ); }
inline int		Q_strlen (const char *str)							{ return strlen ( str ); }
inline void		Q_strcpy (char *dest, const char *src)				{ strcpy( dest, src ); }
inline char*	Q_strrchr (const char *s, char c)					{ return const_cast<char *>(strrchr( s, c )); }
inline int		Q_strcmp (const char *s1, const char *s2)			{ return strcmp( s1, s2 ); }
inline int		Q_stricmp( const char *s1, const char *s2 )			{ return stricmp( s1, s2 ); }
inline char*	Q_strstr( const char *s1, const char *search )		{ return const_cast<char *>(strstr( s1, search )); }
inline char*	Q_strupr (char *start)								{ return strupr( start ); }
inline char*	Q_strlower (char *start)							{ return strlwr( start ); }

#endif

STRTOOLS_INTERFACE int	Q_strncmp (const char *s1, const char *s2, int count);
STRTOOLS_INTERFACE void	Q_strcat (char *dest, const char *src);
STRTOOLS_INTERFACE int	Q_strcasecmp (const char *s1, const char *s2);
STRTOOLS_INTERFACE int	Q_strncasecmp (const char *s1, const char *s2, int n);
STRTOOLS_INTERFACE int	Q_strnicmp (const char *s1, const char *s2, int n);
STRTOOLS_INTERFACE int	Q_atoi (const char *str);
STRTOOLS_INTERFACE float	Q_atof (const char *str);
STRTOOLS_INTERFACE char*	Q_stristr( char* pStr, char const* pSearch );
STRTOOLS_OVERLOAD  char const*	Q_stristr( char const* pStr, char const* pSearch );


// These are versions of functions that guarantee null termination.
//
// maxLen is the maximum number of bytes in the destination string.
// pDest[maxLen-1] is always null terminated if pSrc's length is >= maxLen.
//
// This means the last parameter can usually be a sizeof() of a string.
STRTOOLS_INTERFACE void Q_strncpy( char *pDest, char const *pSrc, int maxLen );
STRTOOLS_INTERFACE int Q_snprintf( char *pDest, int destLen, char const *pFormat, ... );
STRTOOLS_INTERFACE char *Q_strncat(char *, const char *, size_t);
STRTOOLS_INTERFACE char *Q_strnlwr(char *, size_t);
#ifndef VSTDLIB_DLL_EXPORT
// SE2007-compatible bounded append, with an optional character limit.
#ifndef COPY_ALL_CHARACTERS
#define COPY_ALL_CHARACTERS -1
#endif
STRTOOLS_INTERFACE char *V_strncat( char *dest, const char *src, size_t destSize, int maxChars = COPY_ALL_CHARACTERS );
#ifdef _WIN32
void V_FixSlashes( char *path, char separator = '\\' );
#else
void V_FixSlashes( char *path, char separator = '/' );
#endif
const char *V_GetFileExtension( const char *path );
void V_StripExtension( const char *input, char *output, int outputSize );
// Copies a filename without its directory or extension, bounded by outputSize.
void V_FileBase( const char *input, char *output, int outputSize );
#endif


// UNDONE: Find a non-compiler-specific way to do this
#ifdef _VA_LIST_DEFINED
STRTOOLS_INTERFACE int Q_vsnprintf( char *pDest, int maxLen, char const *pFormat, va_list params );
#endif

// Prints out a pretified memory counter string value ( e.g., 7,233.27 Mb, 1,298.003 Kb, 127 bytes )

STRTOOLS_INTERFACE char *Q_pretifymem( float value, int digitsafterdecimal = 2, bool usebinaryonek = false );

#endif	// VSTDLIB_STRTOOLS_H
