//======== (C) Copyright 1999, 2000 Valve, L.L.C. All rights reserved. ========
//
// The copyright to the contents herein is the property of Valve, L.L.C.
// The contents may be used and/or copied only with the written permission of
// Valve, L.L.C., or in accordance with the terms and conditions stipulated in
// the agreement/contract under which the contents have been supplied.
//
// Purpose: 
//
// $Workfile:     $
// $NoKeywords: $
//=============================================================================

#include "vstdlib/ICommandLine.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "vstdlib/strtools.h"
#include "tier0/dbg.h"


#ifdef _LINUX
#include <limits.h>
#define _MAX_PATH PATH_MAX
#endif

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"


//-----------------------------------------------------------------------------
// Purpose: Implements ICommandLine
//-----------------------------------------------------------------------------
class CCommandLine : public ICommandLine
{
public:
	// Construction
						CCommandLine( void );
	virtual 			~CCommandLine( void );

	// Implements ICommandLine
	virtual void		CreateCmdLine( const char *commandline  );
	virtual void		CreateCmdLine( int argc, char **argv );
	virtual const char	*GetCmdLine( void ) const;
	virtual	const char	*CheckParm( const char *psz, const char **ppszValue = 0 ) const;

	virtual void		RemoveParm( const char *parm );
	virtual void		AppendParm( const char *pszParm, const char *pszValues );

	virtual int			ParmCount() const;
	virtual int			FindParm( const char *psz ) const;
	virtual const char* GetParm( int nIndex ) const;

	virtual const char	*ParmValue( const char *psz, const char *pDefaultVal = NULL ) const;
	virtual int			ParmValue( const char *psz, int nDefaultVal ) const;
	virtual float		ParmValue( const char *psz, float flDefaultVal ) const;

private:
	enum
	{
		MAX_PARAMETERS = 256,
	};

	// When the commandline contains @name, it reads the parameters from that file
	void LoadParametersFromFile( const char *&pSrc, char *&pDst, size_t capacity, bool quoted );

	// Parse command line...
	void ParseCommandLine();

	// Frees the command line arguments
	void CleanUpParms();

	// Adds an argument..
	void AddArgument( const char *pFirst, const char *pLast );

	// Copy of actual command line
	char *m_pszCmdLine;

	// Pointers to each argument...
	int m_nParmCount;
	char *m_ppParms[MAX_PARAMETERS];
};


//-----------------------------------------------------------------------------
// Instance singleton and expose interface to rest of code
//-----------------------------------------------------------------------------
static CCommandLine g_CmdLine;
ICommandLine *CommandLine()
{
	return &g_CmdLine;
}


