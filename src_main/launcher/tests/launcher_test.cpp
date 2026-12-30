// Test-only engine.dll. Exercise the real launcher without opening a game window.
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "engine_launcher_api.h"
#include "engine_hlds_api.h"
#include "avi/iavi.h"
#include "avi/ibik.h"
#include "icvar.h"
#include "filesystem_legacy.h"
#include "igameevents.h"
#include "bitbuf.h"
#include "utlbuffer.h"
#include "datacache/idatacache.h"
#include "datacache/imdlcache.h"
#include "istudiorender.h"
#include "SoundEmitterSystem/isoundemittersystembase.h"
#include "scenefilecache/ISceneFileCache.h"
#include "vstdlib/jobthread.h"
#include "vphysics_interface.h"
#include "vphysics/object_hash.h"
#include "vphysics/collision_set.h"
#include "vgui/IVGui.h"
#include "vgui/IInputInternal.h"
#include "VGuiMatSurface/IMatSystemSurface.h"
#include "inputsystem/iinputsystem.h"
#include "materialsystem/imaterialsystemhardwareconfig.h"
#include "materialsystem/materialsystem_config.h"
#include "shaderapi/IShaderDevice.h"
#include "vstdlib/icommandline.h"

#define CHECK(x) do { if ( !(x) ) { fprintf( stderr, "line %d: %s\n", __LINE__, #x ); ExitProcess( 90 ); } } while (0)

static int modeChanges;
static void OnModeChange() { ++modeChanges; }

static void TestInputSystem( IInputSystem *input, HWND window )
{
	LONG_PTR original = GetWindowLongPtrW( window, GWLP_WNDPROC );
	input->AttachToWindow( window );
	input->EnableMessagePump( false );
	Sleep( 20 );
	input->PollInputState();
	int poll = input->GetPollCount();
	int tick = input->GetPollTick();
	CHECK( tick > 0 );
	CHECK( input->ButtonCodeToVirtualKey( KEY_BACKQUOTE ) == VK_OEM_3 );
	CHECK( input->StringToButtonCode( "KP_ENTER" ) == KEY_PAD_ENTER );

	LPARAM scan = 1 | ( MapVirtualKeyW( VK_F6, MAPVK_VK_TO_VSC ) << 16 );
	SendMessageW( window, WM_KEYDOWN, VK_F6, scan );
	SendMessageW( window, WM_KEYDOWN, VK_F6, scan | ( 1 << 30 ) );
	SendMessageW( window, WM_MOUSEMOVE, 0, MAKELPARAM( 12, 34 ) );
	SendMessageW( window, WM_LBUTTONDOWN, MK_LBUTTON, 0 );
	SendMessageW( window, WM_MOUSEWHEEL, MAKEWPARAM( MK_LBUTTON, WHEEL_DELTA ), 0 );
	InputEvent_t event = { IE_FirstAppEvent, tick, 1, 2, 3 };
	input->PostUserEvent( event );
	CHECK( !input->IsButtonDown( KEY_F6 ) );

	input->PollInputState();
	CHECK( input->GetPollCount() == poll + 1 );
	CHECK( input->IsButtonDown( KEY_F6 ) && input->IsButtonDown( MOUSE_LEFT ) );
	CHECK( input->GetButtonPressedTick( KEY_F6 ) == tick && input->GetButtonPressedTick( MOUSE_LEFT ) == tick );
	CHECK( input->GetAnalogValue( MOUSE_X ) == 12 && input->GetAnalogValue( MOUSE_Y ) == 34 );
	CHECK( input->GetAnalogDelta( MOUSE_Y ) == 34 && input->GetAnalogValue( MOUSE_WHEEL ) == 1 );
	const InputEvent_t *events = input->GetEventData();
	int count = input->GetEventCount();
	CHECK( count == 9 && events[0].m_nType == IE_ButtonPressed && events[0].m_nData == KEY_F6 );
	CHECK( events[count-1].m_nType == IE_FirstAppEvent && events[count-1].m_nData3 == 3 );

	input->PollInputState();
	CHECK( !input->GetAnalogDelta( MOUSE_Y ) && !input->GetAnalogDelta( MOUSE_WHEEL ) );
	CHECK( input->GetAnalogValue( MOUSE_Y ) == 34 && input->GetAnalogValue( MOUSE_WHEEL ) == 1 );
	tick = input->GetPollTick();
	SendMessageW( window, WM_ACTIVATEAPP, FALSE, 0 );
	input->PollInputState();
	CHECK( !input->IsButtonDown( KEY_F6 ) && !input->IsButtonDown( MOUSE_LEFT ) );
	CHECK( input->GetButtonReleasedTick( KEY_F6 ) == tick && input->GetButtonReleasedTick( MOUSE_LEFT ) == tick );
	CHECK( !input->GetAnalogValue( MOUSE_Y ) && !input->GetAnalogValue( MOUSE_WHEEL ) );
	input->PollInputState();
	CHECK( input->GetEventCount() == 0 );
	input->DetachFromWindow();
	CHECK( GetWindowLongPtrW( window, GWLP_WNDPROC ) == original );
}

class TestCvarQuery : public CBaseAppSystem< ICvarQuery >
{
public:
	bool Connect( CreateInterfaceFn factory ) override
	{
		ICvar *pCVar = (ICvar *)factory( CVAR_INTERFACE_VERSION, NULL );
		CHECK( pCVar && pCVar->FindCommand( "find" ) );
		pCVar->InstallCVarQuery( this );
		return true;
	}
	bool AreConVarsLinkable( const ConVar *, const ConVar * ) override { return true; }
};

