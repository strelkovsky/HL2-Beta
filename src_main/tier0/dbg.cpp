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
// The main debug library implementation
//=============================================================================

#ifdef _WIN32
#define WIN_32_LEAN_AND_MEAN
	#include <windows.h>	// Currently needed for IsBadReadPtr and IsBadWritePtr
	#pragma comment(lib,"user32.lib")	// For MessageBox
#endif
#include <assert.h>
#include <malloc.h>
#include <stdio.h>
#include <share.h>
#include <string.h>
#include <stdarg.h>
#include <stdlib.h>
#include "tier0/dbg.h"
#include <math.h>



//-----------------------------------------------------------------------------
// internal structures
//-----------------------------------------------------------------------------

enum 
{ 
	MAX_GROUP_NAME_LENGTH = 48 
};

struct SpewGroup_t
{
	char	m_GroupName[MAX_GROUP_NAME_LENGTH];
	int		m_Level;
};


//-----------------------------------------------------------------------------
// Templates to assist in validating pointers:

DBG_INTERFACE void _AssertValidReadPtr( void* ptr, int count/* = 1*/ )
{
#ifdef _WIN32
	Assert(!IsBadReadPtr( ptr, count ));
#else
	Assert(ptr);
#endif

}

DBG_INTERFACE void _AssertValidWritePtr( void* ptr, int count/* = 1*/ )
{
#ifdef _WIN32
	Assert(!IsBadWritePtr( ptr, count ));
#else
	Assert(ptr);
#endif
}

DBG_INTERFACE void _AssertValidReadWritePtr( void* ptr, int count/* = 1*/ )
{
#ifdef _WIN32
	Assert(!( IsBadWritePtr(ptr, count) || IsBadReadPtr(ptr,count)));
#else
	Assert(ptr);
#endif
}

DBG_INTERFACE void AssertValidStringPtr( const char* ptr, int maxchar/* = 0xFFFFFF */ )
{
#ifdef _WIN32
	Assert(!IsBadStringPtr( ptr, maxchar ));
#else
	Assert(ptr);
#endif
}


//-----------------------------------------------------------------------------
// globals
//-----------------------------------------------------------------------------

SpewRetval_t DefaultSpewFunc( SpewType_t type, char const *pMsg )
{
	printf( "%s", pMsg );
	if( type == SPEW_ASSERT )
		return SPEW_DEBUGGER;
	else if( type == SPEW_ERROR )
		return SPEW_ABORT;
	else
		return SPEW_CONTINUE;
}

static SpewOutputFunc_t   s_SpewOutputFunc = DefaultSpewFunc;

static char const*	s_pFileName;
static int			s_Line;
static SpewType_t	s_SpewType;

static SpewGroup_t* s_pSpewGroups = 0;
static int			s_GroupCount = 0;
static int			s_DefaultLevel = 0;



//-----------------------------------------------------------------------------
// Spew output management.
//-----------------------------------------------------------------------------

void  SpewOutputFunc( SpewOutputFunc_t func )
{
	s_SpewOutputFunc = func ? func : DefaultSpewFunc;
}

SpewOutputFunc_t GetSpewOutputFunc( void )
{
	if( s_SpewOutputFunc )
	{
		return s_SpewOutputFunc;
	}
	else
	{
		return DefaultSpewFunc;
	}
}

//-----------------------------------------------------------------------------
// Spew functions
//-----------------------------------------------------------------------------

void  _SpewInfo( SpewType_t type, char const* pFile, int line )
{
	// Only grab the file name. Ignore the path.
	char const* pSlash = strrchr( pFile, '\\' );
	char const* pSlash2 = strrchr( pFile, '/' );
	if (pSlash < pSlash2) pSlash = pSlash2;
	
	s_pFileName = pSlash ? pSlash + 1: pFile;
	s_Line = line;
	s_SpewType = type;
}

SpewRetval_t  _SpewMessage( SpewType_t spewType, char const* pMsgFormat, va_list args )
{
	char pTempBuffer[1024];

	// Bound diagnostic text before writing: some map warnings exceed 1 KiB.
	int len = 0;
	if (spewType == SPEW_ASSERT)
	{
		len = snprintf( pTempBuffer, sizeof(pTempBuffer), "%s (%d) : ", s_pFileName ? s_pFileName : "?", s_Line );
		if (len < 0) len = 0;
		if (len >= (int)sizeof(pTempBuffer) - 2) len = sizeof(pTempBuffer) - 2;
	}
	int written = vsnprintf( pTempBuffer + len, sizeof(pTempBuffer) - len - 1, pMsgFormat, args );
	if (written < 0 || written >= (int)(sizeof(pTempBuffer) - len - 1))
		len = (int)strlen(pTempBuffer);
	else
		len += written;
	if (spewType == SPEW_ASSERT)
		pTempBuffer[len++] = '\n';
	pTempBuffer[len] = '\0';
	
	assert( s_SpewOutputFunc );
	
	/* direct it to the appropriate target(s) */
	SpewRetval_t ret = s_SpewOutputFunc( spewType, pTempBuffer );
	switch (ret)
	{
// Put the break into the macro so it would occur in the right place
//	case SPEW_DEBUGGER:
//		DebuggerBreak();
//		break;
		
	case SPEW_ABORT:
//		MessageBox(NULL,"Error in _SpewMessage","Error",MB_OK);
		exit(0);
	}

	return ret;
}

