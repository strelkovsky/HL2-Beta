//========= Copyright � 1996-2001, Valve LLC, All rights reserved. ============
//
// Purpose: 
//
// $NoKeywords: $
//=============================================================================

#include "BaseFileSystem.h"
#include "characterset.h"
#include "KeyValues.h"
#include "keyvaluescompiler.h"
#include "ifilelist.h"
#include <shellapi.h>
#include <io.h>
#include "utlbuffer.h"
#include "tier0/dbg.h"
#include "tier0/vprof.h"
#include "tier1/strtools.h"
#include <limits.h>
#include "vstdlib/ICommandLine.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

#define BSPOUTPUT	0	// bsp output flag -- determines type of fs_log output to generate


CBaseFileSystem* CBaseFileSystem::CSearchPath::m_fs = 0;

static void FixSlashes( char *str );
static void FixPath( char *str );
static void StripFilename (char *path);


// Case-insensitive symbol table for path IDs.
CUtlSymbolTable g_PathIDTable( 0, 32, true );


//-----------------------------------------------------------------------------
// constructor
//-----------------------------------------------------------------------------

CBaseFileSystem::CBaseFileSystem()
//: m_OpenedFiles( 0, 32, OpenedFileLessFunc )
{
	m_nMapAccess = 0;
	m_pWantCRCList = NULL;
	m_pAllowFromDiskList = NULL;
	m_bWhitelistFileTracking = false;
	m_WhitelistSpewFlags = 0;
	m_DirtyDiskReportFunc = NULL;
	memset( m_PreloadData, 0, sizeof( m_PreloadData ) );
	m_pThreadPool = NULL;
	m_nAsyncSuspend = 0;
	// Clear out statistics
	memset(&m_Stats,0,sizeof(m_Stats));

	CSearchPath::m_fs = this;

	m_fwLevel		= FILESYSTEM_WARNING_REPORTUNCLOSED;
	m_pfnWarning	= NULL;
	m_pLogFile			= NULL;
	m_bOutputDebugString = false;
	CUtlSymbol::DisableStaticSymbolTable();
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
CBaseFileSystem::~CBaseFileSystem()
{
}


//-----------------------------------------------------------------------------
// Methods of IAppSystem
//-----------------------------------------------------------------------------
void *CBaseFileSystem::QueryInterface( const char *pInterfaceName )
{
	return Sys_GetFactoryThis()( pInterfaceName, NULL );
}

InitReturnVal_t CBaseFileSystem::Init()
{
	InitReturnVal_t nRetVal = BaseClass::Init();
	if ( nRetVal != INIT_OK )
		return nRetVal;

	if ( getenv( "fs_debug" ) )
	{
		m_bOutputDebugString = true;
	}

	const char *logFileName = getenv( "fs_log" );
	if( logFileName )
	{
		m_pLogFile = fopen( logFileName, "w" ); // STEAM OK
		if ( !m_pLogFile )
		{
			BaseClass::Shutdown();
			return INIT_FAILED;
		}
	}

	// Add the executable directory as a default search path for the executable.
	if ( CommandLine()->ParmCount() != 0 )
	{
		const char *pExeName = CommandLine()->GetParm( 0 );
		if ( pExeName )
		{
			char pExeDir[ MAX_PATH ];
			strcpy( pExeDir, pExeName );
			char *pSlash;
			char *pSlash2;
			pSlash = strrchr( pExeDir,'\\' );
			pSlash2 = strrchr( pExeDir,'/' );
			if ( pSlash2 > pSlash )
			{
				pSlash = pSlash2;
			}
			if (pSlash)
			{
				*pSlash = 0;
			}

			AddSearchPath( pExeDir, "EXECUTABLE_PATH", PATH_ADD_TO_TAIL );
		}
	}

	// Standalone hosts and VFileSystem009 clients do not run FileSystem_LoadSearchPaths.
	MarkPathIDByRequestOnly( "EXECUTABLE_PATH", true );
	MarkPathIDByRequestOnly( "GAMEBIN", true );
	MarkPathIDByRequestOnly( "MOD", true );
	MarkPathIDByRequestOnly( "DEFAULT_WRITE_PATH", true );
	InitAsync();
	return INIT_OK;
}

void CBaseFileSystem::Shutdown()
{
	AsyncFinishAllWrites();
	ShutdownAsync();
	DiscardPreloadData();
	RegisterFileWhitelist( NULL, NULL, NULL );
	EnableWhitelistFileTracking( false );
	m_LogFuncs.Purge();
	m_PathIDByRequestOnly.Purge();

	if( m_pLogFile )
	{
		fclose( m_pLogFile );
		m_pLogFile = NULL;
	}

	RemoveAllSearchPaths();
	Trace_DumpUnclosedFiles();
	BaseClass::Shutdown();
}


static bool FS_IsAbsolutePath( const char *path )
{
    return ( path[0] && path[1] == ':' ) || path[0] == '/' || path[0] == '\\';
}

//-----------------------------------------------------------------------------
// Computes a full write path
//-----------------------------------------------------------------------------
inline bool CBaseFileSystem::ComputeFullWritePath( char *pDest, size_t destSize, const char *pRelativePath, const char *pWritePathID )
{
	const char *base = FS_IsAbsolutePath( pRelativePath ) ? "" : GetWritePath( pWritePathID );
	size_t baseLength = strlen( base );
	size_t relativeLength = strlen( pRelativePath );
	if ( baseLength >= destSize || relativeLength >= destSize - baseLength )
	{
		Warning( FILESYSTEM_WARNING, "FS: write path is too long\n" );
		return false;
	}
	memcpy( pDest, base, baseLength );
	memcpy( pDest + baseLength, pRelativePath, relativeLength + 1 );
	FixSlashes( pDest );
	return true;
}


//-----------------------------------------------------------------------------
// Purpose: 
// Input  : src1 - 
//			src2 - 
// Output : Returns true on success, false on failure.
//-----------------------------------------------------------------------------
bool CBaseFileSystem::OpenedFileLessFunc( COpenedFile const& src1, COpenedFile const& src2 )
{
	return src1.m_pFile < src2.m_pFile;
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : *filename - 
//			*options - 
// Output : FILE
//-----------------------------------------------------------------------------
FILE *CBaseFileSystem::Trace_FOpen( const char *filename, const char *options )
{
	AUTO_LOCK( m_OpenedFilesMutex );
	FILE *fp = FS_fopen( filename, options );
	if ( fp )
	{
		COpenedFile		file;

		file.SetName( filename );
		file.m_pFile	= fp;

		//m_OpenedFiles.Insert( file );
		m_OpenedFiles.AddToTail( file );

		if ( m_fwLevel >= FILESYSTEM_WARNING_REPORTALLACCESSES )
		{
			Warning( FILESYSTEM_WARNING_REPORTALLACCESSES, "---FS:  open %s %p %i\n", filename, fp, m_OpenedFiles.Count() );
		}
	}

	return fp;
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : *fp - 
//-----------------------------------------------------------------------------
void CBaseFileSystem::Trace_FClose( FILE *fp )
{
	AUTO_LOCK( m_OpenedFilesMutex );
	if ( fp )
	{
		COpenedFile file;
		file.m_pFile = fp;

		int result = m_OpenedFiles.Find( file );
		if ( result != -1 /*m_OpenedFiles.InvalidIdx()*/ )
		{
			COpenedFile found = m_OpenedFiles[ result ];
			if ( m_fwLevel >= FILESYSTEM_WARNING_REPORTALLACCESSES )
			{
				Warning( FILESYSTEM_WARNING_REPORTALLACCESSES, "---FS:  close %s %p %i\n", found.GetName(), fp, m_OpenedFiles.Count() );
			}
			m_OpenedFiles.Remove( result );
		}
		else
		{
			Assert( 0 );

			if ( m_fwLevel >= FILESYSTEM_WARNING_REPORTALLACCESSES )
			{
				Warning( FILESYSTEM_WARNING_REPORTALLACCESSES, "Tried to close unknown file pointer %p\n", fp );
			}
		}

		FS_fclose( fp );
	}
}


void CBaseFileSystem::Trace_FRead( int size, FILE* fp )
{
	if ( !fp || m_fwLevel < FILESYSTEM_WARNING_REPORTALLACCESSES_READ )
		return;

	COpenedFile file;
	file.m_pFile = fp;

	int result = m_OpenedFiles.Find( file );

	if( result != -1 )
	{
			COpenedFile found = m_OpenedFiles[ result ];

			Warning( FILESYSTEM_WARNING_REPORTALLACCESSES_READ, "---FS:  read %s %i %p\n", found.GetName(), size, fp  );
	} 
	else
	{
			Warning( FILESYSTEM_WARNING_REPORTALLACCESSES_READ, "Tried to read %i bytes from unknown file pointer %p\n", size, fp );

	}
}

void CBaseFileSystem::Trace_FWrite( int size, FILE* fp )
{
	if ( !fp || m_fwLevel < FILESYSTEM_WARNING_REPORTALLACCESSES_READWRITE )
		return;

	COpenedFile file;
	file.m_pFile = fp;

	int result = m_OpenedFiles.Find( file );

	if( result != -1 )
	{
		COpenedFile found = m_OpenedFiles[ result ];

		Warning( FILESYSTEM_WARNING_REPORTALLACCESSES_READWRITE, "---FS:  write %s %i %p\n", found.GetName(), size, fp  );
	} 
	else
	{
		Warning( FILESYSTEM_WARNING_REPORTALLACCESSES_READWRITE, "Tried to write %i bytes from unknown file pointer %p\n", size, fp );
	}
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CBaseFileSystem::Trace_DumpUnclosedFiles( void )
{
	AUTO_LOCK( m_OpenedFilesMutex );
	for ( int i = 0 ; i < m_OpenedFiles.Count(); i++ )
	{
		COpenedFile *found = &m_OpenedFiles[ i ];

		if ( m_fwLevel >= FILESYSTEM_WARNING_REPORTUNCLOSED )
		{
			Warning( FILESYSTEM_WARNING_REPORTUNCLOSED, "File %s was never closed\n", found->GetName() );
		}
	}
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CBaseFileSystem::PrintOpenedFiles( void )
{
	Trace_DumpUnclosedFiles();
}

//-----------------------------------------------------------------------------
// Search path
//-----------------------------------------------------------------------------

typedef struct
{
	CUtlSymbol			m_Name;
	int					filepos;
	int					filelen;
} TmpFileInfo_t;

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : packfile - 
//			offsetofpackinmetafile - if the .pak is embedded in another file, then all of it's offsets
//				need this offset added to them
//-----------------------------------------------------------------------------
bool CBaseFileSystem::PreparePackFile( CSearchPath& packfile, int offsetofpackinmetafile, int fileLen )
{
	Assert( packfile.m_bIsPackFile );
	Assert( packfile.m_hPackFile );
	if ( !packfile.m_hPackFile || !packfile.m_hPackFile->m_pFile ||
		offsetofpackinmetafile < 0 || fileLen < (int)sizeof(ZIP_EndOfCentralDirRecord) ||
		(long long)offsetofpackinmetafile + fileLen > INT_MAX )
		return false;

	// A BSP lump must fit in the underlying file, not just in its declared header.
	FILE *fp = packfile.m_hPackFile->m_pFile;
	FS_fseek( fp, 0, SEEK_END );
	long physicalLength = FS_ftell( fp );
	if ( physicalLength < 0 || (long long)offsetofpackinmetafile + fileLen > physicalLength )
		return false;

	FileHandle_t handle = (FileHandle_t)packfile.m_hPackFile;
	ZIP_EndOfCentralDirRecord rec = {};
	bool found = false;
	int endOffset = fileLen - (int)sizeof(rec);
	for ( ; endOffset >= 0; --endOffset )
	{
		Seek( handle, offsetofpackinmetafile + endOffset, FILESYSTEM_SEEK_HEAD );
		if ( Read( &rec, sizeof(rec), handle ) != sizeof(rec) ) return false;
		if ( rec.signature != 0x06054b50 ) continue;
		// Skip signatures in comments and reject directory offsets outside this ZIP.
		if ( (unsigned long long)endOffset + sizeof(rec) + rec.commentLength > (unsigned)fileLen ||
			(unsigned long long)rec.startOfCentralDirOffset + rec.centralDirectorySize > (unsigned)endOffset ||
			rec.numberOfThisDisk || rec.numberOfTheDiskWithStartOfCentralDirectory ||
			rec.nCentralDirectoryEntries_ThisDisk != rec.nCentralDirectoryEntries_Total ||
			!rec.nCentralDirectoryEntries_Total )
			continue;
		found = true;
		break;
	}
	if ( !found || rec.numberOfThisDisk || rec.numberOfTheDiskWithStartOfCentralDirectory ||
		rec.nCentralDirectoryEntries_ThisDisk != rec.nCentralDirectoryEntries_Total ||
		!rec.nCentralDirectoryEntries_Total )
		return false;

	int count = rec.nCentralDirectoryEntries_Total;
	TmpFileInfo_t *files = new TmpFileInfo_t[count];
	bool valid = true;
	unsigned long long centralEnd = (unsigned long long)rec.startOfCentralDirOffset + rec.centralDirectorySize;
	Seek( handle, offsetofpackinmetafile + (int)rec.startOfCentralDirOffset, FILESYSTEM_SEEK_HEAD );
	for ( int i = 0; i < count; ++i )
	{
		unsigned int position = Tell( handle );
		if ( position < (unsigned)offsetofpackinmetafile ||
			(unsigned long long)(position - offsetofpackinmetafile) + sizeof(ZIP_FileHeader) > centralEnd )
		{ valid = false; break; }
		ZIP_FileHeader header;
		if ( Read( &header, sizeof(header), handle ) != sizeof(header) ||
			header.signature != 0x02014b50 || header.compressionMethod != 0 ||
			(header.flags & 1) || header.compressedSize != header.uncompressedSize ||
			!header.fileNameLength || header.fileNameLength >= 1024 ||
			(unsigned long long)(position - offsetofpackinmetafile) + sizeof(header) +
				header.fileNameLength + header.extraFieldLength + header.fileCommentLength > centralEnd )
		{ valid = false; break; }
		char name[1024];
		if ( Read( name, header.fileNameLength, handle ) != header.fileNameLength )
		{ valid = false; break; }
		name[header.fileNameLength] = 0;
		FixSlashes( name );
		strlwr( name );
		files[i].m_Name = g_PathIDTable.AddString( name );
		files[i].filepos = (int)header.relativeOffsetOfLocalHeader;
		files[i].filelen = (int)header.uncompressedSize;
		if ( header.relativeOffsetOfLocalHeader > (unsigned)fileLen || header.uncompressedSize > (unsigned)fileLen )
		{ valid = false; break; }
		Seek( handle, header.extraFieldLength + header.fileCommentLength, FILESYSTEM_SEEK_CURRENT );
	}

	for ( int i = 0; valid && i < count; ++i )
	{
		if ( (unsigned long long)files[i].filepos + sizeof(ZIP_LocalFileHeader) > (unsigned)fileLen )
		{ valid = false; break; }
		Seek( handle, offsetofpackinmetafile + files[i].filepos, FILESYSTEM_SEEK_HEAD );
		ZIP_LocalFileHeader local;
		if ( Read( &local, sizeof(local), handle ) != sizeof(local) ||
			local.signature != 0x04034b50 || local.compressionMethod != 0 || (local.flags & 1) )
		{ valid = false; break; }
		unsigned long long dataStart = (unsigned long long)files[i].filepos + sizeof(local) +
			local.fileNameLength + local.extraFieldLength;
		if ( dataStart + files[i].filelen > (unsigned)fileLen )
		{ valid = false; break; }
		files[i].filepos = offsetofpackinmetafile + (int)dataStart;
	}

	if ( valid )
	{
		for ( int i = 0; i < count; ++i )
		{
			CPackFileEntry entry;
			entry.m_Name = files[i].m_Name;
			entry.m_nPosition = files[i].filepos;
			entry.m_nLength = files[i].filelen;
			packfile.m_PackFiles.Insert( entry );
		}
		packfile.m_nNumPackFiles = count;
	}
	else
	{
		Warning( FILESYSTEM_WARNING, "FS: invalid or compressed ZIP archive %s\n", packfile.GetPathString() );
	}
	delete[] files;
	return valid;
}

//-----------------------------------------------------------------------------
// Purpose: Search pPath for pak?.pak files and add to search path if found
// Input  : *pPath - 
//-----------------------------------------------------------------------------
void CBaseFileSystem::AddPackFiles( const char *pPath, CUtlSymbol pathID, SearchPathAdd_t addType )
{
	int pakcount = 0;
	int i;
	for (i=0 ; ; i++)
	{
		char		pakfile[ 512 ];
		char		fullpath[ 512 ];

		sprintf( pakfile, "zip%i.zip", i );
		sprintf( fullpath, "%s%s", pPath, pakfile );

		FixSlashes( fullpath );

		struct	_stat buf;
		if( FS_stat( fullpath, &buf ) == -1 )
			break;

		++pakcount;
	}

	// Add any zip files in the format zip0.zip zip1.zip . . . 
	// Add them backwards so zip1 is higher priority than zip0, etc.
	char pakfile[ 512 ];
	char fullpath[ 512 ];
	int nCount = 0;
	for ( i=pakcount-1 ; i >= 0; i-- )
	{
		sprintf( pakfile, "zip%i.zip", i );
		sprintf( fullpath, "%s%s", pPath, pakfile );

		FixSlashes( fullpath );

		if ( AddPackFile( fullpath, pPath, pathID, addType == PATH_ADD_TO_TAIL ? m_SearchPaths.Count() : nCount ) )
			++nCount;
	}
}

bool CBaseFileSystem::AddPackFile( const char *fullpath, const char *pathID )
{
	AUTO_LOCK( m_SearchPathsMutex );
	char path[MAX_PATH];
	Q_strncpy( path, fullpath, sizeof( path ) );
	FixSlashes( path );
	char *slash = strrchr( path, '\\' );
	if ( slash )
		slash[1] = 0;
	else
		path[0] = 0;
	return AddPackFile( fullpath, path, g_PathIDTable.AddString( pathID ), m_SearchPaths.Count() );
}

bool CBaseFileSystem::AddPackFile( const char *fullpath, const char *pPath, CUtlSymbol pathID, int nIndex )
{
	struct _stat buf;
	if ( FS_stat( fullpath, &buf ) == -1 )
		return false;

	m_SearchPaths.InsertBefore( nIndex );
	CSearchPath *sp = &m_SearchPaths[ nIndex ];

	sp->m_Path			= g_PathIDTable.AddString( pPath );
	sp->m_PathID		= pathID;
	sp->m_bIsPackFile	= true;
	sp->m_lPackFileTime = buf.st_mtime;
	sp->m_hPackFile		= new CFileHandle;
	sp->m_ZipName = g_PathIDTable.AddString( fullpath );
	sp->m_hPackFile->m_pFile = Trace_FOpen( fullpath, "rb" );
	if ( !sp->m_hPackFile->m_pFile )
	{
		delete sp->m_hPackFile;
		sp->m_hPackFile = NULL;
		m_SearchPaths.Remove( nIndex );
		return false;
	}

	FS_fseek( sp->m_hPackFile->m_pFile, 0, SEEK_END );
	int len = FS_ftell( sp->m_hPackFile->m_pFile );
	FS_fseek( sp->m_hPackFile->m_pFile, 0, SEEK_SET );

	if ( !PreparePackFile( *sp, 0, len ) )
	{
		m_SearchPaths.Remove( nIndex );
		return false;
	}
	m_PackFileHandles.AddToTail( sp->m_hPackFile->m_pFile );
	return true;
}

bool CBaseFileSystem::UnzipFile( const char *pFileName, const char *pPath, const char *pDestination )
{
	AUTO_LOCK( m_SearchPathsMutex );
	char archive[MAX_PATH];
	if ( !RelativePathToFullPath( pFileName, pPath, archive, sizeof( archive ), FILTER_CULLPACK ) )
		return false;

	CSearchPath pack;
	pack.m_bIsPackFile = true;
	pack.m_hPackFile = new CFileHandle;
	FILE *fp = Trace_FOpen( archive, "rb" );
	if ( !fp )
	{
		delete pack.m_hPackFile;
		pack.m_hPackFile = NULL;
		return false;
	}
	pack.m_hPackFile->m_pFile = fp;
	FS_fseek( fp, 0, SEEK_END );
	if ( !PreparePackFile( pack, 0, FS_ftell( fp ) ) )
		return false;

	CreateDirHierarchy( pDestination, pPath );
	for ( int i = pack.m_PackFiles.FirstInorder(); i != pack.m_PackFiles.InvalidIndex(); i = pack.m_PackFiles.NextInorder( i ) )
	{
		const CPackFileEntry &entry = pack.m_PackFiles[i];
		const char *name = g_PathIDTable.String( entry.m_Name );
		char dest[MAX_PATH];
		if ( !*name || PATHSEPARATOR( *name ) || strchr( name, ':' ) || strstr( name, ".." ) ||
			_snprintf_s( dest, sizeof( dest ), _TRUNCATE, "%s\\%s", pDestination, name ) < 0 )
			return false;
		FixSlashes( dest );
		char *slash = strrchr( dest, '\\' );
		*slash = 0;
		CreateDirHierarchy( dest, pPath );
		*slash = '\\';
		if ( !slash[1] )
			continue;
		FileHandle_t output = Open( dest, "wb", pPath );
		if ( !output )
			return false;
		FS_fseek( fp, entry.m_nPosition, SEEK_SET );
		int remaining = entry.m_nLength;
		while ( remaining > 0 )
		{
			byte data[16384];
			int count = min( remaining, (int)sizeof( data ) );
			if ( FS_fread( data, 1, count, fp ) != count || Write( data, count, output ) != count )
				break;
			remaining -= count;
		}
		Close( output );
		if ( remaining )
			return false;
	}
	return true;
}

//-----------------------------------------------------------------------------
// Purpose: Wipe all map (.bsp) pak file search paths
//-----------------------------------------------------------------------------
void CBaseFileSystem::RemoveAllMapSearchPaths( void )
{
	for( int i = m_SearchPaths.Count() - 1; i >= 0; i-- )
	{
		if( !m_SearchPaths[i].m_bIsMapPath )
			continue;
		
		m_SearchPaths.Remove( i );
	}
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : *pPath - 
//-----------------------------------------------------------------------------
void CBaseFileSystem::AddMapPackFile( const char *pPath, const char *pathID, SearchPathAdd_t addType )
{
	// Remove previous
	RemoveAllMapSearchPaths();

	char *newPath;
	// +2 for '\0' and potential slash added at end.
	newPath = ( char * )_alloca( strlen( pPath ) + 2 );
	strcpy( newPath, pPath );
	strlwr( newPath );
	FixSlashes( newPath );

	// Open the .bsp and find the map lump
	char fullpath[ 512 ];
	if( strstr( newPath, ":\\" ) ) // If it's an absolute path, just use that.
	{
		strncpy( fullpath, newPath, sizeof(fullpath) );
		fullpath[ sizeof(fullpath) - 1 ] = 0;
	}
	else
	{
		if ( !GetLocalPath( newPath, fullpath ) )
		{
			// Couldn't find that .bsp file!!!
			return;
		}
	}

	FILE *fp = Trace_FOpen( fullpath, "rb" );
	if ( !fp )
	{
		// Couldn't open it
		Warning( FILESYSTEM_WARNING, "Couldn't open .bsp %s for embedded pack file check\n",
			fullpath );
		return;
	}

	// Get the .bsp file header
	dheader_t header;
	size_t headerBytes = FS_fread( &header, 1, sizeof( header ), fp );
	m_Stats.nBytesRead += headerBytes;
	m_Stats.nReads++;
	if ( headerBytes != sizeof(header) )
	{
		Trace_FClose( fp );
		return;
	}

	// BSP 19 keeps the same embedded ZIP layout as BSP 18.
	if ( header.ident != IDBSPHEADER || ( header.version != BSPVERSION && header.version != 19 ) )
	{
		Trace_FClose( fp );
		return;
	}

	// Find the LUMP_PAKFILE offset
	lump_t *packfile = &header.lumps[ LUMP_PAKFILE ];
	if ( packfile->filelen <= sizeof( lump_t ) )
	{
		// It's empty or only contains a file header ( so there are no entries ), so don't add to search paths
		Trace_FClose( fp );
		return;
	}

	// Seek to correct position
//	Seek( fp, packfile->fileofs, FILESYSTEM_SEEK_HEAD );
	FS_fseek( fp, packfile->fileofs, FILESYSTEM_SEEK_HEAD );

	int nIndex;
	if ( addType == PATH_ADD_TO_TAIL )
	{
		nIndex = m_SearchPaths.AddToTail();	
	}
	else
	{
		nIndex = m_SearchPaths.AddToHead();	
	}

	CSearchPath *sp = &m_SearchPaths[ nIndex ];
	
	sp->m_Path			= g_PathIDTable.AddString( newPath );
	sp->m_PathID		= g_PathIDTable.AddString( pathID );
	sp->m_bIsPackFile	= true;
	sp->m_bIsMapPath	= true;
	sp->m_lPackFileTime = GetFileTime( newPath );
	sp->m_hPackFile		= new CFileHandle;
	sp->m_ZipName = sp->m_Path;
	sp->m_hPackFile->m_pFile = fp;

	if ( PreparePackFile( *sp, packfile->fileofs, packfile->filelen ) )
	{
		m_PackFileHandles.AddToTail( sp->m_hPackFile->m_pFile );
	}
	else
	{
		// Failed for some reason, ignore it . .m_SearchPaths.Remove will close the file for us.
		m_SearchPaths.Remove( nIndex );
	}
}

void CBaseFileSystem::PrintSearchPaths( void )
{
	AUTO_LOCK( m_SearchPathsMutex );
	int i;
	Warning( FILESYSTEM_WARNING, "---------------\n" );
	Warning( FILESYSTEM_WARNING, "Paths:\n" );
	for( i = 0; i < m_SearchPaths.Count(); i++ )
	{
		CSearchPath *pSearchPath = &m_SearchPaths[i];
		Warning( FILESYSTEM_WARNING, "\"%s\" \"%s\"\n", ( const char * )pSearchPath->GetPathString(), ( const char * )pSearchPath->GetPathIDString() );
	}
}


//-----------------------------------------------------------------------------
// Purpose: This is where search paths are created.  map files are created at head of list (they occur after
//  file system paths have already been set ) so they get highest priority.  Otherwise, we add the disk (non-packfile)
//  path and then the paks if they exist for the path
// Input  : *pPath - 
//-----------------------------------------------------------------------------
void CBaseFileSystem::AddSearchPath( const char *pPath, const char *pathID, SearchPathAdd_t addType )
{
	AsyncFinishAll();
	AUTO_LOCK( m_SearchPathsMutex );
	// Map pak files have their own handler
	if ( Q_stristr( pPath, ".bsp" ) )
	{
		AddMapPackFile( pPath, pathID, addType );
		return;
	}

	// Clean up the name
	char *newPath;
	// +2 for '\0' and potential slash added at end.
	newPath = ( char * )_alloca( strlen( pPath ) + 2 );
	if ( pPath[0] == 0 )
	{
		newPath[0] = newPath[1] = 0;
	}
	else
	{
		strcpy( newPath, pPath );
#ifdef _WIN32
		strlwr( newPath );
#endif
		FixPath( newPath );
	}

	// Make sure that it doesn't already exist
	CUtlSymbol pathSym, pathIDSym;
	pathSym = g_PathIDTable.AddString( newPath );
	pathIDSym = g_PathIDTable.AddString( pathID );
	int i;
	for( i = 0; i < m_SearchPaths.Count(); i++ )
	{
		CSearchPath *pSearchPath = &m_SearchPaths[i];
		if( pSearchPath->m_Path == pathSym && pSearchPath->m_PathID == pathIDSym )
		{
			return;
		}
	}
	
	// Add to tail of list
	int nIndex;
	if ( addType == PATH_ADD_TO_TAIL )
	{
		nIndex = m_SearchPaths.AddToTail();

		// Add pack files for this path next
		AddPackFiles( newPath, pathIDSym, addType );
	}
	else
	{
		// We'll end up here with path -> pak files in path
		AddPackFiles( newPath, pathIDSym, addType );

		nIndex = m_SearchPaths.AddToHead();
	}

	// Grab last entry and set the path
	CSearchPath *sp = &m_SearchPaths[ nIndex ];
	
	sp->m_Path = pathSym;
	sp->m_PathID = pathIDSym;
	sp->m_bReadOnly = ( addType == PATH_ADD_TO_HEAD_READONLY );

#ifdef _DEBUG
	PrintSearchPaths();
#endif
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : *pPath - 
// Output : Returns true on success, false on failure.
//-----------------------------------------------------------------------------
bool CBaseFileSystem::RemoveSearchPath( const char *pPath, const char *pathID )
{
	AsyncFinishAll();
	AUTO_LOCK( m_SearchPathsMutex );
	char *newPath = NULL;

	if ( pPath )
	{
		// +2 for '\0' and potential slash added at end.
		newPath = ( char * )_alloca( strlen( pPath ) + 2 );
		strcpy( newPath, pPath );
#ifdef _WIN32
		strlwr( newPath );
#endif
		// BSP paths are files, not directories; empty paths have no trailing slash.
		if ( !newPath[0] || Q_stristr( newPath, ".bsp" ) )
			FixSlashes( newPath );
		else
			FixPath( newPath );
	}

	CUtlSymbol lookup = g_PathIDTable.AddString( newPath );
	CUtlSymbol id = g_PathIDTable.AddString( pathID );

	bool bret = false;

	// Count backward since we're possibly deleting one or more pack files, too
	int i;
	for( i = m_SearchPaths.Count() - 1; i >= 0; i-- )
	{
		if( newPath && m_SearchPaths[i].m_Path != lookup )
			continue;
		if( pathID && m_SearchPaths[i].m_PathID != id )
			continue;
		
		m_SearchPaths.Remove( i );
		bret = true;
	}
	return bret;
}


//-----------------------------------------------------------------------------
// Purpose:
//-----------------------------------------------------------------------------
void CBaseFileSystem::RemoveSearchPaths( const char *szPathID )
{
	AsyncFinishAll();
	AUTO_LOCK( m_SearchPathsMutex );
	CUtlSymbol id = g_PathIDTable.Find( szPathID );
	for ( int i = m_SearchPaths.Count() - 1; i >= 0; --i )
	{
		if ( m_SearchPaths[i].m_PathID == id )
			m_SearchPaths.Remove( i );
	}
}

void CBaseFileSystem::MarkPathIDByRequestOnly( const char *pPathID, bool bRequestOnly )
{
	AUTO_LOCK( m_SearchPathsMutex );
	CUtlSymbol id = g_PathIDTable.AddString( pPathID );
	if ( !bRequestOnly )
		m_PathIDByRequestOnly.FindAndRemove( id );
	else if ( !m_PathIDByRequestOnly.HasElement( id ) )
		m_PathIDByRequestOnly.AddToTail( id );
}

bool CBaseFileSystem::FilterByPathID( const CSearchPath *pSearchPath, const CUtlSymbol &pathID )
{
	if ( pathID.IsValid() )
		return pSearchPath->m_PathID != pathID;

	return m_PathIDByRequestOnly.HasElement( pSearchPath->m_PathID );
}

CBaseFileSystem::CSearchPath *CBaseFileSystem::FindWritePath( const char *pathID )
{
	CUtlSymbol lookup = g_PathIDTable.AddString( pathID );

	// a pathID has been specified, find the first match in the path list
	for (int i = 0; i < m_SearchPaths.Count(); i++)
	{
		// pak files are not allowed to be written to...
		if (m_SearchPaths[i].m_bIsPackFile || m_SearchPaths[i].m_bReadOnly)
			continue;

		if ( !FilterByPathID( &m_SearchPaths[i], lookup ) )
		{
			return &m_SearchPaths[i];
		}
	}

	return NULL;
}


//-----------------------------------------------------------------------------
// Purpose: Finds a search path that should be used for writing to, given a pathID
//-----------------------------------------------------------------------------
const char *CBaseFileSystem::GetWritePath( const char *pathID )
{
	// Language, DX and tempcontent overlays must not receive saves or screenshots.
	CSearchPath *pSearchPath = NULL;
	if ( pathID && !Q_stricmp( pathID, "GAME" ) )
	{
		pSearchPath = FindWritePath( "DEFAULT_WRITE_PATH" );
		if ( pSearchPath )
			return pSearchPath->GetPathString();
	}
	if (pathID)
	{
		pSearchPath = FindWritePath( pathID );
		if (pSearchPath)
		{
			return pSearchPath->GetPathString();
		}

		Warning( FILESYSTEM_WARNING, "Requested non-existent write path %s!\n", pathID );
	}

	// Fall back to the first writable path for legacy mods.
	pSearchPath = FindWritePath( "DEFAULT_WRITE_PATH" );
	if ( !pSearchPath )
		pSearchPath = FindWritePath( NULL );
	if (pSearchPath)
	{
		return pSearchPath->GetPathString();
	}

	// Hope this is reasonable!!
	return ".\\";
}


//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CBaseFileSystem::RemoveAllSearchPaths( void )
{
	AsyncFinishAll();
	AUTO_LOCK( m_SearchPathsMutex );
	m_SearchPaths.Purge();
	m_PackFileHandles.Purge();
}


//-----------------------------------------------------------------------------
// Purpose: The base file search goes through here
// Input  : *path - 
//			*pFileName - 
//			*pOptions - 
//			packfile - 
//			*filetime - 
// Output : FileHandle_t
//-----------------------------------------------------------------------------
FileHandle_t CBaseFileSystem::FindFile( const CSearchPath *path, const char *pFileName, const char *pOptions, char **ppszResolvedFilename )
{
	CFileHandle *fh;

	if ( path && path->m_bIsPackFile )
	{
		// Search the tree for the filename
		CPackFileEntry search;
		char *temp = (char *)_alloca( strlen( pFileName ) + 1 );
		strcpy( temp, pFileName );
		FixSlashes( temp );
		strlwr( temp );

		search.m_Name = g_PathIDTable.AddString( temp );

		int searchresult = path->m_PackFiles.Find( search );

		if ( searchresult != path->m_PackFiles.InvalidIndex() )
		{
			CPackFileEntry result = path->m_PackFiles[ searchresult ];

			fh = new CFileHandle;

			fh->m_pFile = ((CFileHandle *)path->m_hPackFile)->m_pFile;
			fh->m_nStartOffset = result.m_nPosition;
			fh->m_nLength = result.m_nLength;
			fh->m_nFileTime = path->m_lPackFileTime;
			fh->m_bPack = true;
			if ( ppszResolvedFilename )
			{
				char tempStr[MAX_PATH*2+2];
				V_snprintf( tempStr, sizeof( tempStr ), "%s%c%s", g_PathIDTable.String( path->m_ZipName ), CORRECT_PATH_SEPARATOR, pFileName );
				*ppszResolvedFilename = FileSystem_CopyString( tempStr );
			}
			return (FileHandle_t)fh;
		}
	}
	else
	{
		// Is it an absolute path?
		char *pTmpFileName; 
		if ( FS_IsAbsolutePath( pFileName ) )
		{
			pTmpFileName = ( char * )_alloca( strlen( pFileName ) + 1 );
			strcpy( pTmpFileName, pFileName );
		}
		else
		{
			pTmpFileName = ( char * )_alloca( strlen( path->GetPathString() ) + strlen( pFileName ) + 1 );
			strcpy( pTmpFileName, path->GetPathString() );
			strcat( pTmpFileName, pFileName );
			FixSlashes( pTmpFileName );
		}

		FILE *fp = Trace_FOpen( pTmpFileName, pOptions );
		if( fp )
		{
			if( m_pLogFile )
			{
				static char buf[1024];
#if BSPOUTPUT
				sprintf( buf, "%s\n%s\n", pFileName, pTmpFileName);
#else
				sprintf( buf, "copy \"\\srcdir\\%s\" \"\\targetdir\\%s\"\n", pTmpFileName, pTmpFileName );
				char *tmp = ( char * )_alloca( strlen( pTmpFileName ) + 1 );
				strcpy( tmp, pTmpFileName );
				StripFilename( tmp );
				fprintf( m_pLogFile, "perl u:\\hl2\\bin\\makedirhier.pl \"\\targetdir\\%s\"\n", tmp ); // STEAM OK
#endif
				fprintf( m_pLogFile, "%s", buf ); // STEAM OK
			}

			if( m_bOutputDebugString )
			{
#ifdef _WIN32
				OutputDebugString( "fs_debug: " );
				OutputDebugString( pFileName );
				OutputDebugString( "\n" );
#elif _LINUX
				fprintf(stderr, "fs_debug: %s\n",pFileName);
#endif
			}


			fh = new CFileHandle;

			fh->m_pFile = fp;
			fh->m_bPack = false;
			struct	_stat buf;
			int sr = FS_stat( pTmpFileName, &buf );
			if ( sr == -1 )
			{
				Warning( FILESYSTEM_WARNING, "_stat on file %s which appeared to exist failed!!!\n",
					pTmpFileName );
			}
			fh->m_nFileTime = buf.st_mtime;
			fh->m_nLength = buf.st_size;
			fh->m_nStartOffset = 0;

			if ( ppszResolvedFilename )
				*ppszResolvedFilename = FileSystem_CopyString( pTmpFileName );
			return ( FileHandle_t )fh;
		}
	}

	return (FileHandle_t)NULL;
}


//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
FileHandle_t CBaseFileSystem::OpenForRead( const char *pFileName, const char *pOptions, const char *pathID, char **ppszResolvedFilename, unsigned flags )
{
	if ( FS_IsAbsolutePath( pFileName ) && !m_pAllowFromDiskList )
		return FindFile( NULL, pFileName, pOptions, ppszResolvedFilename );

	CUtlSymbol lookup;
	if (pathID)
	{
		lookup = g_PathIDTable.AddString( pathID );
	}

	// Opening for READ needs to search search paths
	int i;
	for( i = 0; i < m_SearchPaths.Count(); i++ )
	{
		if ( ( flags & FSOPEN_NEVERINPACK ) && m_SearchPaths[i].m_bIsPackFile )
			continue;
		if ( m_pAllowFromDiskList && !m_SearchPaths[i].m_bIsPackFile && !m_pAllowFromDiskList->IsFileInList( pFileName ) )
			continue;
		if ( FilterByPathID( &m_SearchPaths[i], lookup ) )
			continue;

		FileHandle_t filehandle = FindFile( &m_SearchPaths[ i ], pFileName, pOptions, ppszResolvedFilename );
		if ( filehandle == 0 )
			continue;

		return filehandle;
	}

	return ( FileHandle_t )0;
}


//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
FileHandle_t CBaseFileSystem::OpenForWrite( const char *pFileName, const char *pOptions, const char *pathID, char **ppszResolvedFilename )
{
	// Opening for write or append uses the write path
	// Unless an absolute path is specified...
	const char *pTmpFileName;
	char fullPath[MAX_PATH];
	if ( strstr( pFileName, ":" ) || pFileName[0] == '/' || pFileName[0] == '\\' )
	{
		pTmpFileName = pFileName;
	}
	else
	{
		if ( !ComputeFullWritePath( fullPath, sizeof(fullPath), pFileName, pathID ) )
			return (FileHandle_t)0;
		pTmpFileName = fullPath;
	}

	FILE *fp = Trace_FOpen( pTmpFileName, pOptions );
	if( !fp )
		return ( FileHandle_t )0;

	CFileHandle *fh = new CFileHandle;

	struct	_stat buf;
	int sr = FS_stat( pTmpFileName, &buf );
	if ( sr == -1 )
	{
		Warning( FILESYSTEM_WARNING, "_stat on file %s which appeared to exist failed!!!\n",
			pTmpFileName );
	}
	fh->m_nFileTime = buf.st_mtime;
	fh->m_nLength = buf.st_size;
	fh->m_nStartOffset = 0;

	fh->m_bPack = false;
	fh->m_pFile = fp;

	if ( ppszResolvedFilename )
		*ppszResolvedFilename = FileSystem_CopyString( pTmpFileName );
	return ( FileHandle_t )fh;
}


// This looks for UNC-type filename specifiers, which should be used instead of 
// passing in path ID. So if it finds //mod/cfg/config.cfg, it translates
// pFilename to "cfg/config.cfg" and pPathID to "mod" (mod is placed in tempPathID).
void CBaseFileSystem::ParsePathID( const char* &pFilename, const char* &pPathID, char tempPathID[MAX_PATH] )
{
	if ( pFilename[0] == 0 )
	{
		return;
	}
	else if ( PATHSEPARATOR( pFilename[0] ) && PATHSEPARATOR( pFilename[1] ) )
	{
		// They're specifying two path IDs. Ignore the one in the filename.
		if ( pPathID )
		{
			Assert( false );
			Warning( FILESYSTEM_WARNING, "FS:  Specified two path IDs (%s, %s).\n", pFilename, pPathID );
			return;
		}

		// Parse out the path ID.
		const char *pIn = &pFilename[2];
		char *pOut = tempPathID;
		while ( *pIn && !PATHSEPARATOR( *pIn ) && (pOut - tempPathID) < (MAX_PATH-1) )
		{
			*pOut++ = *pIn++;
		}

		*pOut = 0;

		if ( tempPathID[0] == '*' )
		{
			// * means NULL.
			pPathID = NULL;
		}
		else
		{
			pPathID = tempPathID;
		}

		// Move pFilename up past the part with the path ID.
		if ( *pIn == 0 )
			pFilename = pIn;
		else
			pFilename = pIn + 1;
	}
}


//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
FileHandle_t CBaseFileSystem::Open( const char *pFileName, const char *pOptions, const char *pathID )
{
	return OpenEx( pFileName, pOptions, 0, pathID );
}

FileHandle_t CBaseFileSystem::OpenEx( const char *pFileName, const char *pOptions, unsigned flags, const char *pathID, char **ppszResolvedFilename )
{
	AUTO_LOCK( m_SearchPathsMutex );
	char *pResolvedFilename = NULL;
	if ( !ppszResolvedFilename && m_LogFuncs.Count() )
		ppszResolvedFilename = &pResolvedFilename;
	if ( ppszResolvedFilename )
		*ppszResolvedFilename = NULL;

	VPROF_BUDGET( "CBaseFileSystem::Open", VPROF_BUDGETGROUP_OTHER_FILESYSTEM );

	// Allow for UNC-type syntax to specify the path ID.
	char tempPathID[MAX_PATH];
	ParsePathID( pFileName, pathID, tempPathID );
	
	// Try each of the search paths in succession
	// FIXME: call createdirhierarchy upon opening for write.
	FileHandle_t file;
	if ( strstr( pOptions, "r" ) && !strstr( pOptions, "+" ) )
		file = OpenForRead( pFileName, pOptions, pathID, ppszResolvedFilename, flags );
	else
		file = OpenForWrite( pFileName, pOptions, pathID, ppszResolvedFilename );

	if ( file && ( flags & FSOPEN_UNBUFFERED ) )
		SetBufferSize( file, 0 );
	if ( file )
	{
		if ( pOptions[0] == 'r' && ( ( flags & FSOPEN_FORCE_TRACK_CRC ) ||
			( m_bWhitelistFileTracking && ( !m_pWantCRCList || m_pWantCRCList->IsFileInList( pFileName ) ) ) ) )
			CacheFileCRC( pathID, pFileName, file );
		for ( int i = 0; i < m_LogFuncs.Count(); ++i )
			m_LogFuncs[i]( ppszResolvedFilename && *ppszResolvedFilename ? *ppszResolvedFilename : pFileName, pOptions );
	}
	if ( pResolvedFilename )
		Plat_Free( pResolvedFilename );
	return file;
}


//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CBaseFileSystem::Close( FileHandle_t file )
{
	AUTO_LOCK( m_SearchPathsMutex );
	VPROF_BUDGET( "CBaseFileSystem::Close", VPROF_BUDGETGROUP_OTHER_FILESYSTEM );
	CFileHandle *fh = ( CFileHandle *)file;
	if ( !fh )
	{
		Warning( FILESYSTEM_WARNING, "FS:  Tried to Close NULL file handle!\n" );
		return;
	}
	
	if ( !fh->m_pFile )
	{
		Warning( FILESYSTEM_WARNING, "FS:  Tried to Close NULL file pointer inside valid file handle!\n" );
		return;
	}

	// Don't close the underlying fp if this is a pack file file pointer
	bool isPackFilePointer = ( m_PackFileHandles.Find( fh->m_pFile ) != m_PackFileHandles.InvalidIndex() ) ? true : false;
	if ( !isPackFilePointer )
	{
		Trace_FClose( fh->m_pFile );
		fh->m_pFile = 0;
	}

	delete fh;
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CBaseFileSystem::Seek( FileHandle_t file, int pos, FileSystemSeek_t whence )
{
	VPROF_BUDGET( "CBaseFileSystem::Seek", VPROF_BUDGETGROUP_OTHER_FILESYSTEM );
	CFileHandle *fh = ( CFileHandle *)file;
	if ( !fh )
	{
		Warning( FILESYSTEM_WARNING, "Tried to Seek NULL file handle!\n" );
		return;
	}
	
	if ( !fh->m_pFile )
	{
		Warning( FILESYSTEM_WARNING, "FS:  Tried to Seek NULL file pointer inside valid file handle!\n" );
		return;
	}

	int seekType;
	if (whence == FILESYSTEM_SEEK_HEAD)
		seekType = SEEK_SET;
	else if (whence == FILESYSTEM_SEEK_CURRENT)
		seekType = SEEK_CUR;
	else
		seekType = SEEK_END;

	// Archive handles keep their own relative cursor, like SE2007's CPackFileHandle.
	if ( fh->m_bPack )
	{
		long long position = pos;
		if ( whence == FILESYSTEM_SEEK_CURRENT )
			position += fh->m_nPosition;
		else if ( whence == FILESYSTEM_SEEK_TAIL )
			position += fh->m_nLength;
		if ( position < 0 ) position = 0;
		if ( position > fh->m_nLength ) position = fh->m_nLength;
		fh->m_nPosition = (int)position;
	}
	else
	{
		FS_fseek( fh->m_pFile, pos, seekType );
	}
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : file - 
// Output : unsigned int
//-----------------------------------------------------------------------------
unsigned int CBaseFileSystem::Tell( FileHandle_t file )
{
	VPROF_BUDGET( "CBaseFileSystem::Tell", VPROF_BUDGETGROUP_OTHER_FILESYSTEM );
	CFileHandle *fh = ( CFileHandle *)file;
	if ( !fh )
	{
		Warning( FILESYSTEM_WARNING, "FS:  Tried to Tell NULL file handle!\n" );
		return 0;
	}

	if ( !fh->m_pFile )
	{
		Warning( FILESYSTEM_WARNING, "FS:  Tried to Tell NULL file pointer inside valid file handle!\n" );
		return 0;
	}

	return fh->m_bPack ? fh->m_nPosition : FS_ftell( fh->m_pFile );
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : file - 
// Output : unsigned int
//-----------------------------------------------------------------------------
unsigned int CBaseFileSystem::Size( FileHandle_t file )
{
	VPROF_BUDGET( "CBaseFileSystem::Size", VPROF_BUDGETGROUP_OTHER_FILESYSTEM );
	CFileHandle *fh = ( CFileHandle *)file;
	if ( !fh )
	{
		Warning( FILESYSTEM_WARNING, "FS:  Tried to Size NULL file handle!\n" );
		return 0;
	}

	if ( !fh->m_pFile )
	{
		Warning( FILESYSTEM_WARNING, "FS:  Tried to Size NULL file pointer inside valid file handle!\n" );
		return 0;
	}

	return fh->m_nLength;
}



//-----------------------------------------------------------------------------
// Purpose: 
// Input  : file - 
// Output : unsigned int
//-----------------------------------------------------------------------------
unsigned int CBaseFileSystem::Size( const char* pFileName, const char *pPathID )
{
	AUTO_LOCK( m_SearchPathsMutex );
	VPROF_BUDGET( "CBaseFileSystem::Size", VPROF_BUDGETGROUP_OTHER_FILESYSTEM );
	// handle the case where no name passed...
	if ( !strcmp(pFileName,"") )
	{
		Warning( FILESYSTEM_WARNING, "FS:  Tried to Size NULL filename!\n" );
		return 0;
	}

	// Allow for UNC-type syntax to specify the path ID.
	char tempPathID[MAX_PATH];
	ParsePathID( pFileName, pPathID, tempPathID );

	// Handle adding in searth paths
	int i;
	int iSize = 0;
	CUtlSymbol id = g_PathIDTable.AddString( pPathID );
	for( i = 0; i < m_SearchPaths.Count(); i++ )
	{
		if ( FilterByPathID( &m_SearchPaths[i], id ) )
			continue;

		iSize = FastFindFile( &m_SearchPaths[ i ], pFileName );
		if ( iSize > 0 )
		{
			break;
		}
	}
	return iSize;
}

int CBaseFileSystem::FastFindFile( const CSearchPath *path, const char *pFileName )
{
	struct	_stat buf;

	if ( path->m_bIsPackFile )
	{
		// Search the tree for the filename
		CPackFileEntry search;
		char *temp = (char *)_alloca( strlen( pFileName ) + 1 );
		strcpy( temp, pFileName );
		FixSlashes( temp );
		strlwr( temp );

		search.m_Name = g_PathIDTable.AddString( temp );

		int searchresult = path->m_PackFiles.Find( search );

		if ( searchresult != path->m_PackFiles.InvalidIndex() )
		{
			CPackFileEntry result = path->m_PackFiles[ searchresult ];
			return (result.m_nLength);
		}
	}
	else
	{
		// Is it an absolute path?
		char *pTmpFileName; 
		if ( strchr( pFileName, ':' ) )
		{
			pTmpFileName = ( char * )_alloca( strlen( pFileName ) + 1 );
			strcpy( pTmpFileName, pFileName );
		}
		else
		{
			pTmpFileName = ( char * )_alloca( strlen( path->GetPathString() ) + strlen( pFileName ) + 1 );
			strcpy( pTmpFileName, path->GetPathString() );
			strcat( pTmpFileName, pFileName );
			FixSlashes( pTmpFileName );
		}

		if( _stat( pTmpFileName, &buf ) != -1 )
		{
			return buf.st_size;
		}
	}

	return ( -1 );
}


//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
bool CBaseFileSystem::EndOfFile( FileHandle_t file )
{
	CFileHandle *fh = ( CFileHandle *)file;
	if ( !fh )
	{
		Warning( FILESYSTEM_WARNING, "FS:  Tried to EndOfFile NULL file handle!\n" );
		return true;
	}

	if ( !fh->m_pFile )
	{
		Warning( FILESYSTEM_WARNING, "FS:  Tried to EndOfFile NULL file pointer inside valid file handle!\n" );
		return true;
	}

	if ( fh->m_bPack )
	{
		if ( fh->m_nPosition >= fh->m_nLength )
		{
			return true;
		}
		return false;
	}
	return !!FS_feof( fh->m_pFile );
}

void CBaseFileSystem::SetBufferSize( FileHandle_t file, unsigned nBytes )
{
	if ( file && !((CFileHandle *)file)->m_bPack )
		SetVBuf( file, NULL, nBytes ? _IOFBF : _IONBF, nBytes );
}

bool CBaseFileSystem::GetOptimalIOConstraints( FileHandle_t hFile, unsigned *pOffsetAlign, unsigned *pSizeAlign, unsigned *pBufferAlign )
{
	if ( pOffsetAlign )
		*pOffsetAlign = 1;
	if ( pSizeAlign )
		*pSizeAlign = 1;
	if ( pBufferAlign )
		*pBufferAlign = 1;
	return false;
}

void *CBaseFileSystem::AllocOptimalReadBuffer( FileHandle_t hFile, unsigned nSize, unsigned nOffset )
{
	if ( !nSize && hFile )
	{
		unsigned nFileSize = Size( hFile );
		nSize = nOffset < nFileSize ? nFileSize - nOffset : 0;
	}
	return Plat_Alloc( nSize );
}

void CBaseFileSystem::FreeOptimalReadBuffer( void *p )
{
	Plat_Free( p );
}

static CThreadLocal<char *> g_pszReadFilename;

bool CBaseFileSystem::ReadToBuffer( FileHandle_t fp, CUtlBuffer &buf, int nMaxBytes, FSAllocFunc_t pfnAlloc )
{
	unsigned iStartPos = Tell( fp );
	unsigned nFileSize = Size( fp );
	if ( iStartPos > nFileSize || nFileSize > INT_MAX || nMaxBytes < 0 || buf.TellPut() < 0 )
		return false;

	unsigned nBytesToRead = nFileSize - iStartPos;
	if ( nMaxBytes && nBytesToRead > (unsigned)nMaxBytes )
		nBytesToRead = nMaxBytes;
	if ( !nBytesToRead )
		return true;
	if ( nBytesToRead + buf.IsText() > (unsigned)( INT_MAX - buf.TellPut() ) )
		return false;

	int nBytesDestBuffer = nBytesToRead + buf.IsText();
	if ( !pfnAlloc )
	{
		buf.EnsureCapacity( nBytesDestBuffer + buf.TellPut() );
		if ( buf.Size() - buf.TellPut() < nBytesDestBuffer )
			return false;
	}
	else
	{
		void *pMemory = (*pfnAlloc)( g_pszReadFilename.Get(), nBytesDestBuffer );
		if ( !pMemory )
			return false;
		buf.SetExternalBuffer( pMemory, nBytesDestBuffer, buf.IsText() );
	}

	int nBytesRead = ReadEx( buf.PeekPut(), nBytesDestBuffer, nBytesToRead, fp );
	buf.SeekPut( CUtlBuffer::SEEK_CURRENT, nBytesRead );
	if ( buf.IsText() )
		*(char *)buf.PeekPut() = 0;
	return (nBytesRead != 0);
}

bool CBaseFileSystem::ReadFile( const char *pFileName, const char *pPath, CUtlBuffer &buf, int nMaxBytes, int nStartingByte, FSAllocFunc_t pfnAlloc )
{
	bool bBinary = !buf.IsText();

	FileHandle_t fp = OpenEx( pFileName, ( bBinary ) ? "rb" : "rt", FSOPEN_UNBUFFERED, pPath );
	if ( !fp )
		return false;

	if ( nStartingByte < 0 || (unsigned)nStartingByte > Size( fp ) )
	{
		Close( fp );
		return false;
	}
	if ( nStartingByte != 0 )
	{
		Seek( fp, nStartingByte, FILESYSTEM_SEEK_HEAD );
	}

	if ( pfnAlloc )
	{
		g_pszReadFilename.Set( (char *)pFileName );
	}

	bool bSuccess = ReadToBuffer( fp, buf, nMaxBytes, pfnAlloc );

	if ( pfnAlloc )
		g_pszReadFilename.Set( NULL );
	Close( fp );

	return bSuccess;
}

bool CBaseFileSystem::WriteFile( const char *pFileName, const char *pPath, CUtlBuffer &buf )
{
	const char *pWriteFlags = "wb";
	if ( buf.IsText() )
	{
		pWriteFlags = "wt";
	}

	FileHandle_t fp = Open( pFileName, pWriteFlags, pPath );
	if ( !fp )
		return false;

	int nBytesWritten = Write( buf.Base(), buf.TellPut(), fp );

	Close( fp );
	return (nBytesWritten == buf.TellPut());
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
int CBaseFileSystem::Read( void *pOutput, int size, FileHandle_t file )
{
	return ReadEx( pOutput, size, size, file );
}

int CBaseFileSystem::ReadEx( void *pOutput, int sizeDest, int size, FileHandle_t file )
{
	if ( !pOutput || size > sizeDest )
		return 0;

	VPROF_BUDGET( "CBaseFileSystem::Read", VPROF_BUDGETGROUP_OTHER_FILESYSTEM );
	CFileHandle *fh = ( CFileHandle *)file;
	if ( !fh )
	{
		Warning( FILESYSTEM_WARNING, "FS:  Tried to Read NULL file handle!\n" );
		return 0;
	}

	if ( !fh->m_pFile )
	{
		Warning( FILESYSTEM_WARNING, "FS:  Tried to Read NULL file pointer inside valid file handle!\n" );
		return 0;
	}

	if ( size <= 0 )
		return 0;

	size_t nBytesRead;
	if ( fh->m_bPack )
	{
		int remaining = fh->m_nLength - fh->m_nPosition;
		if ( size > remaining ) size = remaining;
		if ( size <= 0 ) return 0;
#ifdef _WIN32
		_lock_file( fh->m_pFile );
#else
		flockfile( fh->m_pFile );
#endif
		FS_fseek( fh->m_pFile, fh->m_nStartOffset + fh->m_nPosition, SEEK_SET );
		nBytesRead = FS_fread( pOutput, 1, size, fh->m_pFile );
#ifdef _WIN32
		_unlock_file( fh->m_pFile );
#else
		funlockfile( fh->m_pFile );
#endif
		fh->m_nPosition += (int)nBytesRead;
	}
	else
	{
		nBytesRead = FS_fread( pOutput, 1, size, fh->m_pFile );
	}
	AUTO_LOCK( m_OpenedFilesMutex );
	m_Stats.nBytesRead += nBytesRead;
	m_Stats.nReads++;

	Trace_FRead(nBytesRead,fh->m_pFile);
	if ( nBytesRead < (size_t)size && m_DirtyDiskReportFunc && FS_ferror( fh->m_pFile ) )
		m_DirtyDiskReportFunc();
	return nBytesRead;
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
int CBaseFileSystem::Write( void const* pInput, int size, FileHandle_t file )
{
	VPROF_BUDGET( "CBaseFileSystem::Write", VPROF_BUDGETGROUP_OTHER_FILESYSTEM );
	CFileHandle *fh = ( CFileHandle *)file;
	if ( !fh )
	{
		Warning( FILESYSTEM_WARNING, "FS:  Tried to Write NULL file handle!\n" );
		return 0;
	}

	if ( !fh->m_pFile )
	{
		Warning( FILESYSTEM_WARNING, "FS:  Tried to Write NULL file pointer inside valid file handle!\n" );
		return 0;
	}

	size_t nBytesWritten = FS_fwrite( (void *)pInput, 1, size, fh->m_pFile  );
	AUTO_LOCK( m_OpenedFilesMutex );
	m_Stats.nWrites++;
	m_Stats.nBytesWritten += nBytesWritten;

	Trace_FWrite(nBytesWritten,fh->m_pFile);


	return nBytesWritten;
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
int CBaseFileSystem::FPrintf( FileHandle_t file, char *pFormat, ... )
{
	VPROF_BUDGET( "CBaseFileSystem::FPrintf", VPROF_BUDGETGROUP_OTHER_FILESYSTEM );
	CFileHandle *fh = ( CFileHandle *)file;
	if ( !fh )
	{
		Warning( FILESYSTEM_WARNING, "FS:  Tried to FPrintf NULL file handle!\n" );
		return 0;
	}

	if ( !fh->m_pFile )
	{
		Warning( FILESYSTEM_WARNING, "FS:  Tried to FPrintf NULL file pointer inside valid file handle!\n" );
		return 0;
	}

	va_list args;
	va_start( args, pFormat );
	int len = FS_vfprintf( fh->m_pFile , pFormat, args );
	va_end( args );
	return len;
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
bool CBaseFileSystem::IsOk( FileHandle_t file )
{
	CFileHandle *fh = ( CFileHandle *)file;
	if ( !fh )
	{
		Warning( FILESYSTEM_WARNING, "FS:  Tried to IsOk NULL file handle!\n" );
		return false;
	}

	if ( !fh->m_pFile )
	{
		Warning( FILESYSTEM_WARNING, "FS:  Tried to IsOk NULL file pointer inside valid file handle!\n" );
		return false;
	}

	return FS_ferror(fh->m_pFile ) == 0;
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CBaseFileSystem::Flush( FileHandle_t file )
{
	VPROF_BUDGET( "CBaseFileSystem::Flush", VPROF_BUDGETGROUP_OTHER_FILESYSTEM );
	CFileHandle *fh = ( CFileHandle *)file;
	if ( !fh )
	{
		Warning( FILESYSTEM_WARNING, "FS:  Tried to Flush NULL file handle!\n" );
		return;
	}

	if ( !fh->m_pFile )
	{
		Warning( FILESYSTEM_WARNING, "FS:  Tried to Flush NULL file pointer inside valid file handle!\n" );
		return;
	}

	FS_fflush(fh->m_pFile );
}

bool CBaseFileSystem::Precache( const char *pFileName, const char *pPathID)
{
	// Really simple, just open, the file, read it all in and close it. 
	// We probably want to use file mapping to do this eventually.
	FileHandle_t f = Open(pFileName,"rb", pPathID );
	if( !f )
		return false;


	char buffer[16384];
	while( sizeof(buffer) == Read(buffer,sizeof(buffer),f) )
		;

	Close(f);

	return true;
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
char *CBaseFileSystem::ReadLine( char *pOutput, int maxChars, FileHandle_t file )
{
	VPROF_BUDGET( "CBaseFileSystem::ReadLine", VPROF_BUDGETGROUP_OTHER_FILESYSTEM );
	CFileHandle *fh = ( CFileHandle *)file;
	if ( !fh )
	{
		Warning( FILESYSTEM_WARNING, "FS:  Tried to ReadLine NULL file handle!\n" );
		return "";
	}

	if ( !fh->m_pFile )
	{
		Warning( FILESYSTEM_WARNING, "FS:  Tried to ReadLine NULL file pointer inside valid file handle!\n" );
		return "";
	}

	AUTO_LOCK( m_OpenedFilesMutex );
	m_Stats.nReads++;

	char *s;
	if ( fh->m_bPack )
	{
		int remaining = fh->m_nLength - fh->m_nPosition;
		if ( remaining <= 0 || maxChars <= 1 ) return NULL;
		if ( maxChars - 1 > remaining ) maxChars = remaining + 1;
#ifdef _WIN32
		_lock_file( fh->m_pFile );
#else
		flockfile( fh->m_pFile );
#endif
		FS_fseek( fh->m_pFile, fh->m_nStartOffset + fh->m_nPosition, SEEK_SET );
		s = FS_fgets( pOutput, maxChars, fh->m_pFile );
		if ( s ) fh->m_nPosition = (int)FS_ftell( fh->m_pFile ) - fh->m_nStartOffset;
#ifdef _WIN32
		_unlock_file( fh->m_pFile );
#else
		funlockfile( fh->m_pFile );
#endif
	}
	else
	{
		s = FS_fgets( pOutput, maxChars, fh->m_pFile );
	}

	if( s )
	{
		m_Stats.nBytesRead += strlen(s);
	}
	return s;
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : *pFileName - 
// Output : long
//-----------------------------------------------------------------------------
long CBaseFileSystem::GetFileTime( const char *pFileName, const char *pPathID )
{
	AUTO_LOCK( m_SearchPathsMutex );
	// Allow for UNC-type syntax to specify the path ID.
	char tempPathID[MAX_PATH];
	ParsePathID( pFileName, pPathID, tempPathID );


	CUtlSymbol id = g_PathIDTable.AddString( pPathID );

	VPROF_BUDGET( "CBaseFileSystem::GetFileTime", VPROF_BUDGETGROUP_OTHER_FILESYSTEM );
	int i;
	for( i = 0; i < m_SearchPaths.Count(); i++ )
	{
		if ( FilterByPathID( &m_SearchPaths[i], id ) )
			continue;

		FileHandle_t filehandle = FindFile( &m_SearchPaths[ i ], pFileName, "rb" );
		if ( filehandle == 0 )
			continue;

		CFileHandle *fh = (CFileHandle *)filehandle;
		if ( !fh )
			continue;

		long time = fh->m_nFileTime;
		
		// This function should really return a status. As it is, the callers 
		// assume it couldn't find the file if it returns 0. So return 1 instead of
		// 0 here...
		if( time == 0 )
			time = 1;
		
		Close( filehandle );

		return time;
	}
	return 0L;
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : *pString - 
//			maxCharsIncludingTerminator - 
//			fileTime - 
//-----------------------------------------------------------------------------
void CBaseFileSystem::FileTimeToString( char *pString, int maxCharsIncludingTerminator, long fileTime )
{
	if (maxCharsIncludingTerminator <= 0)
		return;
	time_t timeValue = static_cast<time_t>(fileTime);
	const char* timeString = ctime(&timeValue);
	strncpy(pString, timeString ? timeString : "", maxCharsIncludingTerminator);
	pString[maxCharsIncludingTerminator - 1] = '\0';
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : *pFileName - 
// Output : Returns true on success, false on failure.
//-----------------------------------------------------------------------------
bool CBaseFileSystem::FileExists( const char *pFileName, const char *pPathID )
{
	AUTO_LOCK( m_SearchPathsMutex );
	// Allow for UNC-type syntax to specify the path ID.
	char tempPathID[MAX_PATH];
	ParsePathID( pFileName, pPathID, tempPathID );


	VPROF_BUDGET( "CBaseFileSystem::FileExists", VPROF_BUDGETGROUP_OTHER_FILESYSTEM );
	CUtlSymbol lookup;
	if (pPathID)
	{
		lookup = g_PathIDTable.AddString( pPathID );
	}

	int i;
	for( i = 0; i < m_SearchPaths.Count(); i++ )
	{
		if ( FilterByPathID( &m_SearchPaths[i], lookup ) )
			continue;

		FileHandle_t filehandle = FindFile( &m_SearchPaths[ i ], pFileName, "rb" );
		if ( filehandle == 0 )
			continue;

		Close( filehandle );

		return true;
	}
	return false;
}

// Matches the PC path classification used by SE2007's V_IsAbsolutePath.
bool CBaseFileSystem::IsFileWritable( char const *pFileName, char const *pPathID /*=0*/ )
{
	AUTO_LOCK( m_SearchPathsMutex );
	// Allow for UNC-type syntax to specify the path ID.
	char tempPathID[MAX_PATH];
	ParsePathID( pFileName, pPathID, tempPathID );


	CUtlSymbol id = g_PathIDTable.AddString( pPathID );

	struct	_stat buf;
    if ( FS_IsAbsolutePath( pFileName ) )
        return FS_stat( pFileName, &buf ) != -1 && ( buf.st_mode & _S_IWRITE ) != 0;

	int i;
	for( i = 0; i < m_SearchPaths.Size(); i++ )
	{
		// Pack files can't be directories
		CSearchPath *sp = &m_SearchPaths[ i ];
		if ( sp->m_bIsPackFile )
			continue;
		if ( FilterByPathID( &m_SearchPaths[i], id ) )
			continue;

		char *pTmpFileName;
		pTmpFileName = ( char * )_alloca( strlen( m_SearchPaths[i].GetPathString() ) + strlen( pFileName ) + 1 );
		strcpy( pTmpFileName, m_SearchPaths[i].GetPathString() );
		strcat( pTmpFileName, pFileName );
		FixSlashes( pTmpFileName );
		if( FS_stat( pTmpFileName, &buf ) != -1 )
		{
#ifdef WIN32
			if( buf.st_mode & _S_IWRITE )
#elif LINUX
			if( buf.st_mode & S_IWRITE )
#else
			if( buf.st_mode & S_IWRITE )
#endif
			{
				return true;
			}
		}
	}
	return false;
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : *pFileName - 
// Output : Returns true on success, false on failure.
//-----------------------------------------------------------------------------
bool CBaseFileSystem::IsDirectory( const char *pFileName, const char *pathID )
{
	AUTO_LOCK( m_SearchPathsMutex );
	// Allow for UNC-type syntax to specify the path ID.
	char tempPathID[MAX_PATH];
	ParsePathID( pFileName, pathID, tempPathID );


	CUtlSymbol id = g_PathIDTable.AddString( pathID );

	struct	_stat buf;
    // stat on Windows does not accept a trailing separator on ordinary directories.
    size_t pathLen = strlen( pFileName );
    char *trimmed = (char *)_alloca( pathLen + 1 );
    memcpy( trimmed, pFileName, pathLen + 1 );
    while ( pathLen > 1 && ( trimmed[pathLen - 1] == '/' || trimmed[pathLen - 1] == '\\' ) &&
            !( pathLen == 3 && trimmed[1] == ':' ) )
        trimmed[--pathLen] = 0;
    pFileName = trimmed;
    if ( FS_IsAbsolutePath( pFileName ) )
        return FS_stat( pFileName, &buf ) != -1 && ( buf.st_mode & _S_IFDIR ) != 0;

	int i;
	for( i = 0; i < m_SearchPaths.Count(); i++ )
	{
		// Pack files can't be directories
		CSearchPath *sp = &m_SearchPaths[ i ];
		if ( sp->m_bIsPackFile )
			continue;
		if ( FilterByPathID( &m_SearchPaths[i], id ) )
			continue;

		char *pTmpFileName;
		pTmpFileName = ( char * )_alloca( strlen( m_SearchPaths[i].GetPathString() ) + strlen( pFileName ) + 1 );
		strcpy( pTmpFileName, m_SearchPaths[i].GetPathString() );
		strcat( pTmpFileName, pFileName );
		FixSlashes( pTmpFileName );
		if( FS_stat( pTmpFileName, &buf ) != -1 )
		{
			if( buf.st_mode & _S_IFDIR )
			{
				return true;
			}
		}
	}
	return false;
}


//-----------------------------------------------------------------------------
// Purpose: 
// Input  : *path - 
//-----------------------------------------------------------------------------
void CBaseFileSystem::CreateDirHierarchy( const char *pRelativePath, const char *pathID )
{
	AUTO_LOCK( m_SearchPathsMutex );
	// Allow for UNC-type syntax to specify the path ID.
	char tempPathID[MAX_PATH];
	ParsePathID( pRelativePath, pathID, tempPathID );


	char fullPath[MAX_PATH];
	if ( !ComputeFullWritePath( fullPath, sizeof(fullPath), pRelativePath, pathID ) )
		return;
	int len = strlen( fullPath ) + 1;

	char *s;
	char *end;
	
	end = fullPath + len;
	s = fullPath;

	while( s < end )
    {
		if( *s == CORRECT_PATH_SEPARATOR )
        {
			*s = '\0';
#ifdef _WIN32
			_mkdir( fullPath );
#elif _LINUX
			mkdir( fullPath, S_IRWXU |  S_IRGRP |  S_IROTH );// owner has rwx, rest have r
#endif
			*s = CORRECT_PATH_SEPARATOR;
        }
		s++;
    }
#ifdef _WIN32
	_mkdir( fullPath );
#elif _LINUX
	mkdir( fullPath, S_IRWXU |  S_IRGRP |  S_IROTH );
#endif

}


//-----------------------------------------------------------------------------
// Purpose: 
// Input  : *pWildCard - 
//			*pHandle - 
// Output : const char
//-----------------------------------------------------------------------------
const char *CBaseFileSystem::FindFirst( const char *pWildCard, FileFindHandle_t *pHandle )
{
	return FindFirstEx( pWildCard, NULL, pHandle );
}

const char *CBaseFileSystem::FindFirstEx( const char *pWildCard, const char *pPathID, FileFindHandle_t *pHandle )
{
	AUTO_LOCK( m_SearchPathsMutex );
	VPROF_BUDGET( "CBaseFileSystem::FindFirst", VPROF_BUDGETGROUP_OTHER_FILESYSTEM );
 	Assert(pWildCard);
 	Assert(pHandle);

	// Indices remain stable when other active searches are closed.
	FileFindHandle_t hTmpHandle = m_FindData.AddToTail();
	FindData_t *pFindData = &m_FindData[hTmpHandle];
	Assert(pFindData);
	pFindData->findHandle = INVALID_HANDLE_VALUE;
	
	char tempPathID[MAX_PATH];
	ParsePathID( pWildCard, pPathID, tempPathID );
	pFindData->pathID = g_PathIDTable.AddString( pPathID );
	pFindData->wildCardString.AddMultipleToTail( strlen( pWildCard ) + 1 );
	strcpy( pFindData->wildCardString.Base(), pWildCard );
	FixSlashes( pFindData->wildCardString.Base() );
	
	for(	pFindData->currentSearchPathID = 0; 
			pFindData->currentSearchPathID < m_SearchPaths.Count(); 
			pFindData->currentSearchPathID++ )
	{
		// FIXME:  Should findfirst/next work with pak files?
		if ( m_SearchPaths[pFindData->currentSearchPathID].m_bIsPackFile || FilterByPathID( &m_SearchPaths[pFindData->currentSearchPathID], pFindData->pathID ) )
			continue;

		char *pTmpFileName;
		int size;
		size = strlen( m_SearchPaths[pFindData->currentSearchPathID].GetPathString() ) + pFindData->wildCardString.Count();
		pTmpFileName = ( char * )_alloca( size + 1 ); // don't need two NULL terminators.
		strcpy( pTmpFileName, m_SearchPaths[pFindData->currentSearchPathID].GetPathString() );
		strcat( pTmpFileName, pFindData->wildCardString.Base() );
		FixSlashes( pTmpFileName );
		
		pFindData->findHandle = FS_FindFirstFile( pTmpFileName, &pFindData->findData );
		
		if( pFindData->findHandle != INVALID_HANDLE_VALUE )
		{
			pFindData->visitedFiles.Insert( pFindData->findData.cFileName, 0 );
			*pHandle = hTmpHandle;
			return pFindData->findData.cFileName;
		}
	}
	
	// Handle failure here
	pFindData = 0;
	m_FindData.Remove(hTmpHandle);
	*pHandle = -1;

	return NULL;
}

// Get the next file, trucking through the path. . don't check for duplicates.
bool CBaseFileSystem::FindNextFileHelper( FindData_t *pFindData )
{
	AUTO_LOCK( m_SearchPathsMutex );
	// PAK files???

	// Try the same search path that we were already searching on.
	if( FS_FindNextFile( pFindData->findHandle, &pFindData->findData ) )
	{
		return true;
	}
	pFindData->currentSearchPathID++;

	if ( pFindData->findHandle != INVALID_HANDLE_VALUE )
	{
		FS_FindClose( pFindData->findHandle );
	}
	pFindData->findHandle = INVALID_HANDLE_VALUE;

	while( pFindData->currentSearchPathID < m_SearchPaths.Count() ) 
	{
		// FIXME: Should this work with PAK files?
		if ( m_SearchPaths[pFindData->currentSearchPathID].m_bIsPackFile || FilterByPathID( &m_SearchPaths[pFindData->currentSearchPathID], pFindData->pathID ) )
		{
			pFindData->currentSearchPathID++;
			continue;
		}

		char *pTmpFileName;
		pTmpFileName = ( char * )_alloca( strlen( m_SearchPaths[pFindData->currentSearchPathID].GetPathString() ) + 
			pFindData->wildCardString.Count() ); // don't need two NULL terminators.
		strcpy( pTmpFileName, m_SearchPaths[pFindData->currentSearchPathID].GetPathString() );
		strcat( pTmpFileName, pFindData->wildCardString.Base() );
		FixSlashes( pTmpFileName );
		
		pFindData->findHandle = FS_FindFirstFile( pTmpFileName, &pFindData->findData );
		if( pFindData->findHandle != INVALID_HANDLE_VALUE )
		{
			return true;
		}
		pFindData->currentSearchPathID++;
	}
	return false;
}	

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : handle - 
// Output : const char
//-----------------------------------------------------------------------------
const char *CBaseFileSystem::FindNext( FileFindHandle_t handle )
{
	VPROF_BUDGET( "CBaseFileSystem::FindNext", VPROF_BUDGETGROUP_OTHER_FILESYSTEM );
	if ( handle < 0 || !m_FindData.IsValidIndex( handle ) || !m_FindData.IsInList( handle ) )
		return NULL;
	FindData_t *pFindData = &m_FindData[handle];

	while( 1 )
	{
		if( FindNextFileHelper( pFindData ) )
		{
			if ( pFindData->visitedFiles.Find( pFindData->findData.cFileName ) == pFindData->visitedFiles.InvalidIndex() )
			{
				pFindData->visitedFiles.Insert( pFindData->findData.cFileName, 0 );
				return pFindData->findData.cFileName;
			}
		}
		else
		{
			return NULL;
		}
	}
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : handle - 
// Output : Returns true on success, false on failure.
//-----------------------------------------------------------------------------
bool CBaseFileSystem::FindIsDirectory( FileFindHandle_t handle )
{
	if ( handle < 0 || !m_FindData.IsValidIndex( handle ) || !m_FindData.IsInList( handle ) )
		return false;
	FindData_t *pFindData = &m_FindData[handle];
	return !!( pFindData->findData.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY );
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : handle - 
//-----------------------------------------------------------------------------
void CBaseFileSystem::FindClose( FileFindHandle_t handle )
{
	if ( handle < 0 || !m_FindData.IsValidIndex( handle ) || !m_FindData.IsInList( handle ) )
		return;

	FindData_t *pFindData = &m_FindData[handle];
	Assert(pFindData);

	if ( pFindData->findHandle != INVALID_HANDLE_VALUE)
	{
		FS_FindClose( pFindData->findHandle );
	}
	pFindData->findHandle = INVALID_HANDLE_VALUE;

	pFindData->wildCardString.Purge();
	m_FindData.Remove( handle );
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : *pFileName - 
//-----------------------------------------------------------------------------
void CBaseFileSystem::GetLocalCopy( const char *pFileName )
{
	// do nothing. . everything is local.
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : *pFileName - 
// Output : int
//-----------------------------------------------------------------------------
int CBaseFileSystem::GetLocalPathLen( const char *pFileName )
{
	AUTO_LOCK( m_SearchPathsMutex );
	char tempPathID[MAX_PATH];
	const char *pPathID = NULL;
	ParsePathID( pFileName, pPathID, tempPathID );
	CUtlSymbol lookup;
	if ( pPathID )
		lookup = g_PathIDTable.AddString( pPathID );

	struct	_stat buf;
	int i;
	for( i = 0; i < m_SearchPaths.Count(); i++ )
	{
		// FIXME: Should this work with PAK files?
		if ( m_SearchPaths[i].m_bIsPackFile || FilterByPathID( &m_SearchPaths[i], lookup ) )
			continue;

		char *pTmpFileName;
		int len = strlen( m_SearchPaths[i].GetPathString() ) + strlen( pFileName );
		pTmpFileName = ( char * )_alloca( len + 1 );
		strcpy( pTmpFileName, m_SearchPaths[i].GetPathString() );
		strcat( pTmpFileName, pFileName );
		FixSlashes( pTmpFileName );
		if( FS_stat( pTmpFileName, &buf ) != -1 )
		{
			return len;
		}
	}
	return 0;
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : *pFileName - 
//			*pLocalPath - 
// Output : const char
//-----------------------------------------------------------------------------
const char *CBaseFileSystem::GetLocalPath( const char *pFileName, char *pLocalPath )
{
	return GetLocalPath( pFileName, pLocalPath, MAX_PATH );
}

const char *CBaseFileSystem::GetLocalPath( const char *pFileName, char *pLocalPath, int localPathBufferSize )
{
	return RelativePathToFullPath( pFileName, NULL, pLocalPath, localPathBufferSize, FILTER_CULLPACK );
}

const char *CBaseFileSystem::RelativePathToFullPath( const char *pFileName, const char *pPathID, char *pLocalPath,
	int localPathBufferSize, PathTypeFilter_t pathFilter, PathTypeQuery_t *pPathType )
{
	AUTO_LOCK( m_SearchPathsMutex );
	char tempPathID[MAX_PATH];
	ParsePathID( pFileName, pPathID, tempPathID );
	CUtlSymbol id = g_PathIDTable.AddString( pPathID );
	if ( pPathType )
		*pPathType = PATH_IS_NORMAL;
	if ( !pLocalPath || localPathBufferSize <= 0 )
		return NULL;

	struct _stat st;
	if ( FS_IsAbsolutePath( pFileName ) )
	{
		if ( pathFilter == FILTER_CULLNONPACK || FS_stat( pFileName, &st ) == -1 || (int)strlen( pFileName ) >= localPathBufferSize )
			return NULL;
		memmove( pLocalPath, pFileName, strlen( pFileName ) + 1 );
		return pLocalPath;
	}

	for ( int i = 0; i < m_SearchPaths.Count(); ++i )
	{
		CSearchPath &path = m_SearchPaths[i];
		if ( FilterByPathID( &path, id ) || ( path.m_bIsPackFile ? pathFilter == FILTER_CULLPACK : pathFilter == FILTER_CULLNONPACK ) )
			continue;
		if ( path.m_bIsPackFile )
		{
			FileHandle_t file = FindFile( &path, pFileName, "rb" );
			if ( !file )
				continue;
			Close( file );
			if ( _snprintf_s( pLocalPath, localPathBufferSize, _TRUNCATE, "%s\\%s", g_PathIDTable.String( path.m_ZipName ), pFileName ) < 0 )
				return NULL;
			if ( pPathType )
				*pPathType = path.m_bIsMapPath ? PATH_IS_MAPPACKFILE : PATH_IS_PACKFILE;
		}
		else
		{
			if ( _snprintf_s( pLocalPath, localPathBufferSize, _TRUNCATE, "%s%s", path.GetPathString(), pFileName ) < 0 ||
				FS_stat( pLocalPath, &st ) == -1 )
				continue;
		}
		FixSlashes( pLocalPath );
		return pLocalPath;
	}
	return NULL;
}

int CBaseFileSystem::GetSearchPath( const char *pathID, bool bGetPackFiles, char *pPath, int nMaxLen )
{
	AUTO_LOCK( m_SearchPathsMutex );
	CUtlSymbol id = g_PathIDTable.AddString( pathID );
	int nLen = 0;
	if ( nMaxLen )
		pPath[0] = 0;
	for ( int i = 0; i < m_SearchPaths.Count(); ++i )
	{
		CSearchPath &path = m_SearchPaths[i];
		if ( FilterByPathID( &path, id ) || ( path.m_bIsPackFile && !bGetPackFiles ) )
			continue;
		const char *name = path.m_bIsPackFile ? g_PathIDTable.String( path.m_ZipName ) : path.GetPathString();
		if ( nLen < nMaxLen )
			Q_snprintf( pPath + nLen, nMaxLen - nLen, "%s%s%s", nLen ? ";" : "", name, path.m_bIsPackFile ? "\\" : "" );
		nLen += ( nLen ? 1 : 0 ) + strlen( name ) + ( path.m_bIsPackFile ? 1 : 0 );
	}
	return nLen + 1;
}

bool CBaseFileSystem::FullPathToRelativePath( const char *pFullpath, char *pRelative )
{
	return FullPathToRelativePath( pFullpath, pRelative, MAX_PATH );
}

bool CBaseFileSystem::FullPathToRelativePath( const char *pFullpath, char *pRelative, int maxlen )
{
	return FullPathToRelativePathEx( pFullpath, NULL, pRelative, maxlen );
}

bool CBaseFileSystem::FullPathToRelativePathEx( const char *pFullpath, const char *pPathId, char *pRelative, int maxlen )
{
	AUTO_LOCK( m_SearchPathsMutex );
	CUtlSymbol id = g_PathIDTable.AddString( pPathId );
	char inpath[MAX_PATH];
	if ( strlen( pFullpath ) >= sizeof( inpath ) )
		return false;
	Q_strncpy( inpath, pFullpath, sizeof( inpath ) );
	FixSlashes( inpath );
	for ( int i = 0; i < m_SearchPaths.Count(); ++i )
	{
		CSearchPath &path = m_SearchPaths[i];
		if ( path.m_bIsPackFile || FilterByPathID( &path, id ) )
			continue;
		const char *base = path.GetPathString();
		if ( !Q_strnicmp( base, inpath, strlen( base ) ) )
		{
			const char *relative = inpath + strlen( base );
			if ( (int)strlen( relative ) >= maxlen )
				return false;
			Q_strncpy( pRelative, relative, maxlen );
			return true;
		}
	}
	Q_strncpy( pRelative, inpath, maxlen );
	return false;
}

bool CBaseFileSystem::SetFileWritable( const char *pFileName, bool writable, const char *pPathID )
{
	char path[MAX_PATH];
	return RelativePathToFullPath( pFileName, pPathID, path, sizeof( path ), FILTER_CULLPACK ) &&
		_chmod( path, writable ? _S_IREAD | _S_IWRITE : _S_IREAD ) == 0;
}

long CBaseFileSystem::GetPathTime( const char *pPath, const char *pPathID )
{
	AUTO_LOCK( m_SearchPathsMutex );
	char tempPathID[MAX_PATH];
	ParsePathID( pPath, pPathID, tempPathID );
	CUtlSymbol id = g_PathIDTable.AddString( pPathID );
	long pathTime = 0;
	for ( int i = 0; i < m_SearchPaths.Count(); ++i )
	{
		CSearchPath &path = m_SearchPaths[i];
		if ( FilterByPathID( &path, id ) )
			continue;
		if ( path.m_bIsPackFile )
		{
			FileHandle_t file = FindFile( &path, pPath, "rb" );
			if ( file )
			{
				pathTime = max( pathTime, path.m_lPackFileTime );
				Close( file );
			}
			continue;
		}
		char name[MAX_PATH];
		struct _stat st;
		if ( _snprintf_s( name, sizeof( name ), _TRUNCATE, "%s%s", FS_IsAbsolutePath( pPath ) ? "" : path.GetPathString(), pPath ) >= 0 &&
			FS_stat( name, &st ) != -1 )
			pathTime = max( pathTime, st.st_mtime );
	}
	return pathTime;
}

void CBaseFileSystem::RemoveFile( char const* pRelativePath, const char *pathID )
{
	AUTO_LOCK( m_SearchPathsMutex );
	// Allow for UNC-type syntax to specify the path ID.
	char tempPathID[MAX_PATH];
	ParsePathID( pRelativePath, pathID, tempPathID );


	// Opening for write or append uses Write Path
	char fullPath[MAX_PATH];
	if ( !ComputeFullWritePath( fullPath, sizeof(fullPath), pRelativePath, pathID ) )
		return;
	int fail = unlink( fullPath );
	if (fail != 0)
	{
		Warning( FILESYSTEM_WARNING, "Unable to remove %s!\n", fullPath );
	}
}


//-----------------------------------------------------------------------------
// Renames a file
//-----------------------------------------------------------------------------
bool CBaseFileSystem::RenameFile( char const *pOldPath, char const *pNewPath, const char *pathID )
{
	AUTO_LOCK( m_SearchPathsMutex );
	Assert( pOldPath && pNewPath );

	char oldFileName[MAX_PATH];
	char newFileName[MAX_PATH];
	if ( !pOldPath || !pNewPath ||
		!ComputeFullWritePath( oldFileName, sizeof(oldFileName), pOldPath, pathID ) ||
		!ComputeFullWritePath( newFileName, sizeof(newFileName), pNewPath, pathID ) )
		return false;

	int fail = rename( oldFileName, newFileName );
	if (fail != 0)
	{
		Warning( FILESYSTEM_WARNING, "Unable to rename %s to %s!\n", oldFileName, newFileName );
	}
	return fail == 0;
}


//-----------------------------------------------------------------------------
// Purpose: 
// Input  : **ppdir - 
//-----------------------------------------------------------------------------
bool CBaseFileSystem::GetCurrentDirectory( char* pDirectory, int maxlen )
{
#ifdef _WIN32
	if ( !::GetCurrentDirectoryA( maxlen, pDirectory ) )
#elif _LINUX
	if ( !getcwd( pDirectory, maxlen ) )
#endif
		return false;

	FixSlashes(pDirectory);

	// Strip the last slash
	int len = strlen(pDirectory);
	if ( pDirectory[ len-1 ] == CORRECT_PATH_SEPARATOR )
	{
		pDirectory[ len-1 ] = 0;
	}

	return true;
}


//-----------------------------------------------------------------------------
// Purpose: 
// Input  : pfnWarning - warning function callback
//-----------------------------------------------------------------------------
void CBaseFileSystem::SetWarningFunc( void (*pfnWarning)( const char *fmt, ... ) )
{
	m_pfnWarning = pfnWarning;
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : level - 
//-----------------------------------------------------------------------------
void CBaseFileSystem::SetWarningLevel( FileWarningLevel_t level )
{
	m_fwLevel = level;
}

const FileSystemStatistics *CBaseFileSystem::GetFilesystemStatistics()
{
	return &m_Stats;
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : level - 
//			*fmt - 
//			... - 
//-----------------------------------------------------------------------------
void CBaseFileSystem::Warning( FileWarningLevel_t level, const char *fmt, ... )
{
	if ( level > m_fwLevel )
		return;

	va_list argptr; 
    char warningtext[ 4096 ];
    
    va_start( argptr, fmt );
    _vsnprintf( warningtext, sizeof( warningtext ), fmt, argptr );
    va_end( argptr );

	// Dump to stdio
	printf( warningtext );
	if ( m_pfnWarning )
	{
		(*m_pfnWarning)( warningtext );
	}
	else
	{
#ifdef _WIN32
		OutputDebugString( warningtext );
#endif
	}
}


//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
CBaseFileSystem::COpenedFile::COpenedFile( void )
{
	m_pFile = NULL;
	m_pName = NULL;
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
CBaseFileSystem::COpenedFile::~COpenedFile( void )
{
	delete[] m_pName;
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : src - 
//-----------------------------------------------------------------------------
CBaseFileSystem::COpenedFile::COpenedFile( const COpenedFile& src )
{
	m_pFile = src.m_pFile;
	if ( src.m_pName )
	{
		m_pName = new char[ strlen( src.m_pName ) + 1 ];
		strcpy( m_pName, src.m_pName );
	}
	else
	{
		m_pName = NULL;
	}
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : src - 
// Output : Returns true on success, false on failure.
//-----------------------------------------------------------------------------
bool CBaseFileSystem::COpenedFile::operator==( const CBaseFileSystem::COpenedFile& src ) const
{
	return src.m_pFile == m_pFile;
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : *name - 
//-----------------------------------------------------------------------------
void CBaseFileSystem::COpenedFile::SetName( char const *name )
{
	delete[] m_pName;
	m_pName = new char[ strlen( name ) + 1 ];
	strcpy( m_pName, name );
}

//-----------------------------------------------------------------------------
// Purpose: 
// Output : char
//-----------------------------------------------------------------------------
char const *CBaseFileSystem::COpenedFile::GetName( void )
{
	return m_pName ? m_pName : "???";
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : src1 - 
//			src2 - 
// Output : Returns true on success, false on failure.
//-----------------------------------------------------------------------------
bool CBaseFileSystem::CSearchPath::PackFileLessFunc( CPackFileEntry const& src1, CPackFileEntry const& src2 )
{
	return ( src1.m_Name < src2.m_Name );
}


const char* CBaseFileSystem::CSearchPath::GetPathString() const
{
	return g_PathIDTable.String( m_Path );
}


const char* CBaseFileSystem::CSearchPath::GetPathIDString() const
{
	return g_PathIDTable.String( m_PathID );
}


//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
CBaseFileSystem::CSearchPath::CSearchPath( void )
	: m_PackFiles( 0, 32, PackFileLessFunc )
{
	m_Path				= g_PathIDTable.AddString( "" );
	m_bIsPackFile		= false;
	m_bIsMapPath		= false;
	m_bReadOnly		= false;
	m_hPackFile		= NULL;
	m_lPackFileTime		= 0L;
	m_nNumPackFiles		= 0;
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
CBaseFileSystem::CSearchPath::~CSearchPath( void )
{
	if ( m_bIsPackFile && m_hPackFile )
	{
		// Allow closing to actually occur
		m_fs->m_PackFileHandles.FindAndRemove( m_hPackFile->m_pFile );

		m_fs->Close( (FileHandle_t)m_hPackFile );
	}
}


//-----------------------------------------------------------------------------
// Purpose: Load/unload a DLL
// Input  : *path 
//-----------------------------------------------------------------------------
CSysModule *CBaseFileSystem::LoadModule( const char *pFileName )
{
	return LoadModule( pFileName, NULL, true );
}

CSysModule *CBaseFileSystem::LoadModule( const char *pFileName, const char *pPathID, bool bValidatedDllOnly )
{
	AUTO_LOCK( m_SearchPathsMutex );
	if ( !pFileName || !*pFileName )
		return NULL;

	char tempPathID[MAX_PATH];
	if ( pFileName[0] == '/' && pFileName[1] == '/' )
		ParsePathID( pFileName, pPathID, tempPathID );
	else if ( FS_IsAbsolutePath( pFileName ) )
		return Sys_LoadModule( pFileName );

	bool bExplicitPathID = pPathID != NULL;
	if ( !pPathID )
		pPathID = "EXECUTABLE_PATH";

	CUtlSymbol lookup = g_PathIDTable.AddString( pPathID );

	// a pathID has been specified, find the first match in the path list
	int c = m_SearchPaths.Count();
	for ( int i = 0; i < c; i++ )
	{
		// pak files don't have modules
		if ( m_SearchPaths[i].m_bIsPackFile )
			continue;

		if ( FilterByPathID( &m_SearchPaths[i], lookup ) )
			continue;

		if ( _snprintf_s( tempPathID, sizeof( tempPathID ), _TRUNCATE, "%s%s", m_SearchPaths[i].GetPathString(), pFileName ) < 0 )
			continue;
		CSysModule *pModule = Sys_LoadModule( tempPathID );
		if ( pModule )
		{
			// we found the binary in one of our search paths
			return pModule;
		}
	}

	// couldn't load it from any of the search paths, let LoadLibrary try
	return bExplicitPathID ? NULL : Sys_LoadModule( pFileName );
}

void CBaseFileSystem::UnloadModule( CSysModule *pModule )
{
	Sys_UnloadModule( pModule );
}


//-----------------------------------------------------------------------------
// Fixes slashes in the directory name
//-----------------------------------------------------------------------------
static void FixSlashes( char *str )
{
	while( *str )
	{
		if( *str == INCORRECT_PATH_SEPARATOR )
		{
			*str = CORRECT_PATH_SEPARATOR;
		}
		str++;
	}
}

//-----------------------------------------------------------------------------
// Make sure that slashes are of the right kind and that there is a slash at the 
// end of the filename.
// WARNING!!: assumes that you have an extra byte allocated in the case that you need
// a slash at the end.
//-----------------------------------------------------------------------------

static void FixPath( char *str )
{
	char *lastChar = &str[strlen( str ) - 1];
	if( *lastChar != CORRECT_PATH_SEPARATOR && *lastChar != INCORRECT_PATH_SEPARATOR )
	{
		lastChar[1] = CORRECT_PATH_SEPARATOR;
		lastChar[2] = '\0';
	}
	FixSlashes( str );
}


//-----------------------------------------------------------------------------
// Purpose: 
// Input  : *path - 
// Output : static void StripFilename
//-----------------------------------------------------------------------------
static void StripFilename (char *path)
{
	int             length;

	length = strlen(path)-1;
	while (length > 0 && !PATHSEPARATOR(path[length]))
		length--;
	path[length] = 0;
}

void CBaseFileSystem::AddLoggingFunc( FileSystemLoggingFunc_t logFunc )
{
	AUTO_LOCK( m_SearchPathsMutex );
	if ( logFunc && !m_LogFuncs.HasElement( logFunc ) )
		m_LogFuncs.AddToTail( logFunc );
}

void CBaseFileSystem::RemoveLoggingFunc( FileSystemLoggingFunc_t logFunc )
{
	AUTO_LOCK( m_SearchPathsMutex );
	m_LogFuncs.FindAndRemove( logFunc );
}

FileNameHandle_t CBaseFileSystem::FileNameHandle( const char *pFileName, bool bAdd )
{
	if ( !pFileName || strlen( pFileName ) >= MAX_PATH )
		return NULL;

	char fn[MAX_PATH];
	Q_strncpy( fn, pFileName, sizeof( fn ) );
	FixSlashes( fn );
	strlwr( fn );
	char *base = strrchr( fn, '\\' );
	base = base ? base + 1 : fn;
	AUTO_LOCK( m_SearchPathsMutex );
	CUtlSymbol file = bAdd ? m_FileNames.AddString( base ) : m_FileNames.Find( base );
	*base = 0;
	CUtlSymbol path = bAdd ? m_FileNames.AddString( fn ) : m_FileNames.Find( fn );
	if ( !path.IsValid() || !file.IsValid() )
		return NULL;
	return (FileNameHandle_t)( ( ( (unsigned)file + 1 ) << 16 ) | ( (unsigned)path + 1 ) );
}

FileNameHandle_t CBaseFileSystem::FindOrAddFileName( const char *pFileName )
{
	return FileNameHandle( pFileName, true );
}

FileNameHandle_t CBaseFileSystem::FindFileName( const char *pFileName )
{
	return FileNameHandle( pFileName, false );
}

int CBaseFileSystem::GetPathIndex( const FileNameHandle_t &handle )
{
	return (unsigned)handle & 0xffff;
}

bool CBaseFileSystem::String( const FileNameHandle_t &handle, char *buf, int buflen )
{
	AUTO_LOCK( m_SearchPathsMutex );
	if ( !buf || buflen <= 0 )
		return false;
	buf[0] = 0;
	if ( !handle )
		return false;
	const char *path = m_FileNames.String( CUtlSymbol( (UtlSymId_t)( GetPathIndex( handle ) - 1 ) ) );
	const char *file = m_FileNames.String( CUtlSymbol( (UtlSymId_t)( ( (unsigned)handle >> 16 ) - 1 ) ) );
	return _snprintf_s( buf, buflen, _TRUNCATE, "%s%s", path, file ) >= 0;
}

DVDMode_t CBaseFileSystem::GetDVDMode()
{
	return DVDMODE_OFF;
}

void CBaseFileSystem::InstallDirtyDiskReportFunc( FSDirtyDiskReportFunc_t func )
{
	m_DirtyDiskReportFunc = func;
}

// The Beta pack reader keeps its BSP handle open for the entire mount.
void CBaseFileSystem::BeginMapAccess()
{
	AUTO_LOCK( m_SearchPathsMutex );
	++m_nMapAccess;
}

void CBaseFileSystem::EndMapAccess()
{
	AUTO_LOCK( m_SearchPathsMutex );
	Assert( m_nMapAccess > 0 );
	if ( m_nMapAccess > 0 && --m_nMapAccess == 0 )
		DiscardPreloadData();
}

int CBaseFileSystem::ReadFileEx( const char *pFileName, const char *pPath, void **ppBuf, bool bNullTerminate, bool bOptimalAlloc, int nMaxBytes, int nStartingByte, FSAllocFunc_t pfnAlloc )
{
	FileHandle_t fp = Open( pFileName, "rb", pPath );
	if ( !fp )
	{
		return 0;
	}

	int nBytesToRead = Size( fp );
	if ( nStartingByte < 0 || nStartingByte > nBytesToRead || ( *ppBuf && nMaxBytes <= 0 ) )
	{
		Close( fp );
		return 0;
	}
	nBytesToRead -= nStartingByte;
	int nBytesRead = 0;
	if ( nMaxBytes > 0 )
	{
		nBytesToRead = min( nMaxBytes - ( bNullTerminate ? 1 : 0 ), nBytesToRead );
	}

	if ( nBytesToRead != 0 || bNullTerminate )
	{
		int nBytesBuf;
		if ( !*ppBuf )
		{
			nBytesBuf = nBytesToRead + ( ( bNullTerminate ) ? 1 : 0 );

			if ( !pfnAlloc && !bOptimalAlloc )
			{
				*ppBuf = new byte[nBytesBuf];
			}
			else if ( !pfnAlloc )
			{
				*ppBuf = AllocOptimalReadBuffer( fp, nBytesBuf, 0 );
				nBytesBuf = GetOptimalReadSize( fp, nBytesBuf );
			}
			else
			{
				*ppBuf = (*pfnAlloc)( pFileName, nBytesBuf );
			}
		}
		else
		{
			nBytesBuf = nMaxBytes;
		}

		if ( !*ppBuf )
		{
			Close( fp );
			return 0;
		}
		if ( nStartingByte != 0 )
		{
			Seek( fp, nStartingByte, FILESYSTEM_SEEK_HEAD );
		}

		nBytesRead = ReadEx( *ppBuf, nBytesBuf, nBytesToRead, fp );

		if ( bNullTerminate )
		{
			((byte *)(*ppBuf))[nBytesRead] = 0;
		}
	}

	Close( fp );
	return nBytesRead;
}

bool CBaseFileSystem::GetFileTypeForFullPath( char const *pFullPath, wchar_t *buf, size_t bufSizeInBytes )
{
#if !defined( _X360 ) && !defined( _LINUX )
	if ( bufSizeInBytes < sizeof( wchar_t ) )
		return false;
	wchar_t wcharpath[512] = {};
	::MultiByteToWideChar( CP_UTF8, 0, pFullPath, -1, wcharpath, sizeof( wcharpath ) / sizeof(wchar_t) );
	wcharpath[(sizeof( wcharpath ) / sizeof(wchar_t)) - 1] = L'\0';

	SHFILEINFOW info = { 0 };
	DWORD_PTR dwResult = SHGetFileInfoW(
		wcharpath,
		0,
		&info,
		sizeof( info ),
		SHGFI_TYPENAME
	);
	if ( dwResult )
	{
		wcsncpy( buf, info.szTypeName, ( bufSizeInBytes / sizeof( wchar_t  ) ) );
		buf[( bufSizeInBytes / sizeof( wchar_t ) ) - 1] = L'\0';
		return true;
	}
	else
#endif
	{
		const char *ext = strrchr( pFullPath, '.' );
		ext = ext ? ext + 1 : "";
		_snwprintf( buf, ( bufSizeInBytes / sizeof( wchar_t ) ) - 1, L".%S", ext );
		buf[( bufSizeInBytes / sizeof( wchar_t ) ) - 1] = L'\0';
	}
	return false;
}

void CBaseFileSystem::LoadCompiledKeyValues( KeyValuesPreloadType_t type, char const *archiveFile )
{
	// Just add to list for appropriate loader
	Assert( type >= 0 && type < IFileSystem::NUM_PRELOAD_TYPES );
	CompiledKeyValuesPreloaders_t& loader = m_PreloadData[ type ];
	Assert( loader.m_CacheFile == 0 );
	loader.m_CacheFile = FindOrAddFileName( archiveFile );
}

bool CBaseFileSystem::LoadKeyValues( KeyValues& head, KeyValuesPreloadType_t type, char const *filename, char const *pPathID /*= 0*/ )
{
	bool bret = true;

	char tempPathID[MAX_PATH];
	ParsePathID( filename, pPathID, tempPathID );

	// FIXME:  THIS STUFF DOESN'T TRACK pPathID AT ALL RIGHT NOW!!!!!
	if ( !m_PreloadData[ type ].m_pReader || !m_PreloadData[ type ].m_pReader->InstanceInPlace( head, filename ) )
	{
		bret = head.LoadFromFile( this, filename, pPathID );
	}
	return bret;
}

KeyValues *CBaseFileSystem::LoadKeyValues( KeyValuesPreloadType_t type, char const *filename, char const *pPathID )
{
	KeyValues *kv = new KeyValues( filename );
	LoadKeyValues( *kv, type, filename, pPathID );
	return kv;
}

bool CBaseFileSystem::ExtractRootKeyName( KeyValuesPreloadType_t type, char *outbuf, size_t bufsize, char const *filename, char const *pPathID )
{
	char tempPathID[MAX_PATH];
	ParsePathID( filename, pPathID, tempPathID );
	if ( m_PreloadData[type].m_pReader && m_PreloadData[type].m_pReader->LookupKeyValuesRootKeyName( filename, outbuf, bufsize ) )
		return true;
	FileHandle_t hFile = Open( filename, "rb", pPathID );
	if ( hFile == FILESYSTEM_INVALID_HANDLE )
		return false;

	char buf[128];
	bool found = false;
	while ( ReadLine( buf, sizeof( buf ), hFile ) )
	{
		char *pStart = buf + strspn( buf, " \t\r\n" );
		if ( !*pStart || !strncmp( pStart, "//", 2 ) )
			continue;
		bool quoted = *pStart == '"';
		if ( quoted )
			++pStart;
		pStart[strcspn( pStart, quoted ? "\"\r\n" : " \t\r\n{" )] = 0;
		Q_strncpy( outbuf, pStart, bufsize );
		found = true;
		break;
	}
	Close( hFile );
	return found;
}

void CBaseFileSystem::SetupPreloadData()
{
	if ( CommandLine()->FindParm( "-fs_nopreloaddata" ) )
		return;
	for ( int i = 0; i < NUM_PRELOAD_TYPES; ++i )
	{
		CompiledKeyValuesPreloaders_t &preloader = m_PreloadData[i];
		char fn[MAX_PATH];
		if ( !preloader.m_pReader && String( preloader.m_CacheFile, fn, sizeof( fn ) ) )
		{
			preloader.m_pReader = new CCompiledKeyValuesReader( this );
			if ( !preloader.m_pReader->LoadFile( fn ) )
			{
				delete preloader.m_pReader;
				preloader.m_pReader = NULL;
			}
		}
	}
}

void CBaseFileSystem::DiscardPreloadData()
{
	for ( int i = 0; i < NUM_PRELOAD_TYPES; ++i )
	{
		delete m_PreloadData[i].m_pReader;
		m_PreloadData[i].m_pReader = NULL;
	}
}

class CFileSystemReloadFileList : public IFileList
{
public:
	virtual bool IsFileInList( const char *pFilename ) { return m_Files.Find( pFilename ).IsValid(); }
	virtual void Release() { delete this; }
	CUtlSymbolTable m_Files;
};

void CBaseFileSystem::EnableWhitelistFileTracking( bool bEnable )
{
	AUTO_LOCK( m_SearchPathsMutex );
	m_bWhitelistFileTracking = bEnable;
	if ( !bEnable )
	{
		m_FileCRCs.Purge();
		m_UnverifiedCRCFiles.Purge();
	}
}

void CBaseFileSystem::RegisterFileWhitelist( IFileList *pWantCRCList, IFileList *pAllowFromDiskList, IFileList **pFilesToReload )
{
	AUTO_LOCK( m_SearchPathsMutex );
	if ( pFilesToReload )
	{
		CFileSystemReloadFileList *reload = new CFileSystemReloadFileList;
		for ( int i = 0; i < m_FileCRCs.Count(); ++i )
		{
			const char *name = m_FileCRCs[i].m_Filename;
			if ( pAllowFromDiskList && !pAllowFromDiskList->IsFileInList( name ) )
				reload->m_Files.AddString( name );
		}
		*pFilesToReload = reload;
	}
	if ( m_pWantCRCList )
		m_pWantCRCList->Release();
	if ( m_pAllowFromDiskList )
		m_pAllowFromDiskList->Release();
	m_pWantCRCList = pWantCRCList;
	m_pAllowFromDiskList = pAllowFromDiskList;
	MarkAllCRCsUnverified();
}

void CBaseFileSystem::MarkAllCRCsUnverified()
{
	AUTO_LOCK( m_SearchPathsMutex );
	m_UnverifiedCRCFiles.RemoveAll();
	for ( int i = 0; i < m_FileCRCs.Count(); ++i )
	{
		if ( !m_pWantCRCList || m_pWantCRCList->IsFileInList( m_FileCRCs[i].m_Filename ) )
			m_UnverifiedCRCFiles.AddToTail( i );
	}
}

int CBaseFileSystem::FindFileCRC( const char *pPathID, const char *pFilename )
{
	if ( !pPathID )
		pPathID = "GAME";
	char name[MAX_PATH];
	Q_strncpy( name, pFilename, sizeof( name ) );
	FixSlashes( name );
	for ( int i = 0; i < m_FileCRCs.Count(); ++i )
	{
		if ( !Q_stricmp( pPathID, m_FileCRCs[i].m_PathID ) && !Q_stricmp( name, m_FileCRCs[i].m_Filename ) )
			return i;
	}
	return -1;
}

void CBaseFileSystem::CacheFileCRC( const char *pPathID, const char *pFilename, FileHandle_t file )
{
	CFileHandle *handle = (CFileHandle *)file;
	if ( handle->m_bPack )
		return;

	CRC32_t crc;
	CRC32_Init( &crc );
	byte data[16384];
	int nRead;
	while ( ( nRead = Read( data, sizeof( data ), file ) ) > 0 )
		CRC32_ProcessBuffer( &crc, data, nRead );
	CRC32_Final( &crc );
	Seek( file, 0, FILESYSTEM_SEEK_HEAD );
	if ( !IsOk( file ) )
		return;

	int index = FindFileCRC( pPathID, pFilename );
	if ( index < 0 )
		index = m_FileCRCs.AddToTail();
	CUnverifiedCRCFile &entry = m_FileCRCs[index];
	Q_strncpy( entry.m_PathID, pPathID ? pPathID : "GAME", sizeof( entry.m_PathID ) );
	Q_strncpy( entry.m_Filename, pFilename, sizeof( entry.m_Filename ) );
	FixSlashes( entry.m_Filename );
	entry.m_CRC = crc;
	if ( !m_UnverifiedCRCFiles.HasElement( index ) )
		m_UnverifiedCRCFiles.AddToTail( index );
	if ( m_WhitelistSpewFlags & WHITELIST_SPEW_WHILE_LOADING )
		Msg( "CRC %08x %s/%s\n", crc, entry.m_PathID, entry.m_Filename );
}

void CBaseFileSystem::CacheFileCRCs( const char *pPathname, ECacheCRCType eType, IFileList *pFilter )
{
	AUTO_LOCK( m_SearchPathsMutex );
	CUtlDict<int, int> searchPathNames;
	for ( int i = 0; i < m_SearchPaths.Count(); ++i )
	{
		const char *id = m_SearchPaths[i].GetPathIDString();
		if ( searchPathNames.Find( id ) == searchPathNames.InvalidIndex() )
			searchPathNames.Insert( id, 0 );
	}

	for ( int i = searchPathNames.First(); i != searchPathNames.InvalidIndex(); i = searchPathNames.Next( i ) )
		CacheFileCRCs_R( pPathname, eType, pFilter, searchPathNames.GetElementName( i ) );
}

void CBaseFileSystem::CacheFileCRCs_R( const char *pPathname, ECacheCRCType eType, IFileList *pFilter, const char *pPathID )
{
	if ( eType == k_eCacheCRCType_SingleFile )
	{
		if ( !pFilter || pFilter->IsFileInList( pPathname ) )
		{
			FileHandle_t file = OpenEx( pPathname, "rb", FSOPEN_FORCE_TRACK_CRC | FSOPEN_NEVERINPACK, pPathID );
			if ( file )
				Close( file );
		}
		return;
	}

	char searchStr[MAX_PATH];
	if ( _snprintf_s( searchStr, sizeof( searchStr ), _TRUNCATE, "%s\\*.*", pPathname ) < 0 )
		return;
	FileFindHandle_t find;
	for ( const char *name = FindFirstEx( searchStr, pPathID, &find ); name; name = FindNext( find ) )
	{
		if ( !strcmp( name, "." ) || !strcmp( name, ".." ) )
			continue;
		char path[MAX_PATH];
		if ( _snprintf_s( path, sizeof( path ), _TRUNCATE, "%s\\%s", pPathname, name ) < 0 )
			continue;
		bool dir = FindIsDirectory( find );
		if ( !dir || ( eType == k_eCacheCRCType_Directory_Recursive &&
			!( m_FindData[find].findData.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT ) ) )
			CacheFileCRCs_R( path, dir ? eType : k_eCacheCRCType_SingleFile, pFilter, pPathID );
	}
	if ( find != FILESYSTEM_INVALID_FIND_HANDLE )
		FindClose( find );
}

EFileCRCStatus CBaseFileSystem::CheckCachedFileCRC( const char *pPathID, const char *pRelativeFilename, CRC32_t *pCRC )
{
	AUTO_LOCK( m_SearchPathsMutex );
	int index = FindFileCRC( pPathID, pRelativeFilename );
	if ( index < 0 )
		return k_eFileCRCStatus_CantOpenFile;
	*pCRC = m_FileCRCs[index].m_CRC;
	return k_eFileCRCStatus_GotCRC;
}

int CBaseFileSystem::GetUnverifiedCRCFiles( CUnverifiedCRCFile *pFiles, int nMaxFiles )
{
	AUTO_LOCK( m_SearchPathsMutex );
	int count = min( nMaxFiles, m_UnverifiedCRCFiles.Count() );
	for ( int i = 0; i < count; ++i )
	{
		pFiles[i] = m_FileCRCs[m_UnverifiedCRCFiles[m_UnverifiedCRCFiles.Count() - 1]];
		m_UnverifiedCRCFiles.Remove( m_UnverifiedCRCFiles.Count() - 1 );
	}
	return count;
}

int CBaseFileSystem::GetWhitelistSpewFlags()
{
	return m_WhitelistSpewFlags;
}

void CBaseFileSystem::SetWhitelistSpewFlags( int flags )
{
	m_WhitelistSpewFlags = flags;
}