static void TestMDLCache( CreateInterfaceFn factory )
{
	auto *cache = (IMDLCache *)factory( MDLCACHE_INTERFACE_VERSION, NULL );
	auto *studio = (IStudioDataCache *)factory( STUDIO_DATA_CACHE_INTERFACE_VERSION, NULL );
	CHECK( cache && studio && cache->QueryInterface( STUDIO_DATA_CACHE_INTERFACE_VERSION ) == studio );
	CHECK( factory( STUDIO_RENDER_INTERFACE_VERSION, NULL ) && factory( STUDIO_RENDER_V38_INTERFACE_VERSION, NULL ) );

	MDLHandle_t handle = cache->FindMDL( "models/test37.mdl" );
	CHECK( handle != MDLHANDLE_INVALID && cache->GetRef( handle ) == 1 );
	CHECK( cache->FindMDL( "MODELS\\test37.mdl" ) == handle && cache->Release( handle ) == 1 );
	cache->SetUserData( handle, studio );
	CHECK( cache->GetUserData( handle ) == studio );
	studiohdr_t *hdr = cache->LockStudioHdr( handle );
	CHECK( hdr && studio->VerifyHeaders( hdr ) && !cache->IsErrorModel( handle ) );
	CHECK( ((int *)hdr)[1] == 37 && !cache->GetVertexData( handle ) );
	cache->UnlockStudioHdr( handle );
	CHECK( cache->Release( handle ) == 0 );

	handle = cache->FindMDL( "models/test44.mdl" );
	hdr = cache->LockStudioHdr( handle );
	CHECK( hdr && ((int *)hdr)[1] == 44 && !cache->IsErrorModel( handle ) );
	bool previous = cache->SetAsyncLoad( MDLCACHE_VERTEXES, true );
	cache->GetVertexData( handle );
	cache->FinishPendingLoads();
	CHECK( cache->IsDataLoaded( handle, MDLCACHE_VERTEXES ) );
	CHECK( studio->CacheVertexData( hdr ) == cache->GetVertexData( handle ) );
	cache->Flush( handle, MDLCACHE_FLUSH_VERTEXES );
	CHECK( !cache->IsDataLoaded( handle, MDLCACHE_VERTEXES ) && studio->VerifyHeaders( hdr ) );
	cache->SetAsyncLoad( MDLCACHE_VERTEXES, false );
	CHECK( cache->GetVertexData( handle ) );
	cache->SetAsyncLoad( MDLCACHE_VERTEXES, previous );
	cache->UnlockStudioHdr( handle );
	CHECK( cache->Release( handle ) == 0 );

	handle = cache->FindMDL( "models/missing.mdl" );
	CHECK( cache->GetStudioHdr( handle ) && cache->IsErrorModel( handle ) );
	CHECK( cache->Release( handle ) == 0 );
}

static void TestSoundEmitterSystem( CreateInterfaceFn factory )
{
	HMODULE module = LoadLibraryA( "soundemittersystem.dll" );
	CHECK( module );
	auto create = (CreateInterfaceFn)GetProcAddress( module, "CreateInterface" );
	CHECK( create );
	auto *emitter = (ISoundEmitterSystemBase *)create( SOUNDEMITTERSYSTEM_INTERFACE_VERSION, NULL );
	CHECK( emitter && emitter->Connect( factory ) && emitter->Init() == INIT_OK );

	// A listen server and its client share the same manifest and map overrides.
	CHECK( emitter->ModInit() && emitter->ModInit() && emitter->GetSoundCount() == 1 );
	CSoundParameters params;
	CHECK( emitter->GetActorGender( "models/probe.mdl" ) == GENDER_FEMALE );
	CHECK( emitter->GetParametersForSound( "Probe", params, GENDER_FEMALE ) );
	CHECK( !strcmp( params.soundname, "vo/female/probe.wav" ) && params.delay_msec == 125 );
	emitter->AddSoundOverrides( "maps/test_level_sounds.txt" );
	emitter->AddSoundOverrides( "maps/test_level_sounds.txt" );
	CHECK( emitter->GetParametersForSound( "Probe", params, GENDER_NONE ) );
	CHECK( !strcmp( params.soundname, "override.wav" ) && params.delay_msec == 0 );
	emitter->ClearSoundOverrides();
	emitter->ModShutdown();
	CHECK( emitter->GetParametersForSound( "Probe", params, GENDER_MALE ) );
	CHECK( !strcmp( params.soundname, "vo/male/probe.wav" ) );
	emitter->ModShutdown();
	CHECK( emitter->GetSoundCount() == 0 );
	emitter->Shutdown();
	emitter->Disconnect();
	FreeLibrary( module );
}

static void TestSceneFileCache( CreateInterfaceFn factory )
{
	HMODULE module = LoadLibraryA( "scenefilecache.dll" );
	CHECK( module );
	auto create = (CreateInterfaceFn)GetProcAddress( module, "CreateInterface" );
	CHECK( create );
	auto *cache = (ISceneFileCache *)create( SCENE_FILE_CACHE_INTERFACE_VERSION, NULL );
	CHECK( cache && cache->Connect( factory ) && cache->Init() == INIT_OK );

	SceneCachedData_t info;
	const char *scene = "Scenes/Probe.vcd";
	CHECK( !cache->GetSceneBufferSize( "scenes/missing.vcd" ) );
	CHECK( cache->GetSceneCachedData( scene, &info ) && info.msecs == 500 && info.numSounds == 1 );
	CHECK( !strcmp( cache->GetSceneString( cache->GetSceneCachedSound( info.sceneId, 0 ) ), "Probe" ) );
	byte data[13];
	CHECK( cache->GetSceneBufferSize( scene ) == sizeof( data ) );
	CHECK( cache->GetSceneData( scene, data, 4 ) && !memcmp( data, "bvcd", 4 ) );
	CHECK( cache->GetSceneData( scene, data, sizeof( data ) ) && !memcmp( data, "bvcd\x04", 5 ) );
	cache->Reload();
	CHECK( cache->GetSceneBufferSize( "scenes\\probe.vcd" ) == sizeof( data ) );
	cache->Shutdown();
	CHECK( !cache->GetSceneBufferSize( scene ) );
	cache->Disconnect();
	FreeLibrary( module );
}

