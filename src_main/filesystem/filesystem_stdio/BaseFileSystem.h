//========= Copyright © 1996-2001, Valve LLC, All rights reserved. ============
//
// Purpose: 
//
// $NoKeywords: $
//=============================================================================

#ifndef BASEFILESYSTEM_H
#define BASEFILESYSTEM_H
#ifdef _WIN32
#pragma once
#endif

#include <stdio.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <malloc.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#undef GetCurrentDirectory
#elif _LINUX
#include <unistd.h> // unlink
#include "linux_support.h"
#define HANDLE int
#define INVALID_HANDLE_VALUE -1

// undo the prepended "_" 's
#define _stat stat
#define _vsnprintf vsnprintf
#define _alloca alloca
#define _S_IFDIR S_IFDIR

#endif

#include <time.h>


#include "filesystem_legacy.h"

class CCompiledKeyValuesReader;
#include "tier1/tier1.h"
#include "tier0/threadtools.h"
#include "utlvector.h"
#include "utllinkedlist.h"
#include "utldict.h"

#include <stdarg.h>

#include "utlrbtree.h"
#include "utlsymbol.h"
#include "bspfile.h"

class IThreadPool;

inline char *FileSystem_CopyString( const char *pString )
{
	size_t nBytes = strlen( pString ) + 1;
	char *pCopy = (char *)Plat_Alloc( nBytes );
	memcpy( pCopy, pString, nBytes );
	return pCopy;
}

#ifdef _WIN32
#define CORRECT_PATH_SEPARATOR '\\'
#define INCORRECT_PATH_SEPARATOR '/'
#elif _LINUX
#define CORRECT_PATH_SEPARATOR '/'
#define INCORRECT_PATH_SEPARATOR '\\'
#endif

#ifdef	_WIN32
#define PATHSEPARATOR(c) ((c) == '\\' || (c) == '/')
#elif _LINUX
#define PATHSEPARATOR(c) ((c) == '/')
#endif	//_WIN32



class CBaseFileSystem : public CTier1AppSystem< IFileSystem >, public IFileSystem009
{
	typedef CTier1AppSystem< IFileSystem > BaseClass;

public:
	using IFileSystem::GetOptimalReadSize;
	virtual bool Connect( CreateInterfaceFn factory ) { return BaseClass::Connect( factory ? factory : Sys_GetFactoryThis() ); }
	virtual void Disconnect() { BaseClass::Disconnect(); }
	virtual void RenameFile009( const char *oldPath, const char *newPath, const char *pathID ) { RenameFile( oldPath, newPath, pathID ); }
	virtual const char *FindFirstEx( const char *pWildCard, const char *pPathID, FileFindHandle_t *pHandle );
	virtual bool SetFileWritable( char const *pFileName, bool writable, const char *pPathID = 0 );
	virtual bool UnzipFile( const char *pFileName, const char *pPath, const char *pDestination );
	virtual void RemoveSearchPaths( const char *szPathID );
	virtual void MarkPathIDByRequestOnly( const char *pPathID, bool bRequestOnly );
	virtual const char *RelativePathToFullPath( const char *pFileName, const char *pPathID, char *pLocalPath, int localPathBufferSize, PathTypeFilter_t pathFilter = FILTER_NONE, PathTypeQuery_t *pPathType = NULL );
	virtual int GetSearchPath( const char *pathID, bool bGetPackFiles, char *pPath, int nMaxLen );
	virtual bool AddPackFile( const char *fullpath, const char *pathID );
	virtual CSysModule *LoadModule( const char *pFileName, const char *pPathID, bool bValidatedDllOnly );
	virtual const char *GetLocalPath( const char *pFileName, char *pLocalPath, int localPathBufferSize );
	virtual bool FullPathToRelativePath( const char *pFullpath, char *pRelative, int maxlen );
	virtual FileNameHandle_t FindOrAddFileName( char const *pFileName );
	virtual bool String( const FileNameHandle_t& handle, char *buf, int buflen );
	virtual void AddLoggingFunc( void (*pfnLogFunc)( const char *fileName, const char *accessType ) );
	virtual void RemoveLoggingFunc( FileSystemLoggingFunc_t logFunc );
	virtual int ReadFileEx( const char *pFileName, const char *pPath, void **ppBuf, bool bNullTerminate = false, bool bOptimalAlloc = false, int nMaxBytes = 0, int nStartingByte = 0, FSAllocFunc_t pfnAlloc = NULL );
	virtual FileNameHandle_t FindFileName( char const *pFileName );
	virtual void SetupPreloadData();
	virtual void DiscardPreloadData();
	virtual void LoadCompiledKeyValues( KeyValuesPreloadType_t type, char const *archiveFile );
	virtual KeyValues *LoadKeyValues( KeyValuesPreloadType_t type, char const *filename, char const *pPathID = 0 );
	virtual bool LoadKeyValues( KeyValues& head, KeyValuesPreloadType_t type, char const *filename, char const *pPathID = 0 );
	virtual bool ExtractRootKeyName( KeyValuesPreloadType_t type, char *outbuf, size_t bufsize, char const *filename, char const *pPathID = 0 );
	virtual bool GetFileTypeForFullPath( char const *pFullPath, wchar_t *buf, size_t bufSizeInBytes );
	virtual void BeginMapAccess();
	virtual void EndMapAccess();
	virtual bool FullPathToRelativePathEx( const char *pFullpath, const char *pPathId, char *pRelative, int maxlen );
	virtual int GetPathIndex( const FileNameHandle_t &handle );
	virtual long GetPathTime( const char *pPath, const char *pPathID );
	virtual DVDMode_t GetDVDMode();
	virtual void EnableWhitelistFileTracking( bool bEnable );
	virtual void RegisterFileWhitelist( IFileList *pWantCRCList, IFileList *pAllowFromDiskList, IFileList **pFilesToReload );
	virtual void MarkAllCRCsUnverified();
	virtual void CacheFileCRCs( const char *pPathname, ECacheCRCType eType, IFileList *pFilter );
	virtual EFileCRCStatus CheckCachedFileCRC( const char *pPathID, const char *pRelativeFilename, CRC32_t *pCRC );
	virtual int GetUnverifiedCRCFiles( CUnverifiedCRCFile *pFiles, int nMaxFiles );
	virtual int GetWhitelistSpewFlags();
	virtual void SetWhitelistSpewFlags( int flags );
	virtual void InstallDirtyDiskReportFunc( FSDirtyDiskReportFunc_t func );

