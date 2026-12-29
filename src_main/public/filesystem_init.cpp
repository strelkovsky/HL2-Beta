//====== Copyright © 1996-2004, Valve Corporation, All rights reserved. =======
//
// Purpose:
//
//=============================================================================

#include <windows.h>
#include <stdio.h>
#include <io.h>
#include <share.h>
#include "KeyValues.h"
#include "utlvector.h"
#include "filesystem_init.h"
#include "filesystem.h"
#include "tier1/strtools.h"
#include "vstdlib/icommandline.h"

#define GAMEINFO_FILENAME "gameinfo.txt"

CFSSearchPathsInit::CFSSearchPathsInit()
{
	m_pDirectoryName = NULL;
	m_pLanguage = NULL;
	m_pFileSystem = NULL;
	m_pBaseDir = NULL;
	m_nDXLevel = 0;
	m_ModPath[0] = 0;
}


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

static bool FileSystem_GetBaseDir( char *baseDir, int baseDirLen )
{
	if ( FileSystem_GetExecutableDir( baseDir, baseDirLen ) )
	{
		char *pSlash = Q_strrchr( baseDir, '\\' );
		if ( !pSlash )
			return false;
		*pSlash = 0;
		return true;
	}

	return false;
}

// The engine uses only the selected mod. Tools may start below the project root.
FSReturnCode_t LocateGameInfoFile( const char *pStartingDir, bool bOnlyUseStartingDir, char *pOutDir, int outDirLen )
{
	if ( !pStartingDir || !*pStartingDir || !pOutDir || outDirLen <= 0 )
		return FS_INVALID_PARAMETERS;

	DWORD len = GetFullPathNameA( pStartingDir, outDirLen, pOutDir, NULL );
	if ( !len || len >= (DWORD)outDirLen )
		return FS_INVALID_PARAMETERS;

	for ( ;; )
	{
		char filename[MAX_PATH];
		if ( _snprintf_s( filename, sizeof( filename ), _TRUNCATE, "%s\\" GAMEINFO_FILENAME, pOutDir ) < 0 )
			return FS_INVALID_PARAMETERS;
		if ( !_access( filename, 0 ) )
			return FS_OK;

		char *pSlash = Q_strrchr( pOutDir, '\\' );
		if ( bOnlyUseStartingDir || !pSlash || pSlash <= pOutDir + 2 )
			return FS_MISSING_GAMEINFO_FILE;
		*pSlash = 0;
	}
}

void AddLanguageGameDir( IFileSystem *pFileSystem, const char *pLocation, const char *pLanguage )
{
	char temp[MAX_PATH];
	if ( _snprintf_s( temp, sizeof(temp), _TRUNCATE, "%s_%s", pLocation, pLanguage ) >= 0 )
		pFileSystem->AddSearchPath( temp, "GAME", PATH_ADD_TO_TAIL );

	{
		// Also look in "..\localization\<folder>".
		char baseDir[MAX_PATH];
		char *tempPtr = NULL, *gameDir = NULL;

		Q_strncpy( baseDir, pLocation, sizeof(baseDir) );
		tempPtr = Q_strstr( baseDir, "\\game\\" );

		if ( tempPtr )
		{
			gameDir = tempPtr + Q_strlen( "\\game\\" );
			*tempPtr = 0;
			if ( _snprintf_s( temp, sizeof(temp), _TRUNCATE, "%s%clocalization%c%s_%s", baseDir, '\\', '\\', gameDir, pLanguage ) >= 0 )
				pFileSystem->AddSearchPath( temp, "GAME", PATH_ADD_TO_TAIL );
		}
	}
}


void AddGameBinDir( IFileSystem *pFileSystem, const char *pLocation )
{
	char temp[MAX_PATH];
	if ( _snprintf_s( temp, sizeof(temp), _TRUNCATE, "%s%cbin", pLocation, '\\' ) >= 0 )
		pFileSystem->AddSearchPath( temp, "GAMEBIN", PATH_ADD_TO_TAIL );
}