static void TestGameEvents( CreateInterfaceFn factory )
{
	HMODULE dll = LoadLibraryA( "bin\\real_engine.dll" );
	CHECK( dll );
	auto engineFactory = (CreateInterfaceFn)GetProcAddress( dll, "CreateInterface" );
	CHECK( engineFactory );
	auto *dedicated = (IDedicatedServerAPI *)engineFactory( VENGINE_HLDS_API_VERSION, NULL );
	CHECK( dedicated && dedicated->QueryInterface( VENGINE_HLDS_API_VERSION ) == dedicated );
	CHECK( dedicated->QueryInterface( VENGINE_HLDS_API_VERSION_001 ) );
	auto *engine = (IEngineAPI *)engineFactory( VENGINE_LAUNCHER_API_VERSION, NULL );
	CHECK( engine && engine->Connect( factory ) );
	auto *events = (IGameEventManager2 *)engineFactory( INTERFACEVERSION_GAMEEVENTSMANAGER2, NULL );
	auto *old = (IGameEventManager *)engineFactory( INTERFACEVERSION_GAMEEVENTSMANAGER, NULL );
	CHECK( events && old && events->LoadEventsFromFile( "resource/gameevents.res" ) == 2 );
	CHECK( old->GetEventNumber() == 2 && old->GetEvent( "probe" ) && old->GetEventTableCRC() );

	struct Listener : IGameEventListener2
	{
		int calls = 0;
		void FireGameEvent( IGameEvent *event ) override
		{
			CHECK( event->GetInt( "number" ) == -42 && event->GetBool( "flag" ) );
			CHECK( !strcmp( event->GetString( "text" ), "event" ) );
			++calls;
		}
	} client, server;
	struct Legacy : IGameEventListener
	{
		int calls = 0;
		void FireGameEvent( KeyValues *event ) override { CHECK( event ); ++calls; }
		void GameEventsUpdated() override {}
		bool IsLocalListener() override { return true; }
	} legacy;
	CHECK( events->AddListener( &server, "probe", true ) );
	CHECK( old->AddListener( &legacy, "probe" ) );
	CHECK( events->AddListener( &client, "probe", false ) && events->FindListener( &client, "probe" ) );
	IGameEvent *event = events->CreateEvent( "probe" );
	CHECK( event && !event->IsLocal() && event->IsReliable() );
	event->SetInt( "number", -42 );
	event->SetBool( "flag", true );
	event->SetString( "text", "event" );
	IGameEvent *copy = events->DuplicateEvent( event );
	CHECK( copy );
	event->SetInt( "number", 0 );
	events->FreeEvent( event );
	CHECK( events->FireEvent( copy, true ) && server.calls == 1 && legacy.calls == 1 && !client.calls );

	event = events->CreateEvent( "wide", true );
	CHECK( event && event->IsLocal() );
	event->SetInt( "number", -42 );
	event->SetBool( "flag", true );
	event->SetString( "text", "event" );
	unsigned int data[64] = {};
	bf_write writer( data, sizeof( data ) );
	CHECK( events->SerializeEvent( event, &writer ) && ( data[0] & 511 ) == 300 );
	CHECK( writer.GetNumBitsWritten() == 9 + 16 + 1 + 6 * 8 );
	events->FreeEvent( event );
	bf_read reader( data, sizeof( data ), writer.GetNumBitsWritten() );
	CHECK( events->AddListener( &client, "wide", false ) );
	CHECK( events->FireEventClientSide( events->UnserializeEvent( &reader ) ) );
	CHECK( client.calls == 1 && server.calls == 1 && legacy.calls == 1 );
	events->RemoveListener( &client );
	events->RemoveListener( &server );
	old->RemoveListener( &legacy );
	CHECK( !events->FindListener( &client, "wide" ) );
	events->Reset();
	CHECK( old->GetEventNumber() == 0 && !old->GetEventTableCRC() );
	engine->Disconnect();
	FreeLibrary( dll );
}

static void TestFileSystem017( IFileSystem *fs, CreateInterfaceFn factory, const char *baseDir )
{
	auto *legacy = (IFileSystem009 *)factory( FILESYSTEM_INTERFACE_VERSION_009, NULL );
	CHECK( legacy && factory( BASEFILESYSTEM_INTERFACE_VERSION_003, NULL ) == static_cast<IBaseFileSystem003 *>( legacy ) );
	CHECK( legacy->Size( "source.bin", "TEST" ) == 6 && legacy->QueryInterface( FILESYSTEM_INTERFACE_VERSION ) == fs );
	char path[MAX_PATH], relative[MAX_PATH];
	CHECK( fs->RelativePathToFullPath( "source.bin", "TEST", path, sizeof( path ) ) );
	CHECK( fs->FullPathToRelativePathEx( path, "TEST", relative, sizeof( relative ) ) && !strcmp( relative, "source.bin" ) );
	CHECK( fs->GetSearchPath( "TEST", false, NULL, 0 ) == fs->GetSearchPath( "TEST", false, path, sizeof( path ) ) );
	CHECK( !_strnicmp( path, baseDir, strlen( baseDir ) ) );
	FileNameHandle_t name = fs->FindOrAddFileName( "dir/File.bin" );
	CHECK( name && fs->FindFileName( "DIR\\file.bin" ) == name );
	CHECK( fs->GetPathIndex( name ) == fs->GetPathIndex( fs->FindOrAddFileName( "dir/other" ) ) );
	CHECK( fs->String( name, path, sizeof( path ) ) && !strcmp( path, "dir\\file.bin" ) );
	void *buf = relative;
	CHECK( fs->ReadFileEx( "source.bin", "TEST", &buf, true, false, 4, 2 ) == 3 && !strcmp( relative, "cde" ) );
	FileFindHandle_t find;
	CHECK( fs->FindFirstEx( "source.*", "TEST", &find ) );
	fs->FindClose( find );
	fs->MarkPathIDByRequestOnly( "TEST", true );
	CHECK( !fs->FindFirstEx( "source.bin", "MISSING", &find ) );
	fs->MarkPathIDByRequestOnly( "TEST", false );
	FileHandle_t file = fs->OpenEx( "source.bin", "rb", FSOPEN_FORCE_TRACK_CRC, "TEST" );
	CHECK( file && fs->Tell( file ) == 0 );
	fs->Close( file );
	CRC32_t crc;
	CHECK( fs->CheckCachedFileCRC( "TEST", "source.bin", &crc ) == k_eFileCRCStatus_GotCRC && crc == 0x4b8e39ef );
	CUnverifiedCRCFile entry;
	CHECK( fs->GetUnverifiedCRCFiles( &entry, 1 ) == 1 && entry.m_CRC == crc );
	CHECK( !fs->GetUnverifiedCRCFiles( &entry, 1 ) );
	fs->BeginMapAccess();
	fs->LoadCompiledKeyValues( IFileSystem::TYPE_VMT, "probe.vkv" );
	fs->SetupPreloadData();
	CHECK( fs->ExtractRootKeyName( IFileSystem::TYPE_VMT, relative, sizeof( relative ), "compiled.vmt", "TEST" ) );
	CHECK( !strcmp( relative, "Compiled" ) );
	CHECK( fs->ExtractRootKeyName( IFileSystem::TYPE_VMT, relative, sizeof( relative ), "scripts/probe.txt", "TEST" ) );
	CHECK( !strcmp( relative, "Probe" ) );
	fs->EndMapAccess();
}