	CBaseFileSystem();
	~CBaseFileSystem();

	// Methods of IAppSystem
	virtual void			*QueryInterface( const char *pInterfaceName );
	virtual InitReturnVal_t Init();
	virtual void			Shutdown();

	void						InitAsync();
	void						ShutdownAsync();

	void					ParsePathID( const char* &pFilename, const char* &pPathID, char tempPathID[MAX_PATH] );

	// file handling
	virtual FileHandle_t		Open( const char *pFileName, const char *pOptions, const char *pathID );
	virtual FileHandle_t		OpenEx( const char *pFileName, const char *pOptions, unsigned flags = 0, const char *pathID = 0, char **ppszResolvedFilename = NULL );
	virtual void				Close( FileHandle_t );
	virtual void				Seek( FileHandle_t file, int pos, FileSystemSeek_t method );
	virtual unsigned int		Tell( FileHandle_t file );
	virtual unsigned int		Size( FileHandle_t file );
	virtual unsigned int		Size( const char *pFileName, const char *pPathID );

	virtual bool				IsOk( FileHandle_t file );
	virtual void				Flush( FileHandle_t file );
	virtual bool				Precache( const char *pFileName, const char *pPathID);
	virtual bool				EndOfFile( FileHandle_t file );
 
	virtual int					Read( void *pOutput, int size, FileHandle_t file );
	virtual int					ReadEx( void* pOutput, int sizeDest, int size, FileHandle_t file );
	virtual int					Write( void const* pInput, int size, FileHandle_t file );
	virtual char				*ReadLine( char *pOutput, int maxChars, FileHandle_t file );
	virtual int					FPrintf( FileHandle_t file, char *pFormat, ... );

	// Gets the current working directory
	virtual bool				GetCurrentDirectory( char* pDirectory, int maxlen );

	// this isn't implementable on STEAM as is.
	virtual void				CreateDirHierarchy( const char *path, const char *pathID );

	// returns true if the file is a directory
	virtual bool				IsDirectory( const char *pFileName, const char *pathID );

	// path info
	virtual const char			*GetLocalPath( const char *pFileName, char *pLocalPath );
	virtual bool				FullPathToRelativePath( const char *pFullpath, char *pRelative );
	virtual int					GetLocalPathLen( const char *pFileName );

	// removes a file from disk
	virtual void				RemoveFile( char const* pRelativePath, const char *pathID );

	// Remove all search paths (including write path?)
	virtual void				RemoveAllSearchPaths( void );
	// STUFF FROM IFileSystem
	// Add paths in priority order (mod dir, game dir, ....)
	// Can also add pak files (errr, NOT YET!)
	virtual void				AddSearchPath( const char *pPath, const char *pathID, SearchPathAdd_t addType );
	virtual bool				RemoveSearchPath( const char *pPath, const char *pathID );

