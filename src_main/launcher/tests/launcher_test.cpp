// Test-only engine.dll. Exercise the real launcher without opening a game window.
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "engine_launcher_api.h"
#include "vstdlib/icommandline.h"

#define CHECK(x) do { if ( !(x) ) { fprintf( stderr, "line %d: %s\n", __LINE__, #x ); ExitProcess( 90 ); } } while (0)

class TestEngine : public IEngineAPI, public IEngineAPI001
{
public:
	bool Connect( CreateInterfaceFn factory ) override
	{
		CHECK( factory( "VENGINE_LAUNCHER_API_VERSION002", NULL ) == static_cast<IEngineAPI *>( this ) );
		CHECK( !m_factory );
		fprintf( stderr, "[Connect]" );
		if ( GetEnvironmentVariableA( "TEST_CONNECT_FAIL", NULL, 0 ) )
			return false;
		m_factory = factory;
		return true;
	}
	void SetStartupInfo( StartupInfo_t &info ) override
	{
		CHECK( m_factory && info.m_pInstance && info.m_pBaseDirectory );
		m_info = info;
		fprintf( stderr, "[SetStartupInfo]" );
	}
	InitReturnVal_t Init() override
	{
		CHECK( m_info.m_pInstance );
		fprintf( stderr, "[Init]" );
		return GetEnvironmentVariableA( "TEST_INIT_FAIL", NULL, 0 ) ? INIT_FAILED : INIT_OK;
	}
	void *QueryInterface( const char * ) override { return NULL; }
	int Run() override
	{
		fprintf( stderr, "[Run]" );
		return CheckCommand( m_info.m_pBaseDirectory ) ? RUN_RESTART : RUN_OK;
	}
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
		CHECK( !_stricmp( cmd->ParmValue( "-defaultgamedir", "" ), "hl2" ) );
		CHECK( !_stricmp( cmd->ParmValue( "-game", "" ), "my mod" ) );
		CHECK( !_stricmp( cmd->ParmValue( "+map", "" ), "test" ) );
		CHECK( cmd->FindParm( "-vulkan" ) );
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
	void *result = NULL;
	if ( !GetEnvironmentVariableA( "TEST_NO_ENGINE", NULL, 0 ) )
	{
		if ( !strcmp( name, "VENGINE_LAUNCHER_API_VERSION002" ) && !GetEnvironmentVariableA( "TEST_LEGACY", NULL, 0 ) )
			result = static_cast<IEngineAPI *>( &engine );
		if ( !strcmp( name, "VENGINE_LAUNCHER_API_VERSION001" ) )
			result = static_cast<IEngineAPI001 *>( &engine );
	}
	// When substituted for vgui2.dll, provide only the advertised interface.
	// The real MatSurface must reject it because IPanel is missing.
	if ( !strcmp( name, "VGUI_ivgui005" ) && GetEnvironmentVariableA( "TEST_INCOMPLETE_VGUI", NULL, 0 ) )
		result = &engine;
	if ( status ) *status = result ? IFACE_OK : IFACE_FAILED;
	return result;
}
