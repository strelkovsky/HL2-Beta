//====== Copyright © 1996-2004, Valve Corporation, All rights reserved. =======
//
// Purpose:
//
//=============================================================================

#include <windows.h>
#include <stdio.h>
#include <io.h>
#include <share.h>
#include <process.h>
#include "appframework/IAppSystemGroup.h"
#include "KeyValues.h"
#include "utlvector.h"
#include "filesystem_init.h"
#include "filesystem.h"
#include "tier1/strtools.h"
#include "vstdlib/icommandline.h"

#define GAMEINFO_FILENAME "gameinfo.txt"

static char g_FileSystemError[256];
static bool s_bUseVProjectBinDir = false;
static FSErrorMode_t g_FileSystemErrorMode = FS_ERRORMODE_VCONFIG;

// Call this to use a bin directory relative to VPROJECT
void FileSystem_UseVProjectBinDir( bool bEnable )
{
	s_bUseVProjectBinDir = bEnable;
}

CFSSearchPathsInit::CFSSearchPathsInit()
{
	m_pDirectoryName = NULL;
	m_pLanguage = NULL;
	m_pFileSystem = NULL;
	m_pBaseDir = NULL;
	m_nDXLevel = 0;
	m_ModPath[0] = 0;
}

CFSSteamSetupInfo::CFSSteamSetupInfo()
{
	m_pDirectoryName = NULL;
	m_bOnlyUseDirectoryName = false;
	m_bToolsMode = true;
	m_bNoGameInfo = false;
	m_GameInfoPath[0] = 0;
}


CFSLoadModuleInfo::CFSLoadModuleInfo()
{
	m_pFileSystemDLLName = NULL;
	m_ConnectFactory = NULL;
	m_pFileSystem = NULL;
	m_pModule = NULL;
}


CFSMountContentInfo::CFSMountContentInfo()
{
	m_bToolsMode = true;
	m_pDirectoryName = NULL;
	m_pFileSystem = NULL;
}