	virtual bool				FileExists( const char *pFileName, const char *pPathID = NULL );
	virtual long				GetFileTime( const char *pFileName, const char *pPathID = NULL );
	virtual bool				IsFileWritable( char const *pFileName, const char *pPathID = NULL );
	virtual void				FileTimeToString( char *pString, int maxChars, long fileTime );
	
	virtual const char			*FindFirst( const char *pWildCard, FileFindHandle_t *pHandle );
	virtual const char			*FindNext( FileFindHandle_t handle );
	virtual bool				FindIsDirectory( FileFindHandle_t handle );
	virtual void				FindClose( FileFindHandle_t handle );

	virtual void				PrintOpenedFiles( void );
	virtual void				SetWarningFunc( void (*pfnWarning)( const char *fmt, ... ) );
	virtual void				SetWarningLevel( FileWarningLevel_t level );
	virtual bool				RenameFile( char const *pOldPath, char const *pNewPath, const char *pathID );

	virtual void				GetLocalCopy( const char *pFileName );

	// Returns the file system statistics retreived by the implementation.  Returns NULL if not supported.
	virtual const FileSystemStatistics *GetFilesystemStatistics();
	
	// Load dlls
	virtual CSysModule 			*LoadModule( const char *path );
	virtual void				UnloadModule( CSysModule *pModule );

	// Reads/writes files to utlbuffers
	virtual bool				ReadFile( const char *pFileName, const char *pPath, CUtlBuffer &buf, int nMaxBytes, int nStartingByte, FSAllocFunc_t pfnAlloc = NULL );
	virtual bool				WriteFile( const char *pFileName, const char *pPath, CUtlBuffer &buf );
	virtual bool				ReadToBuffer( FileHandle_t hFile, CUtlBuffer &buf, int nMaxBytes = 0, FSAllocFunc_t pfnAlloc = NULL );

	// Optimal buffer
	bool						GetOptimalIOConstraints( FileHandle_t hFile, unsigned *pOffsetAlign, unsigned *pSizeAlign, unsigned *pBufferAlign );
	void						*AllocOptimalReadBuffer( FileHandle_t hFile, unsigned nSize, unsigned nOffset );
	void						FreeOptimalReadBuffer( void *p );
	virtual void				SetBufferSize( FileHandle_t file, unsigned nBytes );

	virtual FSAsyncStatus_t		AsyncReadMultiple( const FileAsyncRequest_t *pRequests, int nRequests, FSAsyncControl_t *pControls );
	virtual FSAsyncStatus_t		AsyncReadMultipleCreditAlloc( const FileAsyncRequest_t *pRequests, int nRequests, const char *pszFile, int line, FSAsyncControl_t *phControls = NULL );
	virtual FSAsyncStatus_t		AsyncFinish( FSAsyncControl_t hControl, bool wait );
	virtual FSAsyncStatus_t		AsyncGetResult( FSAsyncControl_t hControl, void **ppData, int *pSize );
	virtual FSAsyncStatus_t		AsyncAbort( FSAsyncControl_t hControl );
	virtual FSAsyncStatus_t		AsyncStatus( FSAsyncControl_t hControl );
	virtual FSAsyncStatus_t		AsyncSetPriority(FSAsyncControl_t hControl, int newPriority);
	virtual FSAsyncStatus_t		AsyncFlush();
	virtual FSAsyncStatus_t		AsyncAppend(const char *pFileName, const void *pSrc, int nSrcBytes, bool bFreeMemory, FSAsyncControl_t *pControl) { return AsyncWrite( pFileName, pSrc, nSrcBytes, bFreeMemory, true, pControl); }
	virtual FSAsyncStatus_t		AsyncWrite(const char *pFileName, const void *pSrc, int nSrcBytes, bool bFreeMemory, bool bAppend, FSAsyncControl_t *pControl);
	virtual FSAsyncStatus_t		AsyncWriteFile(const char *pFileName, const CUtlBuffer *pSrc, int nSrcBytes, bool bFreeMemory, bool bAppend, FSAsyncControl_t *pControl);
	virtual FSAsyncStatus_t		AsyncAppendFile(const char *pDestFileName, const char *pSrcFileName, FSAsyncControl_t *pControl);
	virtual void				AsyncFinishAll( int iToPriority = INT_MIN );
	virtual void				AsyncFinishAllWrites();
	virtual bool				AsyncSuspend();
	virtual bool				AsyncResume();