//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
CCommandLine::CCommandLine( void )
{
	m_pszCmdLine = NULL;
	m_nParmCount = 0;
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
CCommandLine::~CCommandLine( void )
{
	CleanUpParms();
	delete[] m_pszCmdLine;
}


//-----------------------------------------------------------------------------
// Read commandline from file instead...
//-----------------------------------------------------------------------------
void CCommandLine::LoadParametersFromFile( const char *&pSrc, char *&pDst, size_t capacity, bool quoted )
{
	// pSrc points at '@'. Consume the entire filename even if it is too long.
	++pSrc;
	char filename[_MAX_PATH];
	size_t length = 0;
	bool tooLong = false;
	while ( *pSrc && ( quoted ? *pSrc != '\"' : !isspace( (unsigned char)*pSrc ) ) )
	{
		if ( length + 1 < sizeof(filename) ) filename[length++] = *pSrc;
		else tooLong = true;
		++pSrc;
	}
	filename[length] = 0;
	if ( quoted && *pSrc == '\"' ) ++pSrc;
	if ( tooLong || !length )
	{
		Warning( "Invalid or too long parameter file name, skipping\n" );
		return;
	}

	FILE *fp = fopen( filename, "r" );
	if ( !fp )
	{
		Warning( "Parameter file '%s' not found, skipping\n", filename );
		return;
	}
	// Reserve one byte for the final NUL and one for the separating space.
	int c;
	while ( capacity > 2 && ( c = fgetc( fp ) ) != EOF )
	{
		*pDst++ = c == '\n' || c == '\r' ? ' ' : (char)c;
		--capacity;
	}
	if ( capacity <= 2 && fgetc( fp ) != EOF )
		Warning( "Parameter file '%s' exceeds command line capacity; truncating\n", filename );
	if ( capacity > 1 ) *pDst++ = ' ';
	fclose( fp );
}


//-----------------------------------------------------------------------------
// Creates a command line from the arguments passed in
//-----------------------------------------------------------------------------
void CCommandLine::CreateCmdLine( int argc, char **argv )
{
	char line[4096];
	size_t used = 0;
	bool truncated = false;
	for ( int i = 0; i < argc; ++i )
	{
		const char *arg = argv && argv[i] ? argv[i] : "";
		bool quote = strpbrk( arg, " \t" ) != NULL;
		if ( i && used < sizeof(line) - 1 ) line[used++] = ' ';
		if ( quote && used < sizeof(line) - 1 ) line[used++] = '\"';
		while ( *arg && used < sizeof(line) - 1 ) line[used++] = *arg++;
		if ( *arg ) { truncated = true; break; }
		if ( quote )
		{
			if ( used < sizeof(line) - 1 ) line[used++] = '\"';
			else { truncated = true; break; }
		}
		if ( used == sizeof(line) - 1 && i + 1 < argc ) { truncated = true; break; }
	}
	line[used] = 0;
	if ( truncated ) Warning( "Command line exceeds %u bytes; truncating\n", (unsigned)(sizeof(line) - 1) );
	CreateCmdLine( line );
}

//-----------------------------------------------------------------------------
// Purpose: Create a command line from the passed in string
//  Note that if you pass in a @filename, then the routine will read settings
//  from a file instead of the command line
//-----------------------------------------------------------------------------
void CCommandLine::CreateCmdLine( const char *commandline )
{
	// Copy first: callers may pass GetCmdLine(), which points into our storage.
	if ( !commandline ) commandline = "";
	size_t inputLength = strlen( commandline ) + 1;
	char *input = new char[inputLength];
	memcpy( input, commandline, inputLength );
	delete[] m_pszCmdLine;
	m_pszCmdLine = NULL;

	char full[4096];
	char *dst = full;
	const char *src = input;
	bool inQuotes = false;
	const char *quoteStart = NULL;
	while ( *src && (size_t)( dst - full ) < sizeof(full) - 1 )
	{
		if ( *src == '\"' && ( src == input || ( src[-1] != '/' && src[-1] != '\\' ) ) )
		{
			inQuotes = !inQuotes;
			quoteStart = src + 1;
		}
		if ( *src == '@' && ( src == input ||
			( !inQuotes && isspace( (unsigned char)src[-1] ) ) ||
			( inQuotes && src == quoteStart ) ) )
		{
			// A quoted @filename names the file, not a quoted argument in its contents.
			if ( inQuotes && dst > full && dst[-1] == '\"' ) --dst;
			LoadParametersFromFile( src, dst, sizeof(full) - ( dst - full ), inQuotes );
			inQuotes = false;
			continue;
		}
		*dst++ = *src++;
	}
	if ( *src ) Warning( "Command line exceeds %u bytes; truncating\n", (unsigned)(sizeof(full) - 1) );
	*dst = 0;
	delete[] input;
	size_t length = (size_t)( dst - full ) + 1;
	m_pszCmdLine = new char[length];
	memcpy( m_pszCmdLine, full, length );
	ParseCommandLine();
}


//-----------------------------------------------------------------------------
// Purpose: Remove specified string ( and any args attached to it ) from command line
// Input  : *pszParm - 
//-----------------------------------------------------------------------------
// Advance over one argument using the same quote boundaries as ParseCommandLine.
static char *CommandLineTokenEnd( char *token )
{
	if ( *token == '\"' )
	{
		++token;
		while ( *token && *token != '\"' ) ++token;
		if ( *token ) ++token;
	}
	else
	{
		while ( *token && !isspace( (unsigned char)*token ) ) ++token;
	}
	return token;
}

void CCommandLine::RemoveParm( const char *pszParm )
{
	if ( !m_pszCmdLine || !pszParm || !pszParm[0] )
		return;

	// pszParm may itself point into the command line we are about to modify.
	size_t parmLength = strlen( pszParm );
	char *name = new char[parmLength + 1];
	memcpy( name, pszParm, parmLength + 1 );

	char *cursor = m_pszCmdLine;
	while ( *cursor )
	{
		while ( *cursor && isspace( (unsigned char)*cursor ) ) ++cursor;
		if ( !*cursor ) break;
		char *start = cursor;
		char *end = CommandLineTokenEnd( start );
		const char *value = *start == '\"' ? start + 1 : start;
		const char *valueEnd = end;
		if ( *start == '\"' && end > value && end[-1] == '\"' ) --valueEnd;
		if ( (size_t)( valueEnd - value ) != parmLength || Q_strnicmp( value, name, (int)parmLength ) )
		{
			cursor = end;
			continue;
		}

		// Remove the parameter and its values, stopping at the next unquoted switch.
		char *next = end;
		while ( *next )
		{
			while ( *next && isspace( (unsigned char)*next ) ) ++next;
			if ( !*next || *next == '-' || *next == '+' ) break;
			next = CommandLineTokenEnd( next );
		}
		memmove( start, next, strlen( next ) + 1 );
		cursor = start;
	}
	delete[] name;

	size_t length = strlen( m_pszCmdLine );
	while ( length && isspace( (unsigned char)m_pszCmdLine[length - 1] ) )
		m_pszCmdLine[--length] = 0;
	ParseCommandLine();
}


//-----------------------------------------------------------------------------
// Purpose: Append parameter and argument values to command line
// Input  : *pszParm - 
//			*pszValues - 
//-----------------------------------------------------------------------------
void CCommandLine::AppendParm( const char *pszParm, const char *pszValues )
{
	if ( !pszParm || !pszParm[0] )
		return;

	// RemoveParm reparses and frees arguments, so preserve aliases supplied by callers.
	size_t nameLength = strlen( pszParm );
	char *name = new char[nameLength + 1];
	memcpy( name, pszParm, nameLength + 1 );
	size_t valueLength = pszValues ? strlen( pszValues ) : 0;
	char *values = NULL;
	if ( pszValues )
	{
		values = new char[valueLength + 1];
		memcpy( values, pszValues, valueLength + 1 );
	}

	RemoveParm( name );
	size_t currentLength = m_pszCmdLine ? strlen( m_pszCmdLine ) : 0;
	size_t capacity = currentLength + ( currentLength ? 1 : 0 ) + nameLength +
		( values ? valueLength + 1 : 0 ) + 1;
	char *line = new char[capacity];
	line[0] = 0;
	if ( currentLength ) { strcpy( line, m_pszCmdLine ); strcat( line, " " ); }
	strcat( line, name );
	if ( values ) { strcat( line, " " ); strcat( line, values ); }
	delete[] name;
	delete[] values;
	delete[] m_pszCmdLine;
	m_pszCmdLine = line;
	ParseCommandLine();
}


//-----------------------------------------------------------------------------
// Purpose: Return current command line
// Output : const char
//-----------------------------------------------------------------------------
const char *CCommandLine::GetCmdLine( void ) const
{
	return m_pszCmdLine;
}


//-----------------------------------------------------------------------------
// Purpose: Search for the parameter in the current commandline
// Input  : *psz - 
//			**ppszValue - 
// Output : char
//-----------------------------------------------------------------------------
const char *CCommandLine::CheckParm( const char *psz, const char **ppszValue ) const
{
	if ( ppszValue )
		*ppszValue = NULL;

	if ( !psz || !psz[0] )
		return NULL;

	// SE2007 searches parsed arguments, not substrings in the raw command line.
	int index = FindParm( psz );
	if ( index == 0 )
		return NULL;

	if ( ppszValue && index + 1 < m_nParmCount )
		*ppszValue = m_ppParms[index + 1];
	return m_ppParms[index];
}


//-----------------------------------------------------------------------------
// Adds an argument..
//-----------------------------------------------------------------------------
void CCommandLine::AddArgument( const char *pFirst, const char *pLast )
{
	if ( pLast == pFirst )
		return;

	if ( m_nParmCount >= MAX_PARAMETERS )
		return;

	int nLen = (int)pLast - (int)pFirst + 1;
	m_ppParms[m_nParmCount] = new char[nLen];
	memcpy( m_ppParms[m_nParmCount], pFirst, nLen - 1 );
	m_ppParms[m_nParmCount][nLen - 1] = 0;

	++m_nParmCount;
}


//-----------------------------------------------------------------------------
// Parse command line...
//-----------------------------------------------------------------------------
void CCommandLine::ParseCommandLine()
{
	CleanUpParms();
	if (!m_pszCmdLine)
		return;

	const char *pChar = m_pszCmdLine;
	while ( *pChar && isspace((unsigned char)*pChar) )
	{
		++pChar;
	}

	bool bInQuotes = false;
	const char *pFirstLetter = NULL;
	for ( ; *pChar; ++pChar )
	{
		if ( m_nParmCount >= MAX_PARAMETERS && !isspace( (unsigned char)*pChar ) )
		{
			Warning( "Command line exceeds %d arguments; ignoring the rest\n", MAX_PARAMETERS );
			return;
		}
		if ( bInQuotes )
		{
			if ( *pChar != '\"' )
				continue;

			AddArgument( pFirstLetter, pChar );
			pFirstLetter = NULL;
			bInQuotes = false;
			continue;
		}

		// Haven't started a word yet...
		if ( !pFirstLetter )
		{
			if ( *pChar == '\"' )
			{
				bInQuotes = true;
				pFirstLetter = pChar + 1;
				continue;
			}

			if ( isspace( (unsigned char)*pChar ) )
				continue;

			pFirstLetter = pChar;
			continue;
		}

		// Here, we're in the middle of a word. Look for the end of it.
		if ( isspace( (unsigned char)*pChar ) )
		{
			AddArgument( pFirstLetter, pChar );
			pFirstLetter = NULL;
		}
	}

	if ( pFirstLetter )
	{
		AddArgument( pFirstLetter, pChar );
	}
}


//-----------------------------------------------------------------------------
// Individual command line arguments
//-----------------------------------------------------------------------------
void CCommandLine::CleanUpParms()
{
	for ( int i = 0; i < m_nParmCount; ++i )
	{
		delete [] m_ppParms[i];
		m_ppParms[i] = NULL;
	}
	m_nParmCount = 0;
}


//-----------------------------------------------------------------------------
// Returns individual command line arguments
//-----------------------------------------------------------------------------
int CCommandLine::ParmCount() const
{
	return m_nParmCount;
}

int CCommandLine::FindParm( const char *psz ) const
{
	// Start at 1 so as to not search the exe name
	for ( int i = 1; i < m_nParmCount; ++i )
	{
		if ( !Q_stricmp( psz, m_ppParms[i] ) )
			return i;
	}
	return 0;
}

const char* CCommandLine::GetParm( int nIndex ) const
{
	Assert( (nIndex >= 0) && (nIndex < m_nParmCount) );
	if ( (nIndex < 0) || (nIndex >= m_nParmCount) )
		return "";
	return m_ppParms[nIndex];
}


//-----------------------------------------------------------------------------
// Returns the argument after the one specified, or the default if not found
//-----------------------------------------------------------------------------
const char *CCommandLine::ParmValue( const char *psz, const char *pDefaultVal ) const
{
	int nIndex = FindParm( psz );
	if (( nIndex == 0 ) || (nIndex == m_nParmCount - 1))
		return pDefaultVal;

	// Probably another cmdline parameter instead of a valid arg if it starts with '+' or '-'
	if ( m_ppParms[nIndex + 1][0] == '-' || m_ppParms[nIndex + 1][0] == '+' )
		return pDefaultVal;

	return m_ppParms[nIndex + 1];
}

int	CCommandLine::ParmValue( const char *psz, int nDefaultVal ) const
{
	int nIndex = FindParm( psz );
	if (( nIndex == 0 ) || (nIndex == m_nParmCount - 1))
		return nDefaultVal;

	// Probably another cmdline parameter instead of a valid arg if it starts with '+' or '-'
	if ( m_ppParms[nIndex + 1][0] == '-' || m_ppParms[nIndex + 1][0] == '+' )
		return nDefaultVal;

	return atoi( m_ppParms[nIndex + 1] );
}

float CCommandLine::ParmValue( const char *psz, float flDefaultVal ) const
{
	int nIndex = FindParm( psz );
	if (( nIndex == 0 ) || (nIndex == m_nParmCount - 1))
		return flDefaultVal;

	// Probably another cmdline parameter instead of a valid arg if it starts with '+' or '-'
	if ( m_ppParms[nIndex + 1][0] == '-' || m_ppParms[nIndex + 1][0] == '+' )
		return flDefaultVal;

	return atof( m_ppParms[nIndex + 1] );
}