SpewRetval_t  _SpewMessage( char const* pMsgFormat, ... )
{
	va_list args;
	va_start( args, pMsgFormat );
	SpewRetval_t ret = _SpewMessage( s_SpewType, pMsgFormat, args );
	va_end(args);
	return ret;
}

SpewRetval_t _DSpewMessage( char const *pGroupName, int level, char const* pMsgFormat, ... )
{
	if( !IsSpewActive( pGroupName, level ) )
		return SPEW_CONTINUE;

	va_list args;
	va_start( args, pMsgFormat );
	SpewRetval_t ret = _SpewMessage( s_SpewType, pMsgFormat, args );
	va_end(args);
	return ret;
}

void Msg( char const* pMsgFormat, ... )
{
	va_list args;
	va_start( args, pMsgFormat );
	_SpewMessage( SPEW_MESSAGE, pMsgFormat, args );
	va_end(args);
}

void DMsg( char const *pGroupName, int level, char const *pMsgFormat, ... )
{
	if( !IsSpewActive( pGroupName, level ) )
		return;

	va_list args;
	va_start( args, pMsgFormat );
	_SpewMessage( SPEW_MESSAGE, pMsgFormat, args );
	va_end(args);
}

void Warning( char const *pMsgFormat, ... )
{
	va_list args;
	va_start( args, pMsgFormat );
	_SpewMessage( SPEW_WARNING, pMsgFormat, args );
	va_end(args);
}

void DWarning( char const *pGroupName, int level, char const *pMsgFormat, ... )
{
	if( !IsSpewActive( pGroupName, level ) )
		return;

	va_list args;
	va_start( args, pMsgFormat );
	_SpewMessage( SPEW_WARNING, pMsgFormat, args );
	va_end(args);
}

void Log( char const *pMsgFormat, ... )
{
	va_list args;
	va_start( args, pMsgFormat );
	_SpewMessage( SPEW_LOG, pMsgFormat, args );
	va_end(args);
}

void DLog( char const *pGroupName, int level, char const *pMsgFormat, ... )
{
	if( !IsSpewActive( pGroupName, level ) )
		return;

	va_list args;
	va_start( args, pMsgFormat );
	_SpewMessage( SPEW_LOG, pMsgFormat, args );
	va_end(args);
}

void Error( char const *pMsgFormat, ... )
{
	va_list args;
	va_start( args, pMsgFormat );
	_SpewMessage( SPEW_ERROR, pMsgFormat, args );
	va_end(args);
}


//-----------------------------------------------------------------------------
// A couple of super-common dynamic spew messages, here for convenience 
// These looked at the "developer" group, print if it's level 1 or higher 
//-----------------------------------------------------------------------------

void DevMsg( int level, char const* pMsgFormat, ... )
{
	if( !IsSpewActive( "developer", level ) )
		return;

	va_list args;
	va_start( args, pMsgFormat );
	_SpewMessage( SPEW_MESSAGE, pMsgFormat, args );
	va_end(args);
}

void DevWarning( int level, char const *pMsgFormat, ... )
{
	if( !IsSpewActive( "developer", level ) )
		return;

	va_list args;
	va_start( args, pMsgFormat );
	_SpewMessage( SPEW_WARNING, pMsgFormat, args );
	va_end(args);
}

void DevLog( int level, char const *pMsgFormat, ... )
{
	if( !IsSpewActive( "developer", level ) )
		return;

	va_list args;
	va_start( args, pMsgFormat );
	_SpewMessage( SPEW_LOG, pMsgFormat, args );
	va_end(args);
}

void DevMsg( char const *pMsgFormat, ... )
{
	if( !IsSpewActive( "developer", 1 ) )
		return;

	va_list args;
	va_start( args, pMsgFormat );
	_SpewMessage( SPEW_MESSAGE, pMsgFormat, args );
	va_end(args);
}

void DevWarning( char const *pMsgFormat, ... )
{
	va_list args;
	va_start( args, pMsgFormat );
	_SpewMessage( SPEW_WARNING, pMsgFormat, args );
	va_end(args);
}