static void TestFileSystem( CreateInterfaceFn factory, const char *baseDir )
{
	auto *fs = (IFileSystem *)factory( FILESYSTEM_INTERFACE_VERSION, NULL );
	CHECK( fs && factory( BASEFILESYSTEM_INTERFACE_VERSION, NULL ) == static_cast<IBaseFileSystem *>( fs ) );
	fs->AddSearchPath( baseDir, "TEST" );
	TestMDLCache( factory );
	fs->AddSearchPath( baseDir, "GAME", PATH_ADD_TO_HEAD );
	TestGameEvents( factory );
	TestSoundEmitterSystem( factory );
	TestSceneFileCache( factory );
	fs->RemoveSearchPath( baseDir, "GAME" );

	CUtlBuffer src, dst;
	src.Put( "abcdef", 6 );
	CHECK( fs->WriteFile( "source.bin", "TEST", src ) );
	TestFileSystem017( fs, factory, baseDir );
	CHECK( fs->ReadFile( "source.bin", "TEST", dst, 3, 2 ) );
	CHECK( dst.TellPut() == 3 && !memcmp( dst.Base(), "cde", 3 ) );

	char *path = NULL;
	FileHandle_t file = fs->OpenEx( "source.bin", "rb", FSOPEN_UNBUFFERED, "TEST", &path );
	CHECK( file && path && strstr( path, "source.bin" ) );
	Plat_Free( path );
	void *buffer = fs->AllocOptimalReadBuffer( file );
	CHECK( buffer && fs->ReadEx( buffer, 5, 6, file ) == 0 );
	CHECK( fs->ReadEx( buffer, 6, 6, file ) == 6 && !memcmp( buffer, "abcdef", 6 ) );
	fs->FreeOptimalReadBuffer( buffer );
	fs->Close( file );

	bool sync = CommandLine()->FindParm( "-noasync" ) != 0;
	FileAsyncRequest_t request;
	request.pszFilename = "source.bin";
	request.pszPathID = "TEST";
	request.nOffset = 2;
	request.flags = FSASYNC_FLAGS_NULLTERMINATE | FSASYNC_FLAGS_ALLOCNOFREE;
	DWORD thread = 0;
	request.pContext = &thread;
	request.pfnCallback = []( const FileAsyncRequest_t &req, int bytes, FSAsyncStatus_t result ) {
		CHECK( result == FSASYNC_OK && bytes == 4 && !strcmp( (char *)req.pData, "cdef" ) );
		*(DWORD *)req.pContext = GetCurrentThreadId();
	};
	FSAsyncControl_t job;
	CHECK( fs->AsyncRead( request, &job ) == FSASYNC_OK );
	for ( int i = 0; i < 5000 && fs->AsyncStatus( job ) != FSASYNC_OK; ++i )
		Sleep( 1 );
	CHECK( fs->AsyncStatus( job ) == FSASYNC_OK && thread && ( thread == GetCurrentThreadId() ) == sync );
	int size;
	CHECK( fs->AsyncGetResult( job, &buffer, &size ) == FSASYNC_OK && size == 4 && buffer );
	fs->FreeOptimalReadBuffer( buffer );
	fs->AsyncRelease( job );

	request.flags = 0;
	request.pfnCallback = NULL;
	request.nBytes = 2;
	char data[2];
	request.pData = data;
	CHECK( fs->AsyncBeginRead( request.pszFilename, &request.hSpecificAsyncFile ) == FSASYNC_OK );
	for ( int offset = 2; offset >= 0; offset -= 2 )
	{
		request.nOffset = offset;
		CHECK( fs->AsyncRead( request, &job ) == FSASYNC_OK );
		CHECK( fs->AsyncFinish( job ) == FSASYNC_OK && !memcmp( data, "abcdef" + offset, 2 ) );
		fs->AsyncRelease( job );
	}
	FileAsyncRequest_t requests[24];
	FSAsyncControl_t jobs[24];
	char parts[24][2];
	for ( int i = 0; i < 24; ++i )
	{
		requests[i] = request;
		if ( i & 1 )
		{
			requests[i].pszFilename = "packed.bin";
			requests[i].hSpecificAsyncFile = FS_INVALID_ASYNC_FILE;
		}
		requests[i].nOffset = i % 5;
		requests[i].pData = parts[i];
	}
	CHECK( fs->AsyncReadMultiple( requests, 24, jobs ) == FSASYNC_OK );
	fs->AsyncFinishAll();
	for ( int i = 0; i < 24; ++i )
	{
		CHECK( fs->AsyncStatus( jobs[i] ) == FSASYNC_OK && !memcmp( parts[i], "abcdef" + i % 5, 2 ) );
		fs->AsyncRelease( jobs[i] );
	}
	fs->AsyncEndRead( request.hSpecificAsyncFile );
	request.hSpecificAsyncFile = FS_INVALID_ASYNC_FILE;

	fs->AsyncSuspend();
	CHECK( fs->AsyncRead( request, &job ) == FSASYNC_OK );
	if ( !sync )
	{
		CHECK( fs->AsyncStatus( job ) == FSASYNC_STATUS_PENDING );
		CHECK( fs->AsyncAbort( job ) == FSASYNC_STATUS_ABORTED );
	}
	fs->AsyncRelease( job );
	CHECK( fs->AsyncWrite( "//TEST/result.bin", "a", 1, false ) == FSASYNC_OK );
	CHECK( fs->AsyncAppend( "//TEST/result.bin", "b", 1, false ) == FSASYNC_OK );
	CHECK( fs->AsyncAppendFile( "//TEST/result.bin", "//TEST/source.bin" ) == FSASYNC_OK );
	fs->AsyncFinishAllWrites();
	fs->AsyncResume();
	CUtlBuffer result;
	CHECK( fs->ReadFile( "result.bin", "TEST", result ) );
	CHECK( result.TellPut() == 8 && !memcmp( result.Base(), "ababcdef", 8 ) );
	file = fs->OpenEx( "packed.bin", "rb", 0, "TEST", &path );
	CHECK( file && path && strstr( path, "zip0.zip" ) );
	Plat_Free( path );
	fs->Close( file );
	CUtlBuffer empty;
	CHECK( fs->ReadFile( "empty.bin", "TEST", empty ) && !empty.TellPut() );
	fs->RemoveFile( "source.bin", "TEST" );
	fs->RemoveFile( "result.bin", "TEST" );
	fs->RemoveSearchPath( baseDir, "TEST" );
	fs->AsyncSuspend(); // Shutdown must also stop suspended workers.
}