const char *FileSystem_GetLastErrorString()
{
	return g_FileSystemError;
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

static bool Sys_GetExecutableName( char *out, int len )
{
	DWORD length = ::GetModuleFileName( ( HINSTANCE )GetModuleHandle( NULL ), out, len );
	return length && length < (DWORD)len;
}

bool FileSystem_GetExecutableDir( char *exedir, int exeDirLen )
{
	if ( !exedir || exeDirLen <= 0 )
		return false;
	exedir[0] = 0;

	if ( s_bUseVProjectBinDir )
	{
		const char *pProject = GetVProjectCmdLineValue();
		if ( !pProject )
		{
			pProject = getenv( GAMEDIR_TOKEN );
		}
		return pProject && _snprintf_s( exedir, exeDirLen, _TRUNCATE, "%s\\..\\bin", pProject ) >= 0;
	}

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

void LaunchVConfig()
{
	char vconfigExe[MAX_PATH];
	if ( !FileSystem_GetExecutableDir( vconfigExe, sizeof( vconfigExe ) ) ||
		 strlen( vconfigExe ) + sizeof( "\\vconfig.exe" ) > sizeof( vconfigExe ) )
		return;
	strcat_s( vconfigExe, "\\vconfig.exe" );

	const char *argv[] = { vconfigExe, "-allowdebug", NULL };
	_spawnv( _P_NOWAIT, vconfigExe, argv );
}

const char* GetVProjectCmdLineValue()
{
	return CommandLine()->ParmValue( "-vproject", CommandLine()->ParmValue( "-game" ) );
}

FSReturnCode_t SetupFileSystemError( bool bRunVConfig, FSReturnCode_t retVal, const char *pMsg, ... )
{
	va_list marker;
	va_start( marker, pMsg );
	Q_vsnprintf( g_FileSystemError, sizeof( g_FileSystemError ), pMsg, marker );
	va_end( marker );

	Warning( "%s\n", g_FileSystemError );

	// Run vconfig?
	// Don't do it if they specifically asked for it not to, or if they manually specified a vconfig with -game or -vproject.
	if ( bRunVConfig && g_FileSystemErrorMode == FS_ERRORMODE_VCONFIG && !CommandLine()->FindParm( CMDLINEOPTION_NOVCONFIG ) && !GetVProjectCmdLineValue() )
	{
		LaunchVConfig();
	}

	if ( g_FileSystemErrorMode == FS_ERRORMODE_AUTO || g_FileSystemErrorMode == FS_ERRORMODE_VCONFIG )
	{
		Error( "%s\n", g_FileSystemError );
	}

	return retVal;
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
		return SetupFileSystemError( false, FS_INVALID_PARAMETERS, "GameInfo path too long." );

	pMainFile = ReadKeyValuesFile( gameinfoFilename );
	if ( !pMainFile )
	{
		if ( _access( gameinfoFilename, 0 ) )
			return SetupFileSystemError( true, FS_MISSING_GAMEINFO_FILE, "%s is missing.", gameinfoFilename );
		return SetupFileSystemError( true, FS_INVALID_GAMEINFO_FILE, "%s is not a valid format.", gameinfoFilename );
	}

	pFileSystemInfo = pMainFile->FindKey( "FileSystem" );
	if ( Q_stricmp( pMainFile->GetName(), "GameInfo" ) || !pFileSystemInfo )
	{
		pMainFile->deleteThis();
		return SetupFileSystemError( true, FS_INVALID_GAMEINFO_FILE, "%s is not a valid format.", gameinfoFilename );
	}

	// Now read in all the search paths.
	pSearchPaths = pFileSystemInfo->FindKey( "SearchPaths" );
	if ( !pSearchPaths )
	{
		pMainFile->deleteThis();
		return SetupFileSystemError( true, FS_INVALID_GAMEINFO_FILE, "%s is not a valid format.", gameinfoFilename );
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
		return SetupFileSystemError( false, FS_INVALID_PARAMETERS, "FileSystem_LoadSearchPaths: Invalid parameters specified." );

	initInfo.m_ModPath[0] = 0;
	char baseDir[MAX_PATH];
	if ( initInfo.m_pBaseDir )
		Q_strncpy( baseDir, initInfo.m_pBaseDir, sizeof( baseDir ) );
	else if ( !FileSystem_GetBaseDir( baseDir, sizeof( baseDir ) ) )
		return SetupFileSystemError( false, FS_INVALID_PARAMETERS, "FileSystem_GetBaseDir failed." );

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
			return SetupFileSystemError( true, FS_INVALID_GAMEINFO_FILE, "Invalid search path in %s\\gameinfo.txt.", initInfo.m_pDirectoryName );
		}

		char path[MAX_PATH * 2], fullLocationPath[MAX_PATH];
		if ( *pLocation == '\\' || *pLocation == '/' || ( *pLocation && pLocation[1] == ':' ) )
			pBaseDir = "";
		int n = _snprintf_s( path, sizeof( path ), _TRUNCATE, "%s%s%s", pBaseDir, *pBaseDir ? "\\" : "", pLocation );
		DWORD len = n < 0 ? 0 : GetFullPathNameA( path, sizeof( fullLocationPath ), fullLocationPath, NULL );
		if ( !len || len >= sizeof( fullLocationPath ) )
		{
			pMainFile->deleteThis();
			return SetupFileSystemError( true, FS_INVALID_GAMEINFO_FILE, "Invalid search path in %s\\gameinfo.txt.", initInfo.m_pDirectoryName );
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
		return SetupFileSystemError( true, FS_INVALID_GAMEINFO_FILE, "No Game search path in %s\\gameinfo.txt.", initInfo.m_pDirectoryName );
	}

	bool bFirstGamePath = true;
	for ( KeyValues *pCur=pSearchPaths->GetFirstSubKey(); pCur; pCur=pCur->GetNextKey() )
	{
		FileSystem_AddLoadedSearchPath( initInfo, pCur->GetName(), &bFirstGamePath, pCur->GetString() );
	}
	pMainFile->deleteThis();

	initInfo.m_pFileSystem->AddSearchPath( initInfo.m_ModPath, "DEFAULT_WRITE_PATH", PATH_ADD_TO_HEAD );
	initInfo.m_pFileSystem->MarkPathIDByRequestOnly( "EXECUTABLE_PATH", true );
	initInfo.m_pFileSystem->MarkPathIDByRequestOnly( "GAMEBIN", true );
	initInfo.m_pFileSystem->MarkPathIDByRequestOnly( "MOD", true );
	initInfo.m_pFileSystem->MarkPathIDByRequestOnly( "DEFAULT_WRITE_PATH", true );
	return FS_OK;
}

bool DoesFileExistIn( const char *pDirectoryName, const char *pFilename )
{
	char filename[MAX_PATH];
	if ( _snprintf_s( filename, sizeof( filename ), _TRUNCATE, "%s\\%s", pDirectoryName, pFilename ) < 0 )
		return false;

	DWORD attributes = GetFileAttributesA( filename );
	return attributes != INVALID_FILE_ATTRIBUTES && !( attributes & FILE_ATTRIBUTE_DIRECTORY );
}

namespace
{
	SuggestGameInfoDirFn_t & GetSuggestGameInfoDirFn( void )
	{
		static SuggestGameInfoDirFn_t s_pfnSuggestGameInfoDir = NULL;
		return s_pfnSuggestGameInfoDir;
	}
}; // `anonymous` namespace

SuggestGameInfoDirFn_t SetSuggestGameInfoDirFn( SuggestGameInfoDirFn_t pfnNewFn )
{
	SuggestGameInfoDirFn_t &rfn = GetSuggestGameInfoDirFn();
	SuggestGameInfoDirFn_t pfnOldFn = rfn;
	rfn = pfnNewFn;
	return pfnOldFn;
}

static FSReturnCode_t TryLocateGameInfoFile( char *pOutDir, int outDirLen, bool bBubbleDir )
{
	char path[MAX_PATH];
	DWORD len = GetFullPathNameA( pOutDir, sizeof( path ), path, NULL );
	if ( !len || len >= sizeof( path ) || len >= (DWORD)outDirLen )
		return FS_INVALID_PARAMETERS;

	// Try the supplied directory, then the matching content -> game directory.
	for ( ;; )
	{
		Q_strncpy( pOutDir, path, outDirLen );
		for ( ;; )
		{
			if ( DoesFileExistIn( pOutDir, GAMEINFO_FILENAME ) )
				return FS_OK;

			char *pSlash = Q_strrchr( pOutDir, '\\' );
			if ( !bBubbleDir || !pSlash || pSlash <= pOutDir + 2 )
				break;
			*pSlash = 0;
		}

		char *pchContentFix = Q_stristr( path, "\\content\\" );
		if ( !pchContentFix )
			return FS_MISSING_GAMEINFO_FILE;
		memcpy( pchContentFix, "\\game\\", 6 );
		memmove( pchContentFix + 6, pchContentFix + 9, strlen( pchContentFix + 9 ) + 1 );
	}
}

FSReturnCode_t LocateGameInfoFile( const CFSSteamSetupInfo &fsInfo, char *pOutDir, int outDirLen )
{
	// Engine and Hammer don't want to search around for it.
	const char *pProject = fsInfo.m_bOnlyUseDirectoryName ? fsInfo.m_pDirectoryName : GetVProjectCmdLineValue();
	if ( fsInfo.m_bOnlyUseDirectoryName || pProject )
	{
		if ( !pProject || !*pProject )
			return SetupFileSystemError( false, FS_MISSING_GAMEINFO_FILE, "No game directory specified." );

		DWORD len = GetFullPathNameA( pProject, outDirLen, pOutDir, NULL );
		if ( !len || len >= (DWORD)outDirLen || len + sizeof( "\\" GAMEINFO_FILENAME ) > MAX_PATH )
			return SetupFileSystemError( false, FS_INVALID_PARAMETERS, "Invalid game directory: %s", pProject );
		if ( DoesFileExistIn( pOutDir, GAMEINFO_FILENAME ) )
			return FS_OK;
		if ( fsInfo.m_bNoGameInfo )
		{
			// A beta launcher can specify an old mod without gameinfo.txt.
			if ( !fsInfo.m_bOnlyUseDirectoryName )
				pOutDir[0] = 0;
			return FS_OK;
		}
		return SetupFileSystemError( true, FS_MISSING_GAMEINFO_FILE, "Setup file '%s' doesn't exist in subdirectory '%s'.", GAMEINFO_FILENAME, pProject );
	}

	if ( fsInfo.m_bNoGameInfo )
	{
		pOutDir[0] = 0;
		return FS_OK;
	}

	// Ask the application if it can provide us with a game info directory
	{
		bool bBubbleDir = true;
		SuggestGameInfoDirFn_t pfnSuggestGameInfoDirFn = GetSuggestGameInfoDirFn();
		if ( pfnSuggestGameInfoDirFn &&
			( * pfnSuggestGameInfoDirFn )( &fsInfo, pOutDir, outDirLen, &bBubbleDir ) &&
			FS_OK == TryLocateGameInfoFile( pOutDir, outDirLen, bBubbleDir ) )
			return FS_OK;
	}

	// Try the VProject environment variable.
	pProject = getenv( GAMEDIR_TOKEN );
	if ( pProject && *pProject && (int)strlen( pProject ) < outDirLen )
	{
		Q_strncpy( pOutDir, pProject, outDirLen );
		if ( TryLocateGameInfoFile( pOutDir, outDirLen, false ) == FS_OK )
			return FS_OK;
	}

	if ( fsInfo.m_pDirectoryName && (int)strlen( fsInfo.m_pDirectoryName ) < outDirLen )
	{
		Q_strncpy( pOutDir, fsInfo.m_pDirectoryName, outDirLen );
		if ( TryLocateGameInfoFile( pOutDir, outDirLen, true ) == FS_OK )
			return FS_OK;
	}

	Q_strncpy( pOutDir, ".", outDirLen );
	if ( TryLocateGameInfoFile( pOutDir, outDirLen, true ) == FS_OK )
		return FS_OK;

	return SetupFileSystemError( true, FS_MISSING_GAMEINFO_FILE, "Unable to find %s. Specify -game or -vproject.", GAMEINFO_FILENAME );
}

FSReturnCode_t FileSystem_SetBasePaths( IFileSystem *pFileSystem )
{
	char executablePath[MAX_PATH];
	if ( !FileSystem_GetExecutableDir( executablePath, sizeof( executablePath ) ) )
		return SetupFileSystemError( false, FS_INVALID_PARAMETERS, "FileSystem_GetExecutableDir failed." );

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
		return SetupFileSystemError( false, FS_INVALID_PARAMETERS, "FileSystem_GetExecutableDir failed." );

	bSteam = CommandLine()->FindParm( "-steam" ) || CommandLine()->FindParm( "-steamlocal" );
	const char *pDLLName = bSteam ? "filesystem_steam.dll" : "filesystem_stdio.dll";
	if ( _snprintf_s( pFileSystemDLL, nMaxLen, _TRUNCATE, "%s\\%s", executablePath, pDLLName ) < 0 )
		return SetupFileSystemError( false, FS_INVALID_PARAMETERS, "File system DLL path too long." );

	return FS_OK;
}

FSReturnCode_t FileSystem_SetupSteamEnvironment( CFSSteamSetupInfo &fsInfo )
{
	// First, locate the directory with gameinfo.txt.
	FSReturnCode_t ret = LocateGameInfoFile( fsInfo, fsInfo.m_GameInfoPath, sizeof( fsInfo.m_GameInfoPath ) );
	if ( ret != FS_OK )
		return ret;

	// This is so that processes spawned by this application will have the same VPROJECT
	if ( _putenv_s( GAMEDIR_TOKEN, fsInfo.m_GameInfoPath ) != 0 )
		return SetupFileSystemError( false, FS_UNABLE_TO_INIT, "Unable to set VProject." );

	return FS_OK;
}

//-----------------------------------------------------------------------------
// Loads the file system module
//-----------------------------------------------------------------------------
FSReturnCode_t FileSystem_LoadFileSystemModule( CFSLoadModuleInfo &fsInfo )
{
	if ( !fsInfo.m_pFileSystemDLLName )
		return SetupFileSystemError( false, FS_INVALID_PARAMETERS, "No file system DLL specified." );

	// First, locate the directory with gameinfo.txt.
	FSReturnCode_t ret = FileSystem_SetupSteamEnvironment( fsInfo );
	if ( ret != FS_OK )
		return ret;

	// Now that the environment is setup, load the filesystem module.
	if ( !Sys_LoadInterface(
		fsInfo.m_pFileSystemDLLName,
		FILESYSTEM_INTERFACE_VERSION,
		&fsInfo.m_pModule,
		(void**)&fsInfo.m_pFileSystem ) )
	{
		return SetupFileSystemError( false, FS_UNABLE_TO_INIT, "Can't load %s.", fsInfo.m_pFileSystemDLLName );
	}

	bool bConnected = fsInfo.m_pFileSystem->Connect( fsInfo.m_ConnectFactory );
	if ( !bConnected || fsInfo.m_pFileSystem->Init() != INIT_OK )
	{
		if ( bConnected )
			fsInfo.m_pFileSystem->Disconnect();
		Sys_UnloadModule( fsInfo.m_pModule );
		fsInfo.m_pModule = NULL;
		fsInfo.m_pFileSystem = NULL;
		return SetupFileSystemError( false, FS_UNABLE_TO_INIT, "%s IFileSystem::%s failed.",
			fsInfo.m_pFileSystemDLLName, bConnected ? "Init" : "Connect" );
	}

	return FS_OK;
}


FSReturnCode_t FileSystem_MountContent( CFSMountContentInfo &mountContentInfo )
{
	if ( !mountContentInfo.m_pFileSystem )
		return SetupFileSystemError( false, FS_INVALID_PARAMETERS, "FileSystem_MountContent: Invalid parameters specified." );

	return FileSystem_SetBasePaths( mountContentInfo.m_pFileSystem );
}

void FileSystem_SetErrorMode( FSErrorMode_t errorMode )
{
	g_FileSystemErrorMode = errorMode;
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