	virtual void				AsyncAddRef( FSAsyncControl_t hControl );
	virtual void				AsyncRelease( FSAsyncControl_t hControl );
	virtual FSAsyncStatus_t		AsyncBeginRead( const char *pszFile, FSAsyncFile_t *phFile );
	virtual FSAsyncStatus_t		AsyncEndRead( FSAsyncFile_t hFile );

	FSAsyncStatus_t				SyncRead( const FileAsyncRequest_t &request );
	FSAsyncStatus_t				SyncWrite(const char *pszFilename, const void *pSrc, int nSrcBytes, bool bFreeMemory, bool bAppend );
	FSAsyncStatus_t				SyncAppendFile(const char *pAppendToFileName, const char *pAppendFromFileName );
	FSAsyncStatus_t				SyncGetFileSize( const FileAsyncRequest_t &request );
	void						DoAsyncCallback( const FileAsyncRequest_t &request, void *pData, int nBytesRead, FSAsyncStatus_t result );

private:
	CUtlVector<CUtlSymbol> m_PathIDByRequestOnly;
	CUtlVector<FileSystemLoggingFunc_t> m_LogFuncs;
	CUtlSymbolTable m_FileNames;
	FileNameHandle_t FileNameHandle( const char *pFileName, bool bAdd );
	struct CompiledKeyValuesPreloaders_t
	{
		FileNameHandle_t m_CacheFile;
		CCompiledKeyValuesReader *m_pReader;
	};
	CompiledKeyValuesPreloaders_t m_PreloadData[NUM_PRELOAD_TYPES];
	FSDirtyDiskReportFunc_t m_DirtyDiskReportFunc;
	IFileList *m_pWantCRCList;
	IFileList *m_pAllowFromDiskList;
	int m_WhitelistSpewFlags;
	bool m_bWhitelistFileTracking;
	CUtlVector<CUnverifiedCRCFile> m_FileCRCs;
	CUtlVector<int> m_UnverifiedCRCFiles;
	void CacheFileCRCs_R( const char *pPathname, ECacheCRCType eType, IFileList *pFilter, const char *pPathID );
	int FindFileCRC( const char *pPathID, const char *pFilename );
	void CacheFileCRC( const char *pPathID, const char *pFilename, FileHandle_t file );
	bool AddPackFile( const char *fullpath, const char *pPath, CUtlSymbol pathID, int nIndex );
	int m_nMapAccess;

protected:
	// IMPLEMENTATION DETAILS FOR CBaseFileSystem 
	struct FindData_t
	{
		WIN32_FIND_DATA findData;
		int currentSearchPathID;
		CUtlSymbol pathID;
		CUtlVector<char> wildCardString;
		CUtlDict<int, int> visitedFiles;
		HANDLE findHandle;
	};
	
	class CFileHandle
	{
	public:
		CFileHandle( void )
		{
			m_pFile = NULL;
			m_nStartOffset = 0;
			m_nPosition = 0;
			m_nLength = 0;
			m_nFileTime = 0;
			m_bPack = false;
		}

		FILE			*m_pFile;
		bool			m_bPack;
		int				m_nStartOffset;
		int				m_nPosition; // Position within an archive entry, independent of other handles.
		int				m_nLength;
		long			m_nFileTime;
	};

	enum
	{
		MAX_FILES_IN_PACK = 32768,
	};

	class CPackFileEntry
	{
	public:
		CUtlSymbol			m_Name;
		int					m_nPosition;
		int					m_nLength;
	};

	class CSearchPath 
	{

	public:
							CSearchPath( void );
							~CSearchPath( void );

		static bool PackFileLessFunc( CPackFileEntry const& src1, CPackFileEntry const& src2 );
		const char* GetPathString() const;
		const char* GetPathIDString() const;

		CUtlSymbol			m_Path;
		CUtlSymbol			m_PathID;
		CUtlSymbol			m_ZipName;

		bool				m_bIsMapPath;
		bool				m_bIsPackFile;
		bool				m_bReadOnly;
		long				m_lPackFileTime;
		CFileHandle			*m_hPackFile;
		int					m_nNumPackFiles;

		CUtlRBTree< CPackFileEntry, int > m_PackFiles;

		static CBaseFileSystem*	m_fs;
	};
	
	friend class CSearchPath;
	bool FilterByPathID( const CSearchPath *pSearchPath, const CUtlSymbol &pathID );

	// Global list of pack file handles
	CUtlVector< FILE * > m_PackFileHandles;
	CUtlLinkedList<FindData_t, int> m_FindData;
	CUtlVector< CSearchPath > m_SearchPaths;
	FILE *m_pLogFile;
	bool m_bOutputDebugString;