static void TestDataCache( CreateInterfaceFn factory )
{
	auto *cache = (IDataCache *)factory( DATACACHE_INTERFACE_VERSION, NULL );
	CHECK( cache );
	class TestClient : public CDefaultDataCacheClient
	{
	public:
		bool HandleCacheNotification( const DataCacheNotification_t &notification ) override
		{
			CHECK( notification.type == DC_FLUSH_DISCARD );
			discarded = notification.clientId;
			return true;
		}
		DataCacheClientID_t discarded = 0;
	} client;
	auto *section = cache->AddSection( &client, "LauncherTest", DataCacheLimits_t(), true );
	CHECK( section && cache->FindSection( "LauncherTest" ) == section );

	int data = 42;
	DataCacheHandle_t handle;
	CHECK( section->Add( 1, &data, sizeof( data ), &handle ) );
	CHECK( section->Find( 1 ) == handle && section->Lock( handle ) == &data );
	DataCacheHandle_t unlocked;
	CHECK( section->Add( 2, &data, sizeof( data ), &unlocked ) );
	CHECK( section->Flush() == sizeof( data ) && client.discarded == 2 );
	CHECK( section->Find( 2 ) == DC_INVALID_HANDLE );
	CHECK( section->GetLockCount( handle ) == 1 );
	CHECK( section->Add( 2, &data, sizeof( data ), &unlocked ) );
	CHECK( section->Find( 2 ) == unlocked && section->Remove( unlocked ) == DC_OK );
	section->Unlock( handle );
	const void *removed = NULL;
	CHECK( section->Remove( handle, &removed ) == DC_OK && removed == &data );
	CHECK( section->Find( 1 ) == DC_INVALID_HANDLE );
	cache->RemoveSection( section );
	CHECK( !cache->FindSection( "LauncherTest" ) );
}

static void CountJob( LONG *count )
{
	InterlockedIncrement( count );
}

static void TestThreadPool()
{
	IThreadPool *pool = CreateThreadPool();
	CHECK( pool && pool->Start( ThreadPoolStartParams_t( false, 2 ) ) );
	CHECK( pool->NumThreads() == 2 );
	LONG count = 0;
	CJob *jobs[32];
	for ( auto &job : jobs )
		job = pool->QueueCall( CountJob, &count );
	for ( auto *job : jobs )
	{
		CHECK( job && job->AccessEvent()->Wait( 5000 ) && job->Executed() );
		job->Release();
	}
	CHECK( count == 32 && pool->Stop() && pool->NumThreads() == 0 );
	DestroyThreadPool( pool );
}

static void TestPhysics( CreateInterfaceFn factory )
{
	auto *physics = (IPhysics *)factory( VPHYSICS_INTERFACE_VERSION, NULL );
	CHECK( physics && factory( VPHYSICS_COLLISION_INTERFACE_VERSION, NULL ) );
	CHECK( factory( VPHYSICS_SURFACEPROPS_INTERFACE_VERSION, NULL ) );

	int a, b, c;
	auto *hash = physics->CreateObjectPairHash();
	CHECK( hash );
	hash->AddObjectPair( &a, &b );
	hash->AddObjectPair( &b, &a );
	hash->AddObjectPair( &a, &c );
	hash->AddObjectPair( &b, &c );
	CHECK( hash->GetPairCountForObject( &a ) == 2 );
	void *other;
	CHECK( hash->GetPairListForObject( &a, 1, &other ) == 1 && ( other == &b || other == &c ) );
	hash->RemoveAllPairsForObject( &a );
	CHECK( !hash->IsObjectInHash( &a ) && hash->IsObjectPairInHash( &c, &b ) );
	hash->RemoveObjectPair( &c, &b );
	CHECK( !hash->IsObjectInHash( &b ) && !hash->IsObjectInHash( &c ) );
	physics->DestroyObjectPairHash( hash );

	CHECK( !physics->FindOrCreateCollisionSet( 0, 32 ) );
	CHECK( !physics->FindOrCreateCollisionSet( 1, 33 ) );
	auto *set = physics->FindOrCreateCollisionSet( 1, 32 );
	CHECK( set && physics->FindCollisionSet( 1 ) == set && !set->ShouldCollide( 0, 31 ) );
	set->EnableCollisions( 0, 31 );
	CHECK( physics->FindOrCreateCollisionSet( 1, 32 )->ShouldCollide( 31, 0 ) );
	set->DisableCollisions( 31, 0 );
	CHECK( !set->ShouldCollide( 0, 31 ) );
	physics->DestroyAllCollisionSets();
	CHECK( !physics->FindCollisionSet( 1 ) );
}