void DevLog( char const *pMsgFormat, ... )
{
	va_list args;
	va_start( args, pMsgFormat );
	_SpewMessage( SPEW_LOG, pMsgFormat, args );
	va_end(args);
}

//-----------------------------------------------------------------------------
// Find a group, return true if found, false if not. Return in ind the
// index of the found group, or the index of the group right before where the
// group should be inserted into the list to maintain sorted order.
//-----------------------------------------------------------------------------

bool FindSpewGroup( char const* pGroupName, int* pInd )
{
	int s = 0;
	if (s_GroupCount)
	{
		int e = (int)(s_GroupCount - 1);
		while ( s <= e )
		{
			int m = (s+e) >> 1;
			int cmp = stricmp( pGroupName, s_pSpewGroups[m].m_GroupName );
			if ( !cmp )
            {
				*pInd = m;
				return true;
            }
			if ( cmp < 0 )
				e = m - 1;
			else
				s = m + 1;
		}
	}
	*pInd = s;
	return false;
}


//-----------------------------------------------------------------------------
// Sets the priority level for a spew group
//-----------------------------------------------------------------------------

void SpewActivate( char const* pGroupName, int level )
{
	Assert( pGroupName );
	
	// check for the default group first...
	if ((pGroupName[0] == '*') && (pGroupName[1] == '\0'))
	{
		s_DefaultLevel = level;
		return;
	}
	
	// Normal case, search in group list using binary search.
	// If not found, grow the list of groups and insert it into the
	// right place to maintain sorted order. Then set the level.
	int ind;
	if ( !FindSpewGroup( pGroupName, &ind ) )
	{
		// not defined yet, insert an entry.
		++s_GroupCount;
		if (s_pSpewGroups)
		{
			s_pSpewGroups = (SpewGroup_t*)realloc( s_pSpewGroups, 
				s_GroupCount * sizeof(SpewGroup_t) );
			
			// shift elements down to preserve order
			int numToMove = s_GroupCount - ind - 1;
			memmove( &s_pSpewGroups[ind+1], &s_pSpewGroups[ind], 
				numToMove * sizeof(SpewGroup_t) );
		}
		else
			s_pSpewGroups = (SpewGroup_t*)malloc( s_GroupCount * sizeof(SpewGroup_t) ); 
		
		Assert( strlen( pGroupName ) < MAX_GROUP_NAME_LENGTH );
		strcpy( s_pSpewGroups[ind].m_GroupName, pGroupName );
	}
	s_pSpewGroups[ind].m_Level = level;
}


//-----------------------------------------------------------------------------
// Tests to see if a particular spew is active
//-----------------------------------------------------------------------------

bool IsSpewActive( char const* pGroupName, int level )
{
	// If we don't find the spew group, use the default level.
	int ind;
	if ( FindSpewGroup( pGroupName, &ind ) )
		return s_pSpewGroups[ind].m_Level >= level;
	else
		return s_DefaultLevel >= level;
}


// If we don't have a function from math.h, then it doesn't link certain floating-point
// functions in and printfs with %f cause runtime errors in the C libraries.
DBG_INTERFACE float CrackSmokingCompiler( float a )
{
	return fabs( a );
}

void* Plat_SimpleLog( const char* file, int line )
{
	FILE* f = fopen("simple.log","at+");
	fprintf(f,"%s:%i\n",file,line);
	fclose(f);

	return NULL;
}
//-----------------------------------------------------------------------------
// Time-stamped startup diagnostics. Plat_MSTime does not record VCR events.
//-----------------------------------------------------------------------------
void COM_TimestampedLog( char const *fmt, ... )
{
	static bool s_bFirstWrite = true;
	static char s_LogFile[MAX_PATH];

	if ( s_bFirstWrite )
	{
		DWORD length = GetModuleFileName( NULL, s_LogFile, sizeof( s_LogFile ) );
		if ( !length || length >= sizeof( s_LogFile ) )
			return;
		char *pSlash = strrchr( s_LogFile, '\\' );
		if ( !pSlash || pSlash - s_LogFile + sizeof( "\\launcher.log" ) > sizeof( s_LogFile ) )
			return;
		strcpy_s( pSlash, sizeof( s_LogFile ) - (pSlash - s_LogFile), "\\launcher.log" );
	}

	char string[1024], line[1100];
	va_list argptr;
	va_start( argptr, fmt );
	_vsnprintf_s( string, sizeof( string ), _TRUNCATE, fmt, argptr );
	va_end( argptr );

	sprintf_s( line, "[%9lu ms] %s\r\n", Plat_MSTime(), string );
	OutputDebugStringA( line );
	FILE *fp = _fsopen( s_LogFile, s_bFirstWrite ? "wb" : "ab", _SH_DENYWR );
	if ( fp )
	{
		s_bFirstWrite = false;
		fputs( line, fp );
		fclose( fp );
	}
}
