//====== Copyright © 1996-2004, Valve Corporation, All rights reserved. =======
//
// Purpose:
//
//=============================================================================

#include <windows.h>
#include <stdio.h>
#include <io.h>
#include "filesystem_init.h"
#include "filesystem.h"
#include "tier1/strtools.h"
#include "vstdlib/icommandline.h"

static bool Sys_GetExecutableName( char *out, int len )
{
	DWORD length = ::GetModuleFileName( ( HINSTANCE )GetModuleHandle( NULL ), out, len );
	return length && length < (DWORD)len;
}

bool FileSystem_GetExecutableDir( char *exedir, int exeDirLen )
{
	if ( !Sys_GetExecutableName( exedir, exeDirLen ) )
		return false;

	V_FixSlashes( exedir );
	char *pSlash = Q_strrchr( exedir, '\\' );
	if ( !pSlash )
		return false;
	*pSlash = 0;

	// Return the bin directory even if the executable is one level up.
	int len = strlen( exedir );
	if ( len < 4 || Q_stricmp( exedir + len - 4, "\\bin" ) )
	{
		if ( len + 4 >= exeDirLen )
			return false;
		V_strncat( exedir, "\\bin", exeDirLen, COPY_ALL_CHARACTERS );
	}
	return true;
}

FSReturnCode_t FileSystem_SetBasePaths( IFileSystem *pFileSystem )
{
	char executablePath[MAX_PATH];
	if ( !FileSystem_GetExecutableDir( executablePath, sizeof( executablePath ) ) )
		return FS_INVALID_PARAMETERS;

	pFileSystem->RemoveSearchPath( NULL, "EXECUTABLE_PATH" );
	pFileSystem->AddSearchPath( executablePath, "EXECUTABLE_PATH" );
	return FS_OK;
}

//-----------------------------------------------------------------------------
// Returns the name of the file system DLL to use
//-----------------------------------------------------------------------------
FSReturnCode_t FileSystem_GetFileSystemDLLName( char *pFileSystemDLL, int nMaxLen, bool &bSteam )
{
	char executablePath[MAX_PATH];
	if ( !FileSystem_GetExecutableDir( executablePath, sizeof( executablePath ) ) )
		return FS_INVALID_PARAMETERS;

	if ( _snprintf_s( pFileSystemDLL, nMaxLen, _TRUNCATE, "%s\\filesystem_stdio.dll", executablePath ) < 0 )
		return FS_INVALID_PARAMETERS;

	bSteam = CommandLine()->FindParm( "-steam" ) || CommandLine()->FindParm( "-steamlocal" ) || _access( pFileSystemDLL, 0 ) != 0;
	if ( bSteam )
		Q_snprintf( pFileSystemDLL, nMaxLen, "%s\\filesystem_steam.dll", executablePath );

	return FS_OK;
}