class TestEngine : public IEngineAPI, public IEngineAPI002, public IEngineAPI001
{
public:
	bool Connect( CreateInterfaceFn factory ) override
	{
		if ( GetEnvironmentVariableA( "TEST_002", NULL, 0 ) )
			CHECK( factory( "VENGINE_LAUNCHER_API_VERSION002", NULL ) == static_cast<IEngineAPI002 *>( this ) );
		else
			CHECK( factory( "VENGINE_LAUNCHER_API_VERSION004", NULL ) == static_cast<IEngineAPI *>( this ) );
		CHECK( !m_factory );
		CHECK( factory( INPUTSYSTEM_INTERFACE_VERSION, NULL ) );
		auto *avi = (IAvi *)factory( AVI_INTERFACE_VERSION, NULL );
		auto *bik = (IBik *)factory( BIK_INTERFACE_VERSION, NULL );
		CHECK( avi && avi->QueryInterface( AVI_INTERFACE_VERSION ) == avi );
		CHECK( bik && bik->QueryInterface( BIK_INTERFACE_VERSION ) == bik );
		auto *surface = (vgui::ISurface *)factory( VGUI_SURFACE_INTERFACE_VERSION, NULL );
		CHECK( surface && surface->QueryInterface( MAT_SYSTEM_SURFACE_INTERFACE_VERSION ) == factory( MAT_SYSTEM_SURFACE_INTERFACE_VERSION, NULL ) );
		CHECK( factory( VGUI_IVGUI_INTERFACE_VERSION, NULL ) );
		CHECK( factory( MATERIALSYSTEM_HARDWARECONFIG_INTERFACE_VERSION, NULL ) );
		CHECK( factory( SHADER_DEVICE_MGR_INTERFACE_VERSION, NULL ) );
		CHECK( factory( SHADER_DEVICE_INTERFACE_VERSION, NULL ) );
		const char *shaderAPI = CommandLine()->FindParm( "-noshaderapi" ) ? "shaderapiempty.dll" :
			CommandLine()->FindParm( "-vulkan" ) ? "shaderapivulkan.dll" :
			CommandLine()->FindParm( "-dx12" ) ? "shaderapidx12.dll" : "shaderapidx9.dll";
		CHECK( GetModuleHandleA( shaderAPI ) );
		fprintf( stderr, "[Connect]" );
		if ( GetEnvironmentVariableA( "TEST_CONNECT_FAIL", NULL, 0 ) )
			return false;
		m_factory = factory;
		return true;
	}
	void SetStartupInfo( StartupInfo_t &info ) override
	{
		CHECK( m_factory && info.m_pInstance && info.m_pBaseDirectory );
		CHECK( info.m_pParentAppSystemGroup );
		CHECK( !_stricmp( info.m_pInitialGame, "hl2" ) );
		CHECK( !_stricmp( info.m_pInitialMod, CommandLine()->ParmValue( "-game", "hl2" ) ) );
		CHECK( info.m_bTextMode == ( CommandLine()->CheckParm( "-textmode" ) != NULL ) );
		if ( CommandLine()->CheckParm( "-low" ) )
			CHECK( GetPriorityClass( GetCurrentProcess() ) == IDLE_PRIORITY_CLASS );
		else if ( CommandLine()->CheckParm( "-high" ) )
			CHECK( GetPriorityClass( GetCurrentProcess() ) == HIGH_PRIORITY_CLASS );
		m_info = info;
		fprintf( stderr, "[SetStartupInfo]" );
	}
	void SetStartupInfo( StartupInfo002_t &info ) override
	{
		CHECK( m_factory && info.m_pInstance && info.m_pBaseDirectory );
		m_info = { info.m_pInstance, info.m_pBaseDirectory };
		fprintf( stderr, "[SetStartupInfo]" );
	}
	InitReturnVal_t Init() override
	{
		CHECK( m_info.m_pInstance );
		if ( GetEnvironmentVariableA( "TEST_FILESYSTEM", NULL, 0 ) )
			TestFileSystem( m_factory, m_info.m_pBaseDirectory );
		TestDataCache( m_factory );
		TestThreadPool();
		TestPhysics( m_factory );
		auto *surface = (IMatSystemSurface *)m_factory( MAT_SYSTEM_SURFACE_INTERFACE_VERSION, NULL );
		auto *input = (vgui::IInputInternal *)m_factory( VGUI_INPUTINTERNAL_INTERFACE_VERSION, NULL );
		auto *vguiSystem = (vgui::IVGui *)m_factory( VGUI_IVGUI_INTERFACE_VERSION, NULL );
		CHECK( surface && surface->GetEmbeddedPanel() && input && vguiSystem );
		InputEvent_t move = { IE_AnalogValueChanged, 0, MOUSE_XY, 42, 17 };
		CHECK( surface->HandleInputEvent( move ) );
		// Switching contexts drains the queue without painting panels in this headless test.
		vgui::HContext context = vguiSystem->CreateContext();
		vguiSystem->ActivateContext( context );
		vguiSystem->DestroyContext( context );
		int x, y;
		input->GetCursorPosition( x, y );
		CHECK( x == 42 && y == 17 );
		IShaderDeviceMgr *mgr = (IShaderDeviceMgr*)m_factory( SHADER_DEVICE_MGR_INTERFACE_VERSION, NULL );
		IShaderDevice *device = (IShaderDevice*)m_factory( SHADER_DEVICE_INTERFACE_VERSION, NULL );
		if ( !CommandLine()->FindParm( "-noshaderapi" ) )
		{
			int adapter = device->GetCurrentAdapter();
			CHECK( adapter >= 0 && adapter < mgr->GetAdapterCount() );
			MaterialAdapterInfo_t info;
			mgr->GetAdapterInfo( adapter, info );
			CHECK( info.m_pDriverName[0] && mgr->GetModeCount( adapter ) > 0 );
			int level = CommandLine()->ParmValue( "-maxdxlevel", 0 );
			if ( level )
			{
				auto *caps = (IMaterialSystemHardwareConfig*)m_factory( MATERIALSYSTEM_HARDWARECONFIG_INTERFACE_VERSION, NULL );
				CHECK( info.m_nMaxDXSupportLevel == level && caps->GetDXSupportLevel() == level );
				CHECK( caps->SupportsVertexAndPixelShaders() == ( level >= 80 ) );
				CHECK( caps->SupportsPixelShaders_1_4() == ( level >= 81 ) );
				CHECK( caps->SupportsPixelShaders_2_0() == ( level >= 90 ) );
				CHECK( caps->NumPixelShaderConstants() == ( level >= 90 ? 32 : level >= 80 ? 8 : 0 ) );
				if ( level < 80 )
					CHECK( !caps->MaxUserClipPlanes() && caps->UseFastClipping() );
			}
			ShaderDisplayMode_t mode;
			mgr->GetCurrentModeInfo( &mode, adapter );
			CHECK( mode.m_nWidth > 0 && mode.m_nHeight > 0 );
		}
		if ( GetEnvironmentVariableA( "TEST_AUTOCONFIG", NULL, 0 ) )
		{
			IMaterialSystem *materials = (IMaterialSystem*)m_factory( MATERIAL_SYSTEM_INTERFACE_VERSION, NULL );
			CHECK( materials );
			materials->ModInit();
			const MaterialSystem_Config_t &config = materials->GetCurrentConfigForVideoCard();
			CHECK( m_factory( MATERIALSYSTEM_CONFIG_VERSION, NULL ) == &config );
			MaterialAdapterInfo_t info;
			mgr->GetAdapterInfo( device->GetCurrentAdapter(), info );
			uint maxDXLevel, recommendedDXLevel;
			materials->GetDXLevelDefaults( maxDXLevel, recommendedDXLevel );
			CHECK( maxDXLevel == 90 && recommendedDXLevel == ( info.m_VendorID == 0x10de ? 81 : 90 ) );
			CHECK( config.dxSupportLevel == ( CommandLine()->FindParm( "-dxlevel" ) ? maxDXLevel : recommendedDXLevel ) );
			CHECK( config.m_VideoMode.m_Width == 800 && config.m_VideoMode.m_Height == 600 );
			CHECK( config.skipMipLevels == 1 && !config.UseSpecular() && !config.nFullbright );
			MaterialSystem_Config001_t *legacy = (MaterialSystem_Config001_t*)m_factory( MATERIALSYSTEM_CONFIG_VERSION_001, NULL );
			CHECK( legacy && legacy->skipMipLevels == 1 && !legacy->bShowSpecular );
			CHECK( legacy->m_DepthBias_Decal == -262144.0f && legacy->m_SlopeScaleDepthBias_Decal == -0.5f );
			MaterialSystem_Config_t overrideConfig = config;
			overrideConfig.dxSupportLevel = 98;
			materials->OverrideConfig( overrideConfig, false );
			CHECK( config.dxSupportLevel == maxDXLevel && legacy->dxSupportLevel == maxDXLevel );
			if ( GetEnvironmentVariableA( "TEST_DX9", NULL, 0 ) )
			{
				int adapter = device->GetCurrentAdapter();
				HWND window = CreateWindowExA( WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, "STATIC", "", WS_POPUP | WS_DISABLED, -30000, -30000,
					640, 480, NULL, NULL, NULL, NULL );
				CHECK( window );
				TestInputSystem( (IInputSystem *)m_factory( INPUTSYSTEM_INTERFACE_VERSION, NULL ), window );
				materials->AddModeChangeCallBack( OnModeChange );

				ShaderDeviceInfo_t mode;
				mgr->GetCurrentModeInfo( &mode.m_DisplayMode, adapter );
				mode.m_bWindowed = true;
				mode.m_nDXLevel = 90;
				++mode.m_DisplayMode.m_nWidth;
				CHECK( !mgr->SetMode( window, adapter, mode ) );
				mode.m_DisplayMode.m_nWidth = 640;
				mode.m_DisplayMode.m_nHeight = 480;
				CHECK( mgr->SetMode( window, adapter, mode ) );
				CHECK( modeChanges == 1 && device->IsUsingGraphics() && device->StencilBufferBits() > 0 );
				device->Present();

				device->ReleaseResources();
				device->ReacquireResources();
				device->Present();

				mode.m_DisplayMode.m_nWidth = 512;
				mode.m_DisplayMode.m_nHeight = 384;
				CHECK( mgr->SetMode( window, adapter, mode ) );
				int w, h;
				device->GetBackBufferDimensions( w, h );
				CHECK( modeChanges == 2 && w == 512 && h == 384 );
				device->Present();

				// A resize while minimized must wait for device recovery.
				ShowWindow( window, SW_SHOWMINNOACTIVE );
				CHECK( IsIconic( window ) );
				device->Present();
				mode.m_DisplayMode.m_nWidth = 640;
				mode.m_DisplayMode.m_nHeight = 480;
				CHECK( mgr->SetMode( window, adapter, mode ) );
				CHECK( modeChanges == 2 );
				ShowWindow( window, SW_SHOWNOACTIVATE );
				ShowWindow( window, SW_HIDE );
				CHECK( !IsIconic( window ) );
				device->Present();
				device->GetBackBufferDimensions( w, h );
				CHECK( modeChanges == 3 && w == 640 && h == 480 );
				device->Present();

				MaterialSystem_Config_t video = config;
				video.dxSupportLevel = 81;
				video.m_VideoMode.m_Width = 512;
				video.m_VideoMode.m_Height = 384;
				video.m_VideoMode.m_Format = mode.m_DisplayMode.m_Format;
				video.SetFlag( MATSYS_VIDCFG_FLAGS_WINDOWED, true );
				CHECK( materials->SetMode( window, video ) );
				device->Present();
				device->GetBackBufferDimensions( w, h );
				CHECK( modeChanges == 4 && w == 512 && h == 384 );

				// OverrideConfig defers DX9 mode changes to Present.
				video.m_VideoMode.m_Width = 640;
				video.m_VideoMode.m_Height = 480;
				materials->OverrideConfig( video, false );
				CHECK( modeChanges == 4 );
				device->Present();
				device->GetBackBufferDimensions( w, h );
				CHECK( modeChanges == 5 && w == 640 && h == 480 );
				materials->OverrideConfig( video, false );
				device->Present();
				CHECK( modeChanges == 5 );

				materials->RemoveModeChangeCallBack( OnModeChange );
				video.m_VideoMode.m_Width = 512;
				video.m_VideoMode.m_Height = 384;
				materials->OverrideConfig( video, false );
				device->Present();
				device->GetBackBufferDimensions( w, h );
				CHECK( modeChanges == 5 && w == 512 && h == 384 );
				DestroyWindow( window );
			}
			materials->ModShutdown();
		}
		fprintf( stderr, "[Init]" );
		if ( GetEnvironmentVariableA( "TEST_INIT_RESTART", NULL, 0 ) && CommandLine()->FindParm( "-windowed" ) )
			return (InitReturnVal_t)INIT_RESTART;
		return GetEnvironmentVariableA( "TEST_INIT_FAIL", NULL, 0 ) ? INIT_FAILED : INIT_OK;
	}
	void *QueryInterface( const char * ) override { return NULL; }
	int Run() override
	{
		fprintf( stderr, "[Run]" );
		bool restart = CheckCommand( m_info.m_pBaseDirectory );
		if ( GetEnvironmentVariableA( "TEST_002", NULL, 0 ) )
			return restart ? 1 : 0;
		return restart ? RUN_RESTART : RUN_OK;
	}
	void SetEngineWindow( void * ) override {}
	void PostConsoleCommand( const char * ) override {}
	bool IsRunningSimulation() const override { return false; }
	void ActivateSimulation( bool ) override {}
	void SetMap( const char * ) override {}
	void Shutdown() override { fprintf( stderr, "[Shutdown]" ); }
	void Disconnect() override
	{
		CHECK( m_factory );
		m_factory = NULL;
		fprintf( stderr, "[Disconnect]" );
	}
	bool Run( void *, char *baseDir, CreateInterfaceFn factory ) override
	{
		CHECK( factory( "VENGINE_LAUNCHER_API_VERSION001", NULL ) == static_cast<IEngineAPI001 *>( this ) );
		CHECK( !m_factory );
		CHECK( GetModuleHandleA( "materialsystem.dll" ) && !GetModuleHandleA( "shaderapivulkan.dll" ) );
		fprintf( stderr, "[Legacy]" );
		return CheckCommand( baseDir );
	}

private:
	StartupInfo_t m_info = {};
	CreateInterfaceFn m_factory = NULL;
	bool CheckCommand( const char *baseDir )
	{
		ICommandLine *cmd = CommandLine();
		char cwd[MAX_PATH];
		CHECK( GetCurrentDirectoryA( MAX_PATH, cwd ) && !_stricmp( baseDir, cwd ) );
		char project[MAX_PATH], expected[MAX_PATH];
		CHECK( GetEnvironmentVariableA( "VProject", project, sizeof( project ) ) );
		CHECK( GetFullPathNameA( "my mod", sizeof( expected ), expected, NULL ) );
		CHECK( !_stricmp( project, expected ) );
		CHECK( !_stricmp( cmd->ParmValue( "-defaultgamedir", "" ), "hl2" ) );
		CHECK( !_stricmp( cmd->ParmValue( "-game", "" ), "my mod" ) );
		CHECK( !_stricmp( cmd->ParmValue( "+map", "" ), "test" ) );
		if ( GetEnvironmentVariableA( "TEST_DX9", NULL, 0 ) )
			CHECK( GetModuleHandleA( "shaderapidx9.dll" ) );
		else
			CHECK( cmd->FindParm( "-vulkan" ) || cmd->FindParm( "-dx12" ) );
		int count = 0;
		for ( int i = 1; i < cmd->ParmCount(); ++i )
			if ( !_stricmp( cmd->GetParm( i ), "-game" ) ) ++count;
		CHECK( count == 1 );

		// The launcher consumes -windowed before calling us a second time.
		return cmd->FindParm( "-windowed" ) != 0;
	}
};

