// Test-only engine.dll. Exercise the real launcher without opening a game window.
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "engine_launcher_api.h"
#include "icvar.h"
#include "materialsystem/imaterialsystemhardwareconfig.h"
#include "materialsystem/materialsystem_config.h"
#include "shaderapi/IShaderDevice.h"
#include "vstdlib/icommandline.h"

#define CHECK(x) do { if ( !(x) ) { fprintf( stderr, "line %d: %s\n", __LINE__, #x ); ExitProcess( 90 ); } } while (0)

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
	if ( !strcmp( name, "VGUI_ivgui005" ) && GetEnvironmentVariableA( "TEST_INCOMPLETE_VGUI", NULL, 0 ) )
		result = &engine;
	if ( status ) *status = result ? IFACE_OK : IFACE_FAILED;
	return result;
}