KeyValues* ReadKeyValuesFile( const char *pFilename )
{
	// Search paths are not installed yet.
	FILE *fp = _fsopen( pFilename, "rb", _SH_DENYNO );
	if ( !fp )
		return NULL;

	CUtlVector<char> buf;
	fseek( fp, 0, SEEK_END );
	long size = ftell( fp );
	if ( size <= 0 || size >= INT_MAX || fseek( fp, 0, SEEK_SET ) )
	{
		fclose( fp );
		return NULL;
	}
	buf.SetSize( size + 1 );
	size_t bytesRead = fread( buf.Base(), 1, size, fp );
	fclose( fp );
	if ( bytesRead != (size_t)size )
		return NULL;
	buf[size] = 0;

	KeyValues *kv = new KeyValues( "" );
	const char *pBuffer = buf.Base();
	if ( !strncmp( pBuffer, "\xEF\xBB\xBF", 3 ) )
		pBuffer += 3;
	if ( !kv->LoadFromBuffer( pFilename, pBuffer ) )
	{
		kv->deleteThis();
		return NULL;
	}
	return kv;
}

FSReturnCode_t LoadGameInfoFile(
	const char *pDirectoryName,
	KeyValues *&pMainFile,
	KeyValues *&pFileSystemInfo,
	KeyValues *&pSearchPaths )
{
	// If GameInfo.txt exists under pBaseDir, then this is their game directory.
	// All the filesystem mappings will be in this file.
	char gameinfoFilename[MAX_PATH];
	if ( _snprintf_s( gameinfoFilename, sizeof( gameinfoFilename ), _TRUNCATE, "%s\\" GAMEINFO_FILENAME, pDirectoryName ) < 0 )
		return FS_INVALID_PARAMETERS;

	pMainFile = ReadKeyValuesFile( gameinfoFilename );
	if ( !pMainFile )
		return _access( gameinfoFilename, 0 ) ? FS_MISSING_GAMEINFO_FILE : FS_INVALID_GAMEINFO_FILE;

	pFileSystemInfo = pMainFile->FindKey( "FileSystem" );
	if ( Q_stricmp( pMainFile->GetName(), "GameInfo" ) || !pFileSystemInfo )
	{
		pMainFile->deleteThis();
		return FS_INVALID_GAMEINFO_FILE;
	}

	// Now read in all the search paths.
	pSearchPaths = pFileSystemInfo->FindKey( "SearchPaths" );
	if ( !pSearchPaths )
	{
		pMainFile->deleteThis();
		return FS_INVALID_GAMEINFO_FILE;
	}
	return FS_OK;
}

static void FileSystem_AddLoadedSearchPath(
	CFSSearchPathsInit &initInfo,
	const char *pPathID,
	bool *bFirstGamePath,
	const char *fullLocationPath )
{
	// Add language, mod, and gamebin search paths automatically.
	if ( Q_stricmp( pPathID, "game" ) == 0 )
	{
		// The beta renderer uses per-game DirectX overrides.
		if ( initInfo.m_nDXLevel >= 60 && initInfo.m_nDXLevel < 80 )
		{
			char szPath[MAX_PATH];
			for ( int i = initInfo.m_nDXLevel / 10; i <= 7; ++i )
			{
				if ( _snprintf_s( szPath, sizeof(szPath), _TRUNCATE, "%s/platform_dx%d", fullLocationPath, i ) >= 0 )
					initInfo.m_pFileSystem->AddSearchPath( szPath, "GAME", PATH_ADD_TO_TAIL );
			}
		}

		// add the language path
		if ( initInfo.m_pLanguage )
		{
			AddLanguageGameDir( initInfo.m_pFileSystem, fullLocationPath, initInfo.m_pLanguage );
		}

		if ( CommandLine()->FindParm( "-tempcontent" ) != 0 )
		{
			char szPath[MAX_PATH];
			if ( _snprintf_s( szPath, sizeof(szPath), _TRUNCATE, "%s_tempcontent", fullLocationPath ) >= 0 )
				initInfo.m_pFileSystem->AddSearchPath( szPath, pPathID, PATH_ADD_TO_TAIL );
		}

		// mark the first "game" dir as the "MOD" dir
		if ( *bFirstGamePath )
		{
			*bFirstGamePath = false;
			initInfo.m_pFileSystem->AddSearchPath( fullLocationPath, "MOD", PATH_ADD_TO_TAIL );
			Q_strncpy( initInfo.m_ModPath, fullLocationPath, sizeof( initInfo.m_ModPath ) );
		}

		// add the game bin
		AddGameBinDir( initInfo.m_pFileSystem, fullLocationPath );
	}

	initInfo.m_pFileSystem->AddSearchPath( fullLocationPath, pPathID, PATH_ADD_TO_TAIL );
}