extern "C" __declspec(dllexport) void *CreateInterface( const char *name, int *status )
{
	static TestEngine engine;
	static TestCvarQuery query;
	void *result = NULL;
	if ( !GetEnvironmentVariableA( "TEST_NO_ENGINE", NULL, 0 ) )
	{
		if ( !GetEnvironmentVariableA( "TEST_LEGACY", NULL, 0 ) )
		{
			if ( !strcmp( name, CVAR_QUERY_INTERFACE_VERSION ) )
				result = &query;
			if ( !strcmp( name, "VENGINE_LAUNCHER_API_VERSION004" ) && !GetEnvironmentVariableA( "TEST_002", NULL, 0 ) )
				result = static_cast<IEngineAPI *>( &engine );
			if ( !strcmp( name, "VENGINE_LAUNCHER_API_VERSION002" ) )
				result = static_cast<IEngineAPI002 *>( &engine );
		}
		if ( !strcmp( name, "VENGINE_LAUNCHER_API_VERSION001" ) )
			result = static_cast<IEngineAPI001 *>( &engine );
	}
	// When substituted for vgui2.dll, provide only the advertised interface.
	// The real MatSurface must reject it because IPanel is missing.
	if ( !strcmp( name, VGUI_IVGUI_INTERFACE_VERSION ) && GetEnvironmentVariableA( "TEST_INCOMPLETE_VGUI", NULL, 0 ) )
		result = &engine;
	if ( status ) *status = result ? IFACE_OK : IFACE_FAILED;
	return result;
}