	// Statistics:
	FileSystemStatistics m_Stats;

protected:
	//----------------------------------------------------------------------------
	// Purpose: Functions implementing basic file system behavior.
	//----------------------------------------------------------------------------
	virtual FILE *FS_fopen( const char *filename, const char *options ) = 0;
	virtual void FS_fclose( FILE *fp ) = 0;
	virtual void FS_fseek( FILE *fp, long pos, int seekType ) = 0;
	virtual long FS_ftell( FILE *fp ) = 0;
	virtual int FS_feof( FILE *fp ) = 0;
	virtual size_t FS_fread( void *dest, size_t count, size_t size, FILE *fp ) = 0;
	virtual size_t FS_fwrite( const void *src, size_t count, size_t size, FILE *fp ) = 0;
	virtual size_t FS_vfprintf( FILE *fp, const char *fmt, va_list list ) = 0;
	virtual int FS_ferror( FILE *fp ) = 0;
	virtual int FS_fflush( FILE *fp ) = 0;
	virtual char *FS_fgets( char *dest, int destSize, FILE *fp ) = 0;
	virtual int FS_stat( const char *path, struct _stat *buf ) = 0;
	virtual HANDLE FS_FindFirstFile(char *findname, WIN32_FIND_DATA *dat) = 0;
	virtual bool FS_FindNextFile(HANDLE handle, WIN32_FIND_DATA *dat) = 0;
	virtual bool FS_FindClose(HANDLE handle) = 0;

protected:
	//-----------------------------------------------------------------------------
	// Purpose: For tracking unclosed files
	// NOTE:  The symbol table could take up memory that we don't want to eat here.
	// In that case, we shouldn't store them in a table, or we should store them as locally allocates stings
	//  so we can control the size
	//-----------------------------------------------------------------------------
	class COpenedFile
	{
	public:
					COpenedFile( void );
					~COpenedFile( void );

					COpenedFile( const COpenedFile& src );

		bool operator==( const COpenedFile& src ) const;

		void		SetName( char const *name );
		char const	*GetName( void );

		FILE		*m_pFile;
		char		*m_pName;
	};

	//CUtlRBTree< COpenedFile, int > m_OpenedFiles;
	CUtlVector <COpenedFile> m_OpenedFiles;
	CThreadMutex m_OpenedFilesMutex;
	CThreadMutex m_SearchPathsMutex;

	IThreadPool *	m_pThreadPool;
	int				m_nAsyncSuspend;
	CThreadFastMutex m_AsyncCallbackMutex;

	static bool OpenedFileLessFunc( COpenedFile const& src1, COpenedFile const& src2 );

	FileWarningLevel_t			m_fwLevel;
	void						(*m_pfnWarning)( const char *fmt, ... );

	FILE						*Trace_FOpen( const char *filename, const char *options );
	void						Trace_FClose( FILE *fp );
	void						Trace_FRead( int size, FILE* file );
	void						Trace_FWrite( int size, FILE* file );

	void						Trace_DumpUnclosedFiles( void );

	void						Warning( FileWarningLevel_t level, const char *fmt, ... );

	bool						FindNextFileHelper( FindData_t *pFindData );

	void						RemoveAllMapSearchPaths( void );
	void						AddMapPackFile( const char *pPath, const char *pathID, SearchPathAdd_t addType );
	void						AddPackFiles( const char *pPath, CUtlSymbol pathID, SearchPathAdd_t addType );
	bool						PreparePackFile( CSearchPath& packfile, int offsetofpackinmetafile, int filelen );
	void						PrintSearchPaths( void );

	FileHandle_t				FindFile( const CSearchPath *path, const char *pFileName, const char *pOptions, char **ppszResolvedFilename = NULL );
	int							FastFindFile( const CSearchPath *path, const char *pFileName );

	const char					*GetWritePath(const char *pathID);

	// Computes a full write path
	bool						ComputeFullWritePath( char *pDest, size_t destSize, const char *pRelativePath, const char *pWritePathID );

	// Opens a file for read or write
	FileHandle_t OpenForRead( const char *pFileName, const char *pOptions, const char *pathID, char **ppszResolvedFilename, unsigned flags );
	FileHandle_t OpenForWrite( const char *pFileName, const char *pOptions, const char *pathID, char **ppszResolvedFilename );
	CSearchPath *FindWritePath( const char *pathID );

};

// singleton accessor
CBaseFileSystem *BaseFileSystem();

#endif // BASEFILESYSTEM_H