FSReturnCode_t FileSystem_LoadSearchPaths( CFSSearchPathsInit &initInfo )
{
	if ( !initInfo.m_pFileSystem || !initInfo.m_pDirectoryName )
		return FS_INVALID_PARAMETERS;

	initInfo.m_ModPath[0] = 0;
	char baseDir[MAX_PATH];
	if ( initInfo.m_pBaseDir )
		Q_strncpy( baseDir, initInfo.m_pBaseDir, sizeof( baseDir ) );
	else if ( !FileSystem_GetBaseDir( baseDir, sizeof( baseDir ) ) )
		return FS_INVALID_PARAMETERS;

	KeyValues *pMainFile, *pFileSystemInfo, *pSearchPaths;
	FSReturnCode_t retVal = LoadGameInfoFile( initInfo.m_pDirectoryName, pMainFile, pFileSystemInfo, pSearchPaths );
	if ( retVal != FS_OK )
		return retVal;

	#define GAMEINFOPATH_TOKEN		"|gameinfo_path|"
	#define BASESOURCEPATHS_TOKEN	"|all_source_engine_paths|"

	// Resolve the entire list before mounting anything. Legacy mods may have
	// a title-only gameinfo.txt and must keep their original search paths.
	bool bHasGamePath = false;
	for ( KeyValues *pCur=pSearchPaths->GetFirstSubKey(); pCur; pCur=pCur->GetNextKey() )
	{
		const char *pLocation = pCur->GetString();
		const char *pBaseDir = baseDir;
		if ( Q_stristr( pLocation, GAMEINFOPATH_TOKEN ) == pLocation )
		{
			pLocation += strlen( GAMEINFOPATH_TOKEN );
			pBaseDir = initInfo.m_pDirectoryName;
		}
		else if ( Q_stristr( pLocation, BASESOURCEPATHS_TOKEN ) == pLocation )
		{
			pLocation += strlen( BASESOURCEPATHS_TOKEN );
		}
		else if ( !*pLocation || *pLocation == '|' )
		{
			pMainFile->deleteThis();
			return FS_INVALID_GAMEINFO_FILE;
		}

		char path[MAX_PATH * 2], fullLocationPath[MAX_PATH];
		if ( *pLocation == '\\' || *pLocation == '/' || ( *pLocation && pLocation[1] == ':' ) )
			pBaseDir = "";
		int n = _snprintf_s( path, sizeof( path ), _TRUNCATE, "%s%s%s", pBaseDir, *pBaseDir ? "\\" : "", pLocation );
		DWORD len = n < 0 ? 0 : GetFullPathNameA( path, sizeof( fullLocationPath ), fullLocationPath, NULL );
		if ( !len || len >= sizeof( fullLocationPath ) )
		{
			pMainFile->deleteThis();
			return FS_INVALID_GAMEINFO_FILE;
		}
		while ( len > 3 && fullLocationPath[len-1] == '\\' )
			fullLocationPath[--len] = 0;
		if ( !Q_stricmp( pCur->GetName(), "game" ) )
			bHasGamePath = true;
		pCur->SetString( NULL, fullLocationPath );
	}

	if ( !bHasGamePath )
	{
		pMainFile->deleteThis();
		return FS_INVALID_GAMEINFO_FILE;
	}

	bool bFirstGamePath = true;
	for ( KeyValues *pCur=pSearchPaths->GetFirstSubKey(); pCur; pCur=pCur->GetNextKey() )
	{
		FileSystem_AddLoadedSearchPath( initInfo, pCur->GetName(), &bFirstGamePath, pCur->GetString() );
	}
	pMainFile->deleteThis();

	// Older VFileSystem009 DLLs write to the first path, ignoring its ID.
	initInfo.m_pFileSystem->AddSearchPath( initInfo.m_ModPath, "DEFAULT_WRITE_PATH", PATH_ADD_TO_HEAD );
	return FS_OK;
}

void FileSystem_AddSearchPath_Platform( IFileSystem *pFileSystem, const char *szGameInfoPath )
{
	char platform[MAX_PATH], path[MAX_PATH];
	if ( _snprintf_s( path, sizeof( path ), _TRUNCATE, "%s/../platform", szGameInfoPath ) < 0 )
		return;
	DWORD len = GetFullPathNameA( path, sizeof( platform ), platform, NULL );
	if ( len && len < sizeof( platform ) )
		pFileSystem->AddSearchPath( platform, "PLATFORM" );
}
