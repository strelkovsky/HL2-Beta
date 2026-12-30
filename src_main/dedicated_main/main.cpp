//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose:
//
// $NoKeywords: $
//
//=============================================================================//
//-----------------------------------------------------------------------------
// This is just a little redirection tool so I can get all the dlls in bin
//-----------------------------------------------------------------------------

#include <windows.h>
#include <stdio.h>
#include <assert.h>
#include <direct.h>

typedef int (*DedicatedMain_t)( HINSTANCE hInstance, HINSTANCE hPrevInstance,
							  LPSTR lpCmdLine, int nCmdShow );

//-----------------------------------------------------------------------------
// Purpose: Return the directory where this .exe is running from
// Output : char
//-----------------------------------------------------------------------------

static char *GetBaseDir( const char *pszBuffer )
{
	static char	basedir[ MAX_PATH ];
	char szBuffer[ MAX_PATH ];
	size_t j;
	char *pBuffer = NULL;

	strcpy( szBuffer, pszBuffer );

	pBuffer = strrchr( szBuffer,'\\' );
	if ( pBuffer )
	{
		*(pBuffer+1) = '\0';
	}

	strcpy( basedir, szBuffer );

	j = strlen( basedir );
	if (j > 0)
	{
		if ( ( basedir[ j-1 ] == '\\' ) ||
			 ( basedir[ j-1 ] == '/' ) )
		{
			basedir[ j-1 ] = 0;
		}
	}

	return basedir;
}

int APIENTRY WinMain( HINSTANCE hInstance, HINSTANCE hPrevInstance, LPSTR lpCmdLine, int nCmdShow )
{
	// Must add 'bin' to the path....
	char* pPath = getenv("PATH");
	if ( !pPath )
		pPath = "";

	// Use the .EXE name to determine the root directory
	char moduleName[ MAX_PATH ];
	char szBuffer[ 32768 ];
	DWORD moduleLength = GetModuleFileName( hInstance, moduleName, MAX_PATH );
	if ( !moduleLength || moduleLength >= MAX_PATH )
	{
		MessageBox( 0, "Failed calling GetModuleFileName", "Launcher Error", MB_OK );
		return 1;
	}

	// Get the root directory the .exe is in
	char* pRootDir = GetBaseDir( moduleName );
	const char *pSlash = strrchr( pRootDir, '\\' );
	const char *pBin = pSlash && !_stricmp( pSlash + 1, "bin" ) ? "" : "\\bin";

	int len = _snprintf( szBuffer, sizeof(szBuffer), "PATH=%s%s\\;%s", pRootDir, pBin, pPath );
	if ( len < 0 || static_cast<size_t>( len ) >= sizeof(szBuffer) || _putenv( szBuffer ) )
	{
		MessageBox( 0, "Failed to set the DLL search path.", "Launcher Error", MB_OK );
		return 1;
	}

	// Assemble the full path to our "dedicated.dll"
	_snprintf(szBuffer, sizeof(szBuffer), "%s%s\\dedicated.dll", pRootDir, pBin);
	szBuffer[sizeof(szBuffer) - 1] = '\0';

	HINSTANCE launcher = LoadLibraryEx(szBuffer, NULL, LOAD_WITH_ALTERED_SEARCH_PATH);
	if (!launcher)
	{
		char *pszError = NULL;
		FormatMessage(FORMAT_MESSAGE_ALLOCATE_BUFFER | FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, NULL, GetLastError(), MAKELANGID(LANG_NEUTRAL, SUBLANG_DEFAULT), (LPTSTR)&pszError, 0, NULL);

		char szBuf[1024];
		_snprintf(szBuf, sizeof(szBuf), "Failed to load the dedicated DLL:\n\n%s", pszError ? pszError : "Unknown Windows error." );
		szBuf[sizeof(szBuf) - 1] = '\0';
		MessageBox( 0, szBuf, "Launcher Error", MB_OK );

		LocalFree(pszError);
		return 1;
	}

	DedicatedMain_t main = (DedicatedMain_t)GetProcAddress( launcher, "DedicatedMain" );
	if ( !main )
	{
		MessageBox( 0, "DedicatedMain export was not found in dedicated.dll.", "Launcher Error", MB_OK );
		FreeLibrary( launcher );
		return 1;
	}
	return main( hInstance, hPrevInstance, lpCmdLine, nCmdShow );
}
