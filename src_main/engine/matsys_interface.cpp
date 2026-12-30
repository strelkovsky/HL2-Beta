//====== Copyright © 1996-2003, Valve Corporation, All rights reserved. =======
//
// Purpose: loads and unloads main matsystem dll and interface
//
//=============================================================================

#include "materialsystem/imaterialsystemhardwareconfig.h"
#include "sys.h"
#include "materialsystem/materialsystem_config.h"
#include "materialsystem/imaterialsystemstats.h"
#include "materialsystem/imesh.h"
#include "tier0/dbg.h"
#include "sys_dll.h"
#include "ivideomode.h"
#include "conprint.h"
#include "host.h"
#include "glquake.h"
#include "cmodel_engine.h"
#include "gl_model_private.h"
#include "view.h"
#include "gl_matsysiface.h"
#include "gl_cvars.h"
#include "gl_lightmap.h"
#include "lightcache.h"
#include "vstdlib/random.h"
#include "gl_texture.h"
#include "vstdlib/ICommandLine.h"
#include "iregistry.h"
#include "icvar.h"

// Start the frame count at one so stuff gets updated the first frame
int                     r_framecount = 1;               // used for dlight + lightstyle push checking
int     d_lightstylevalue[256];

IMaterialSystem *materialSystemInterface = NULL;
IMaterialSystemStats *materialSystemStatsInterface = 0;
MatSortArray_t *g_pWorldStatic = NULL;
int g_pFirstMatSort[MAX_MAT_SORT_GROUPS];

const MaterialSystem_Config_t *g_pMaterialSystemConfig = NULL;

static CSysModule			*g_MaterialsDLL = NULL;
bool g_LostVideoMemory = false;

IMaterial*	g_materialEmpty;	// purple checkerboard for missing textures

void ReleaseMaterialSystemObjects();
void RestoreMaterialSystemObjects();

ConVar mat_specular(  "mat_specular", "1" );
ConVar mat_softwarelighting( "mat_softwarelighting", "0" );
ConVar mat_showbadnormals( "mat_showbadnormals", "0" );
ConVar mat_trilinear( "mat_trilinear", "0" );
ConVar mat_bilinear( "mat_bilinear", "0" );

void WorldStaticMeshCreate( void );
void WorldStaticMeshDestroy( void );
ConVar mat_norendering( "mat_norendering", "0" );

ConVar	r_norefresh( "r_norefresh","0");
ConVar	r_speeds( "r_speeds","0");
ConVar	r_speedsquiet( "r_speedsquiet","0", FCVAR_ARCHIVE );
ConVar	r_lightmapcolorscale( "r_lightmapcolorscale","1");
ConVar	r_decals( "r_decals","4096");
ConVar	mp_decals( "mp_decals","300", FCVAR_ARCHIVE);
ConVar	r_lightmap( "r_lightmap","-1");
ConVar	r_lightstyle( "r_lightstyle","-1");
ConVar	r_dynamic( "r_dynamic","1");

ConVar	mat_drawflat( "mat_drawflat","0", FCVAR_CHEAT);
ConVar	mat_fullbright( "mat_fullbright","0", FCVAR_CHEAT );
ConVar	mat_reversedepth( "mat_reversedepth", "0" );
ConVar	mat_polyoffset(  "mat_polyoffset", "4", FCVAR_ARCHIVE );
ConVar	mat_overbright(  "mat_overbright", "2" );
ConVar	mat_wireframe(  "mat_wireframe", "0", FCVAR_CHEAT );
ConVar	mat_luxels(  "mat_luxels", "0" );
ConVar	mat_showlightmappage(  "mat_showlightmappage", "-1" );
ConVar	mat_lightmapsonly( "mat_lightmapsonly", "0" );
ConVar	mat_normals(  "mat_normals", "0" );
ConVar	mat_bumpbasis(  "mat_bumpbasis", "0" );
ConVar	mat_leafvis(  "mat_leafvis", "0" );
ConVar	mat_envmapsize(  "mat_envmapsize", "128" );
ConVar  mat_envmaptgasize( "mat_envmaptgasize", "32.0" );
ConVar  mat_levelflush( "mat_levelflush", "1" );

ConVar		v_gamma( "gamma", "2.2" );
ConVar		v_brightness( "brightness", "0" );
ConVar		v_texgamma( "texgamma", "2.2" );

static ConVar mat_monitorgamma( "mat_monitorgamma", "2.2", FCVAR_ARCHIVE, "monitor gamma (typically 2.2 for CRT and 1.7 for LCD)", true, 1.6f, true, 2.6f  );

MaterialSystem_SortInfo_t *materialSortInfoArray = 0;
int g_NumMaterialSortBins;
static bool s_bConfigLightingChanged = false;


//-----------------------------------------------------------------------------
// return true if lightmaps need to be redownloaded
//-----------------------------------------------------------------------------
bool MaterialConfigLightingChanged()
{
	return s_bConfigLightingChanged;
}

void ClearMaterialConfigLightingChanged()
{
	s_bConfigLightingChanged = false;
}

static const char *s_pRegistryConVars[] =
{
	"mat_forceaniso",
	"mat_picmip",
//	"mat_dxlevel",
	"mat_trilinear",
	"mat_vsync",
	"mat_forcehardwaresync",
	"mat_parallaxmap",
	"mat_reducefillrate",
	"r_shadowrendertotexture",
	"r_rootlod",
#ifndef _X360
	"r_waterforceexpensive",
#endif
	"r_waterforcereflectentities",
	"mat_antialias",
	"mat_aaquality",
	"mat_specular",
	"mat_bumpmap",
	"mat_hdr_level",
	"mat_colorcorrection",

	// NOTE: Empty string must always be last!
	""
};

//-----------------------------------------------------------------------------
// Reads convars from the registry
//-----------------------------------------------------------------------------
static void ReadMaterialSystemConfigFromRegistry( MaterialSystem_Config_t &config )
{
#ifndef SWDS

#define READ_VIDCFG_ENTRY(name,entry) \
	if( registry->ReadInt( name, -1 ) != -1 ) \
	{ \
		entry = registry->ReadInt( name, 0 ); \
	} \

	READ_VIDCFG_ENTRY( "ScreenWidth", config.m_VideoMode.m_Width );
	READ_VIDCFG_ENTRY( "ScreenHeight", config.m_VideoMode.m_Height );
	config.SetFlag( MATSYS_VIDCFG_FLAGS_WINDOWED, registry->ReadInt( "ScreenWindowed", 0 ) != 0 );

	// Special case...
	const char *szMonitorGamma = registry->ReadString( "ScreenMonitorGamma", "2.2" );
	if ( szMonitorGamma && strlen(szMonitorGamma) > 0 )
	{
		float flMonitorGamma = atof( szMonitorGamma );
		// temp, to make sure people with gamma values saved in the old format don't max out
		if (flMonitorGamma > 3.0f)
		{
			flMonitorGamma = 2.2f;
		}
		mat_monitorgamma.SetValue( flMonitorGamma );
		config.m_fMonitorGamma = mat_monitorgamma.GetFloat();
	}

	for ( int i = 0; s_pRegistryConVars[i][0]; ++i )
	{
		int nValue = registry->ReadInt( s_pRegistryConVars[i], 0x80000000 );
		if ( nValue == 0x80000000 )
			continue;

		ConVarRef conVar( s_pRegistryConVars[i], true );
		if ( conVar.IsValid() )
		{
			conVar.SetValue( nValue );
		}
	}

	int nValue = registry->ReadInt( "DXLevel_V1", -1 );
	if ( nValue != -1 )
	{
		ConVarRef conVar( "mat_dxlevel" );
		if ( conVar.IsValid() )
		{
			conVar.SetValue( nValue );
		}
	}

	nValue = registry->ReadInt( "MotionBlur", -1 );
	if ( nValue != -1 )
	{
		ConVarRef conVar( "mat_motion_blur_enabled" );
		if ( conVar.IsValid() )
		{
			conVar.SetValue( nValue );
			config.m_bMotionBlur = registry->ReadInt( "MotionBlur", 0 ) != 0;
		}
	}

	nValue = registry->ReadInt( "ShadowDepthTexture", -1 );
	if ( nValue != -1 )
	{
		ConVarRef conVar( "r_flashlightdepthtexture" );
		if ( conVar.IsValid() )
		{
			conVar.SetValue( nValue );
			config.m_bShadowDepthTexture = registry->ReadInt( "ShadowDepthTexture", 0 ) != 0;
		}
	}

#undef READ_VIDCFG_ENTRY
#endif
}

//-----------------------------------------------------------------------------
// Writes convars into the registry
//-----------------------------------------------------------------------------
static void WriteMaterialSystemConfigToRegistry( const MaterialSystem_Config_t &config )
{
#ifndef SWDS

#define WRITE_VIDCFG_ENTRY(name,entry) \
	registry->WriteInt( name, entry )

	WRITE_VIDCFG_ENTRY( "ScreenWidth", config.m_VideoMode.m_Width );
	WRITE_VIDCFG_ENTRY( "ScreenHeight", config.m_VideoMode.m_Height );
	WRITE_VIDCFG_ENTRY( "ScreenWindowed", config.Windowed() );
	WRITE_VIDCFG_ENTRY( "ScreenMSAA", config.m_nAASamples );
	WRITE_VIDCFG_ENTRY( "ScreenMSAAQuality", config.m_nAAQuality );
	WRITE_VIDCFG_ENTRY( "MotionBlur", config.m_bMotionBlur ? 1 : 0 );
	WRITE_VIDCFG_ENTRY( "ShadowDepthTexture", config.m_bShadowDepthTexture ? 1 : 0 );

	// Registry only stores ints, so divide/multiply by 100 when reading/writing.
	registry->WriteString( "ScreenMonitorGamma", mat_monitorgamma.GetString() );

	for ( int i = 0; s_pRegistryConVars[i][0]; ++i )
	{
		ConVarRef conVar( s_pRegistryConVars[i], true );
		if ( !conVar.IsValid() )
			continue;

		registry->WriteInt( s_pRegistryConVars[i], conVar.GetInt() );
	}

#undef WRITE_VIDCFG_ENTRY
#endif
}

//-----------------------------------------------------------------------------
// Override config with command line params
//-----------------------------------------------------------------------------
static void OverrideMaterialSystemConfigFromCommandLine( MaterialSystem_Config_t &config )
{
	// Apply +mat_* overrides before creating the device.
	for ( int i = 0; g_pCVar && s_pRegistryConVars[i][0]; ++i )
	{
		const char *pValue = g_pCVar->GetCommandLineValue( s_pRegistryConVars[i] );
		if ( pValue )
		{
			ConVarRef conVar( s_pRegistryConVars[i], true );
			if ( conVar.IsValid() )
				conVar.SetValue( pValue );
		}
	}

	if ( CommandLine()->FindParm( "-dxlevel" ) )
	{
		config.dxSupportLevel = CommandLine()->ParmValue( "-dxlevel", config.dxSupportLevel );

		// hack, mat_dxlevel is a special case, since it's saved in the registry
		// but has a special different command-line override
		// we need to re-apply the cvar
		ConVarRef conVar( "mat_dxlevel" );
		if ( conVar.IsValid() )
		{
			conVar.SetValue( config.dxSupportLevel );
		}
	}

	// Check for windowed mode command line override
	if ( g_bTextMode || CommandLine()->FindParm( "-sw" ) ||
		CommandLine()->FindParm( "-startwindowed" ) ||
		CommandLine()->FindParm( "-windowed" ) ||
		CommandLine()->FindParm( "-window" ) )
	{
		config.SetFlag( MATSYS_VIDCFG_FLAGS_WINDOWED, true );
	}
	// Check for fullscreen override
	else if ( CommandLine()->FindParm( "-full" ) ||	CommandLine()->FindParm( "-fullscreen" ) )
	{
		config.SetFlag( MATSYS_VIDCFG_FLAGS_WINDOWED, false );
	}

	// Get width and height
	if ( CommandLine()->FindParm( "-width" ) || CommandLine()->FindParm( "-w" ) )
	{
		config.m_VideoMode.m_Width = CommandLine()->ParmValue( "-width", config.m_VideoMode.m_Width );
		config.m_VideoMode.m_Width = CommandLine()->ParmValue( "-w", config.m_VideoMode.m_Width );
		if( !( CommandLine()->FindParm( "-height" ) || CommandLine()->FindParm( "-h" ) ) )
		{
			config.m_VideoMode.m_Height = ( config.m_VideoMode.m_Width * 3 ) / 4;
		}
	}
	if ( CommandLine()->FindParm( "-height" ) || CommandLine()->FindParm( "-h" ) )
	{
		config.m_VideoMode.m_Height = CommandLine()->ParmValue( "-height", config.m_VideoMode.m_Height );
		config.m_VideoMode.m_Height = CommandLine()->ParmValue( "-h", config.m_VideoMode.m_Height );
	}

	if ( CommandLine()->FindParm( "-resizing" ) )
	{
		config.SetFlag( MATSYS_VIDCFG_FLAGS_RESIZING, CommandLine()->CheckParm( "-resizing" ) ? true : false );
	}

	if ( CommandLine()->FindParm( "-mat_vsync" ) )
	{
		int vsync = CommandLine()->ParmValue( "-mat_vsync", 1 );
		config.SetFlag( MATSYS_VIDCFG_FLAGS_NO_WAIT_FOR_VSYNC, vsync == 0 );
	}

	if ( CommandLine()->FindParm( "-mat_novsync" ) )
		config.SetFlag( MATSYS_VIDCFG_FLAGS_NO_WAIT_FOR_VSYNC, true );

	config.m_nAASamples = CommandLine()->ParmValue( "-mat_antialias", config.m_nAASamples );
	config.m_nAAQuality = CommandLine()->ParmValue( "-mat_aaquality", config.m_nAAQuality );

	// safe mode
	if ( CommandLine()->FindParm( "-safe" ) )
	{
		config.SetFlag( MATSYS_VIDCFG_FLAGS_WINDOWED, true );
		config.m_VideoMode.m_Width = 640;
		config.m_VideoMode.m_Height = 480;
		config.m_VideoMode.m_RefreshRate = 0;
		config.m_nAASamples = 0;
		config.m_nAAQuality = 0;
	}

	if ( CommandLine()->FindParm( "-mat_vsync" ) || CommandLine()->FindParm( "-mat_novsync" ) )
		ConVarRef( "mat_vsync" ).SetValue( config.WaitForVSync() );
	if ( CommandLine()->FindParm( "-mat_antialias" ) || CommandLine()->FindParm( "-safe" ) )
		ConVarRef( "mat_antialias" ).SetValue( config.m_nAASamples );
	if ( CommandLine()->FindParm( "-mat_aaquality" ) || CommandLine()->FindParm( "-safe" ) )
		ConVarRef( "mat_aaquality" ).SetValue( config.m_nAAQuality );
}


//-----------------------------------------------------------------------------
// Updates the material system config
//-----------------------------------------------------------------------------
void OverrideMaterialSystemConfig( MaterialSystem_Config_t &config )
{
	// enable/disable flashlight support based on mod (user can also set this explicitly)
	// FIXME: this is only here because dxsupport_override.cfg is currently broken
	ConVarRef mat_supportflashlight( "mat_supportflashlight" );
	if ( mat_supportflashlight.GetInt() == -1 )
	{
		const char *gameName = CommandLine()->ParmValue( "-game", "hl2" );
		if ( !Q_stricmp( gameName, "portal" ) ||
			 !Q_stricmp( gameName, "tf" ) )
		{
			mat_supportflashlight.SetValue( false );
		}
		else
		{
			mat_supportflashlight.SetValue( true );
		}
	}
	config.m_bSupportFlashlight = mat_supportflashlight.GetBool();

	// apply the settings in the material system
	bool bLightmapsNeedReloading = materialSystemInterface->OverrideConfig( config, false );
	if ( bLightmapsNeedReloading )
	{
		s_bConfigLightingChanged = true;
	}
}

#define AUTOCONFIG_VERSION 1

//-----------------------------------------------------------------------------
// Purpose: Initializes configuration
//-----------------------------------------------------------------------------
void InitMaterialSystemConfig( bool bInEditMode )
{
	// get the default config for the current card as a starting point.
	g_pMaterialSystemConfig = &materialSystemInterface->GetCurrentConfigForVideoCard();
	if ( !g_pMaterialSystemConfig )
	{
		Sys_Error( "Could not get the material system config record!" );
	}
	if ( bInEditMode )
		return;

	MaterialSystem_Config_t config = *g_pMaterialSystemConfig;

#if !defined(SWDS)
	// see if they've changed video card, or have no settings present
	MaterialAdapterInfo_t driverInfo;
	materialSystemInterface->GetDisplayAdapterInfo( materialSystemInterface->GetCurrentAdapter(), driverInfo );

	// see if the user has changed video cards or dx levels
	uint currentVendorID = registry->ReadInt( "VendorID", -1 );
	uint currentDeviceID = registry->ReadInt( "DeviceID", -1 );

	uint autoConfigVersion = registry->ReadInt( "AutoConfigVersion", -1 );

	if ( autoConfigVersion != AUTOCONFIG_VERSION )
	{
		uint max_dxlevel, recommended_dxlevel;
		materialSystemInterface->GetDXLevelDefaults( max_dxlevel, recommended_dxlevel );
		uint currentDXLevel = registry->ReadInt( "DXLevel_V1", -1 );
		if ((max_dxlevel != recommended_dxlevel) && (currentDXLevel != recommended_dxlevel))
		{
			ConVarRef conVar( "mat_dxlevel" );
			if ( conVar.IsValid() )
			{
				conVar.SetValue( (int)recommended_dxlevel );
			}
		}
	}

	if ( driverInfo.m_VendorID == currentVendorID &&
		 driverInfo.m_DeviceID == currentDeviceID &&
		 !CommandLine()->FindParm( "-autoconfig" ) &&
		 !CommandLine()->FindParm( "-dxlevel" ))
	{
		// the stored configuration looks like it will be valid, load it in
		ReadMaterialSystemConfigFromRegistry( config );
	}
#endif

	OverrideMaterialSystemConfigFromCommandLine( config );
	OverrideMaterialSystemConfig( config );
	UpdateMaterialSystemConfig();

	// Don't smack registry if dxlevel is overridden
	if ( !CommandLine()->FindParm( "-dxlevel" ) && !CommandLine()->FindParm( "-safe" ) )
	{
		WriteMaterialSystemConfigToRegistry( *g_pMaterialSystemConfig );
#if !defined(SWDS)
		registry->WriteInt( "AutoConfigVersion", AUTOCONFIG_VERSION );
		registry->WriteInt( "VendorID", driverInfo.m_VendorID );
		registry->WriteInt( "DeviceID", driverInfo.m_DeviceID );
		registry->WriteInt( "DXLevel_V1", g_pMaterialSystemConfig->dxSupportLevel );
#endif
	}
}


//-----------------------------------------------------------------------------
// Updates the material system config
//-----------------------------------------------------------------------------
void UpdateMaterialSystemConfig( void )
{
	if ( host_state.worldmodel && !host_state.worldmodel->brush.lightdata )
	{
		mat_fullbright.SetValue( 1 );
	}

	// apply the settings in the material system
	bool bLightmapsNeedReloading = materialSystemInterface->UpdateConfig( false );
	if ( bLightmapsNeedReloading )
	{
		s_bConfigLightingChanged = true;
	}
}

//-----------------------------------------------------------------------------
// Purpose: Dumps the specified config info to the console
//-----------------------------------------------------------------------------
void PrintMaterialSystemConfig( const MaterialSystem_Config_t &config )
{
	Warning( "width: %d\n", config.m_VideoMode.m_Width );
	Warning( "height: %d\n", config.m_VideoMode.m_Height );
	Warning( "m_nForceAnisotropicLevel: %d\n", config.m_nForceAnisotropicLevel );
	Warning( "aasamples: %d\n", config.m_nAASamples );
	Warning( "aaquality: %d\n", config.m_nAAQuality );

	Warning( "skipMipLevels: %d\n", config.skipMipLevels );
	Warning( "dxSupportLevel: %d\n", config.dxSupportLevel );
	Warning( "monitorGamma: %f\n", config.m_fMonitorGamma );
	Warning( "MATSYS_VIDCFG_FLAGS_WINDOWED: %s\n", ( config.m_Flags & MATSYS_VIDCFG_FLAGS_WINDOWED ) ? "true" : "false" );
	Warning( "MATSYS_VIDCFG_FLAGS_FORCE_TRILINEAR: %s\n", ( config.m_Flags & MATSYS_VIDCFG_FLAGS_FORCE_TRILINEAR ) ? "true" : "false" );
	Warning( "MATSYS_VIDCFG_FLAGS_FORCE_HWSYNC: %s\n", ( config.m_Flags & MATSYS_VIDCFG_FLAGS_FORCE_HWSYNC ) ? "true" : "false" );
	Warning( "MATSYS_VIDCFG_FLAGS_DISABLE_SPECULAR: %s\n", ( config.m_Flags & MATSYS_VIDCFG_FLAGS_DISABLE_SPECULAR ) ? "true" : "false" );
	Warning( "MATSYS_VIDCFG_FLAGS_ENABLE_PARALLAX_MAPPING: %s\n", ( config.m_Flags & MATSYS_VIDCFG_FLAGS_ENABLE_PARALLAX_MAPPING ) ? "true" : "false" );
	Warning( "MATSYS_VIDCFG_FLAGS_USE_Z_PREFILL: %s\n", ( config.m_Flags & MATSYS_VIDCFG_FLAGS_USE_Z_PREFILL ) ? "true" : "false" );
	Warning( "MATSYS_VIDCFG_FLAGS_REDUCE_FILLRATE: %s\n", ( config.m_Flags & MATSYS_VIDCFG_FLAGS_REDUCE_FILLRATE ) ? "true" : "false" );
	Warning( "r_shadowrendertotexture: %s\n", ConVarRef( "r_shadowrendertotexture" ).GetInt() ? "true" : "false" );
	Warning( "motionblur: %s\n", config.m_bMotionBlur ? "true" : "false" );
	Warning( "shadowdepthtexture: %s\n", config.m_bShadowDepthTexture ? "true" : "false" );
#ifndef _X360
	Warning( "r_waterforceexpensive: %s\n", ConVarRef( "r_waterforceexpensive" ).GetInt() ? "true" : "false" );
#endif
	Warning( "r_waterforcereflectentities: %s\n", ConVarRef( "r_waterforcereflectentities" ).GetInt() ? "true" : "false" );
}

CON_COMMAND( mat_configcurrent, "show the current video control panel config for the material system" )
{
	const MaterialSystem_Config_t &config = materialSystemInterface->GetCurrentConfigForVideoCard();
	PrintMaterialSystemConfig( config );
}

#if !defined(SWDS)
CON_COMMAND( mat_setvideomode, "sets the width, height, windowed state of the material system" )
{
	if ( !videomode || args.ArgC() != 4 )
		return;

	int nWidth = Q_atoi( args[1] );
	int nHeight = Q_atoi( args[2] );
	bool bWindowed = Q_atoi( args[3] ) > 0 ? true : false;

	videomode->SetMode( nWidth, nHeight, bWindowed );
}
#endif

CON_COMMAND( mat_savechanges, "saves current video configuration to the registry" )
{
	// if the user has got to the point where they can adjust and apply video changes, then we can clear safe mode
	CommandLine()->RemoveParm( "-safe" );

	// write out config
	UpdateMaterialSystemConfig();
	if ( !CommandLine()->FindParm( "-dxlevel" ) )
	{
		WriteMaterialSystemConfigToRegistry( *g_pMaterialSystemConfig );
	}
}

//-----------------------------------------------------------------------------
// A console command to debug materials
//-----------------------------------------------------------------------------

void Cmd_MatDebug_f (void)
{
	if (Cmd_Argc() != 2)
	{
		Con_Printf ("usage: mat_debug [ <material name> ]\n");
		return;
	}

	materialSystemInterface->ToggleDebugMaterial( Cmd_Argv(1) );
}

//-----------------------------------------------------------------------------
// A console command to suppress materials
//-----------------------------------------------------------------------------

void Cmd_MatSuppress_f (void)
{
	if (Cmd_Argc() != 2)
	{
		Con_Printf ("usage: mat_suppress [ <material name> ]\n");
		return;
	}

	materialSystemInterface->ToggleSuppressMaterial( Cmd_Argv(1) );
}


//-----------------------------------------------------------------------------
// Purpose: Make the debug system materials
//-----------------------------------------------------------------------------
static void InitDebugMaterials( void )
{
	g_materialEmpty = GL_LoadMaterial( "debug/debugempty" );
#ifndef SWDS
	g_materialWireframe = GL_LoadMaterial( "debug/debugwireframe" );
	g_materialTranslucentSingleColor = GL_LoadMaterial( "debug/debugtranslucentsinglecolor" );
	g_materialTranslucentVertexColor = GL_LoadMaterial( "debug/debugtranslucentvertexcolor" );
	g_materialWorldWireframe = GL_LoadMaterial( "debug/debugworldwireframe" );
	g_materialWorldWireframeZBuffer = GL_LoadMaterial( "debug/debugworldwireframezbuffer" );

	g_materialBrushWireframe = GL_LoadMaterial( "debug/debugbrushwireframe" );
	g_materialDecalWireframe = GL_LoadMaterial( "debug/debugdecalwireframe" );
	g_materialDebugLightmap = GL_LoadMaterial( "debug/debuglightmap" );
	g_materialDebugLightmapZBuffer = GL_LoadMaterial( "debug/debuglightmapzbuffer" );
	g_materialDebugLuxels = GL_LoadMaterial( "debug/debugluxels" );

	g_materialLeafVisWireframe = GL_LoadMaterial( "debug/debugleafviswireframe" );
	g_materialVolumetricFog = GL_LoadMaterial( "engine/volumetricfog" );
	g_pMaterialWireframeVertexColor = GL_LoadMaterial( "debug/debugwireframevertexcolor" );
	g_pMaterialWireframeVertexColorIgnoreZ = GL_LoadMaterial( "debug/debugwireframevertexcolorignorez" );
	g_pMaterialLightSprite = GL_LoadMaterial( "engine/lightsprite" );
	g_pMaterialShadowBuild = GL_LoadMaterial( "engine/shadowbuild" );
	g_pMaterialMRMWireframe = GL_LoadMaterial( "debug/debugmrmwireframe" );

	g_pMaterialWriteZ = GL_LoadMaterial( "engine/writez" );
#endif
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
static void ShutdownDebugMaterials( void )
{
	GL_UnloadMaterial( g_materialEmpty );
#ifndef SWDS
	GL_UnloadMaterial( g_pMaterialLightSprite );
	GL_UnloadMaterial( g_pMaterialWireframeVertexColor );
	GL_UnloadMaterial( g_pMaterialWireframeVertexColorIgnoreZ );
	GL_UnloadMaterial( g_materialVolumetricFog );
	GL_UnloadMaterial( g_materialLeafVisWireframe );

	GL_UnloadMaterial( g_materialDebugLuxels );
	GL_UnloadMaterial( g_materialDebugLightmapZBuffer );
	GL_UnloadMaterial( g_materialDebugLightmap );
	GL_UnloadMaterial( g_materialDecalWireframe );
	GL_UnloadMaterial( g_materialBrushWireframe );

	GL_UnloadMaterial( g_materialWorldWireframeZBuffer );
	GL_UnloadMaterial( g_materialWorldWireframe );
	GL_UnloadMaterial( g_materialTranslucentSingleColor );
	GL_UnloadMaterial( g_materialTranslucentVertexColor );
	GL_UnloadMaterial( g_materialWireframe );
	GL_UnloadMaterial( g_pMaterialShadowBuild );
	GL_UnloadMaterial( g_pMaterialMRMWireframe );
	GL_UnloadMaterial( g_pMaterialWriteZ );
#endif
}

//-----------------------------------------------------------------------------
// A console command to spew out driver information
//-----------------------------------------------------------------------------

void Cmd_MatInfo_f (void)
{
	materialSystemInterface->SpewDriverInfo();
}

void InitMaterialSystem( void )
{
	materialSystemInterface->AddReleaseFunc( ReleaseMaterialSystemObjects );
	materialSystemInterface->AddRestoreFunc( RestoreMaterialSystemObjects );

	UpdateMaterialSystemConfig();

	InitDebugMaterials();
#ifndef SWDS
	DispInfo_InitMaterialSystem();
#endif

#ifdef BENCHMARK
	if ( g_pMaterialSystemHardwareConfig->GetDXSupportLevel() < 80 )
	{
		Error( "dx6 and dx7 hardware not supported by this benchmark!" );
	}
#endif
}

void ShutdownMaterialSystem( void )
{
	ShutdownDebugMaterials();
#ifndef SWDS
	DispInfo_ShutdownMaterialSystem();
#endif
}

//-----------------------------------------------------------------------------
// Methods to restore, release material system objects
//-----------------------------------------------------------------------------

void ReleaseMaterialSystemObjects()
{
#ifndef SWDS
	DispInfo_ReleaseMaterialSystemObjects( host_state.worldmodel );
#endif
	modelloader->Studio_ReleaseModels();
#ifndef SWDS
	WorldStaticMeshDestroy();
#endif
	g_LostVideoMemory = true;
}

void RestoreMaterialSystemObjects()
{
	g_LostVideoMemory = false;

	modelloader->Studio_RestoreModels();

	// R_NewMap creates displacements and lightmaps after the world model exists.
	if (host_state.worldmodel && modelloader->Map_GetRenderInfoAllocated())
	{
		modelloader->Map_LoadDisplacements( host_state.worldmodel, true );
#ifndef SWDS
		WorldStaticMeshCreate();
		// Gotta recreate the lightmaps
		R_RedownloadAllLightmaps( vec3_origin );
		materialSystemInterface->FlushLightmaps();

		// Need to re-figure out the env_cubemaps, so blow away the lightcache.
		R_StudioInitLightingCache();
#endif
	}
}

bool TangentSpaceSurfaceSetup( int surfID, Vector &tVect )
{
	Vector sVect;
	VectorCopy( MSurf_TexInfo( surfID )->textureVecsTexelsPerWorldUnits[0].AsVector3D(), sVect );
	VectorCopy( MSurf_TexInfo( surfID )->textureVecsTexelsPerWorldUnits[1].AsVector3D(), tVect );
	VectorNormalize( sVect );
	VectorNormalize( tVect );
	Vector tmpVect;
	CrossProduct( sVect, tVect, tmpVect );
	// Make sure that the tangent space works if textures are mapped "backwards".
	if( DotProduct( MSurf_Plane( surfID ).normal, tmpVect ) > 0.0f )
	{
		return true;
	}
	return false;
}

void TangentSpaceComputeBasis( Vector& tangent, Vector& binormal, const Vector& normal, const Vector& tVect, bool negateTangent )
{
	// tangent x binormal = normal
	// tangent = sVect
	// binormal = tVect
	CrossProduct( normal, tVect, tangent );
	VectorNormalize( tangent );
	CrossProduct( tangent, normal, binormal );
	VectorNormalize( binormal );

	if( negateTangent )
	{
		VectorScale( tangent, -1.0f, tangent );
	}
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void MaterialSystem_DestroySortinfo( void )
{
	if ( materialSortInfoArray )
	{
#ifndef SWDS
		WorldStaticMeshDestroy();
#endif

		delete[] materialSortInfoArray;
		materialSortInfoArray = NULL;
	}
}


#ifndef SWDS

// scale a byte, saturating at [0,255]
static byte SaturatedScale( byte color, float scale )
{
	scale *= color;
	if ( scale > 255 )
		scale = 255;
	else if ( scale < 0 )
		scale = 0;

	return (byte)(int)(scale + 0.5f);
}

static void RandomColor( int key, byte flatColor[4], float overbright )
{
	static byte flatcolors[256*3];
	static bool firsttime = true;
	
	if ( firsttime )
	{
		firsttime = false;

		for (int i = 0; i < 256 * 3; i += 3) 
		{
			Vector color;
			color[0] = RandomFloat( 0.0f, 1.0f );
			color[1] = RandomFloat( 0.0f, 1.0f );
			color[2] = RandomFloat( 0.0f, 1.0f );
			if( color[0] == 0.0f && color[1] == 0.0f && color[2] == 0.0f )
			{
				color[0] = 1.0f;
			}
			VectorNormalize(color);
			flatcolors[i+0] = SaturatedScale( 255, color[0] );
			flatcolors[i+1] = SaturatedScale( 255, color[1] );
			flatcolors[i+2] = SaturatedScale( 255, color[2] );
		}
	}

	key = (key & 255) * 3;
	if ( overbright != 0 )
	{
		overbright = 1.0f/overbright;
	}
	else
	{
		overbright = 1.0f;
	}

	flatColor[0] = SaturatedScale(flatcolors[key+0], overbright);
	flatColor[1] = SaturatedScale(flatcolors[key+1], overbright);
	flatColor[2] = SaturatedScale(flatcolors[key+2], overbright);
}


//-----------------------------------------------------------------------------
// Purpose: Build a vertex buffer for this face
// Input  : *pWorld - world model base
//			*surf - surf to add to the mesh
//			overbright - overbright factor (for colors)
//			&builder - mesh that holds the vertex buffer
//-----------------------------------------------------------------------------
void BuildMSurfaceVertexArrays( model_t *pWorld, int surfID, float overbright, 
							   CMeshBuilder &builder )
{
	SurfaceCtx_t ctx;
	SurfSetupSurfaceContext( ctx, surfID );

	byte flatColor[4];

	Vector tVect;
	bool negate = false;
	if ( MSurf_Flags( surfID ) & SURFDRAW_TANGENTSPACE )
	{
		negate = TangentSpaceSurfaceSetup( surfID, tVect );
	}

	for ( int i = 0; i < MSurf_VertCount( surfID ); i++ )
	{
		int vertIndex = pWorld->brush.vertindices[MSurf_FirstVertIndex( surfID ) + i];

		// world-space vertex
		Vector& vec = pWorld->brush.vertexes[vertIndex].position;

		// output to mesh
		builder.Position3fv( vec.Base() );

		Vector2D uv;
		SurfComputeTextureCoordinate( ctx, surfID, vec, uv );
		builder.TexCoord2fv( 0, uv.Base() );

		// garymct: normalized (within space of surface) lightmap texture coordinates
		SurfComputeLightmapCoordinate( ctx, surfID, vec, uv );
		builder.TexCoord2fv( 1, uv.Base() );

		if ( MSurf_Flags( surfID ) & SURFDRAW_BUMPLIGHT )
		{
			// bump maps appear left to right in lightmap page memory, calculate 
			// the offset for the width of a single map. The pixel shader will use 
			// this to compute the actual texture coordinates
			builder.TexCoord2f( 2, ctx.m_BumpSTexCoordOffset, 0.0f );
		}

		Vector& normal = pWorld->brush.vertnormals[ pWorld->brush.vertnormalindices[MSurf_FirstVertNormal( surfID ) + i] ];
		builder.Normal3fv( normal.Base() );

		if ( MSurf_Flags( surfID ) & SURFDRAW_TANGENTSPACE )
		{
			Vector binormal, tangent;
			TangentSpaceComputeBasis( tangent, binormal, normal, tVect, negate );
			builder.TangentS3fv( tangent.Base() );
			builder.TangentT3fv( binormal.Base() );
		}

		RandomColor( surfID, flatColor, overbright );
		builder.Color3ubv( flatColor );

		builder.AdvanceVertex();
	}
}


//-----------------------------------------------------------------------------
// Builds a static mesh from a list of all surfaces with the same material
//-----------------------------------------------------------------------------

static IMesh* WorldStaticMeshCreate_Helper( int surfID )
{
	if ( !IS_SURF_VALID( surfID ) )
		return 0;

	// Count the total # of verts + triangles
	int vertCount = 0;
	int triCount = 0;
	int iter;
	for ( iter = surfID; iter >= 0; iter = MSurf_TextureChain( iter ) )
	{
		vertCount += MSurf_VertCount( iter );
		triCount += MSurf_VertCount( iter ) - 2;
	}

	IMesh* pMesh = materialSystemInterface->CreateStaticMesh( MSurf_TexInfo( surfID )->material );

	// NOTE: Index count is zero because this will be a static vertex buffer!!!
	CMeshBuilder meshBuilder;
	meshBuilder.Begin( pMesh, MATERIAL_HETEROGENOUS, vertCount, 0 );

	int vertBufferIndex = 0;
	while ( IS_SURF_VALID( surfID ) )
	{
		MSurf_VertBufferIndex( surfID ) = vertBufferIndex;
		BuildMSurfaceVertexArrays( host_state.worldmodel, surfID, mat_overbright.GetFloat(), meshBuilder );
		
		vertBufferIndex += MSurf_VertCount( surfID );
		surfID = MSurf_TextureChain( surfID );
	}
	meshBuilder.End();

	return pMesh;
}


//-----------------------------------------------------------------------------
// Builds static meshes for all the world geometry
//-----------------------------------------------------------------------------
void WorldStaticMeshCreate( void )
{
	WorldStaticMeshDestroy();

	g_pWorldStatic = new MatSortArray_t[g_NumMaterialSortBins];

	// clear the arrays
	memset( g_pWorldStatic, 0, sizeof(*g_pWorldStatic) * g_NumMaterialSortBins );

	int i;
	for ( i = 0; i < g_NumMaterialSortBins; i++ )
	{
		g_pWorldStatic[i].m_Surf[0].m_nHeadSurfID = -1;
	}

	// sort the surfaces into the sort arrays
	int surfID;
	for( surfID = 0; surfID < host_state.worldmodel->brush.numsurfaces; surfID++ )
	{
		// set these flags here as they are determined by material data
		MSurf_Flags( surfID ) &= ~(SURFDRAW_DYNAMIC|SURFDRAW_TANGENTSPACE);

		// Keep this out of the static buffer
		if ( MSurf_TexInfo( surfID )->material->WillPreprocessData() )
		{
			MSurf_Flags( surfID ) |= SURFDRAW_DYNAMIC;
		}

		// do we need to compute tangent space here?
		if ( MSurf_TexInfo( surfID )->material->GetVertexFormat() & VERTEX_TANGENT_SPACE )
		{
			MSurf_Flags( surfID ) |= SURFDRAW_TANGENTSPACE;
		}
		
		// don't create vertex buffers for nodraw faces, water faces, or faces with dynamic data
		if ( (MSurf_Flags( surfID ) & (SURFDRAW_NODRAW|SURFDRAW_WATERSURFACE|SURFDRAW_DYNAMIC)) 
			|| SurfaceHasDispInfo( surfID ) )
		{
			MSurf_VertBufferIndex( surfID ) = 0xFFFF;
			continue;
		}

		// attach to head of list
		MSurf_TextureChain( surfID ) = g_pWorldStatic[MSurf_MaterialSortID( surfID )].m_Surf[0].m_nHeadSurfID;
		g_pWorldStatic[MSurf_MaterialSortID( surfID )].m_Surf[0].m_nHeadSurfID = surfID;
	}

	// iterate the arrays and create buffers
	for ( i = 0; i < g_NumMaterialSortBins; i++ )
	{
		g_pWorldStatic[i].m_pMesh = WorldStaticMeshCreate_Helper( g_pWorldStatic[i].m_Surf[0].m_nHeadSurfID );
	}
}

void WorldStaticMeshDestroy( void )
{
	if ( !g_pWorldStatic )
		return;

	// Blat out the static meshes associated with each material
	for ( int i = 0; i < g_NumMaterialSortBins; i++ )
	{
		if ( g_pWorldStatic[i].m_pMesh )
		{
			materialSystemInterface->DestroyStaticMesh( g_pWorldStatic[i].m_pMesh );
		}
	}
	delete[] g_pWorldStatic;
	g_pWorldStatic = NULL;
}


//-----------------------------------------------------------------------------
// Compute texture and lightmap coordinates
//-----------------------------------------------------------------------------

void SurfComputeTextureCoordinate( SurfaceCtx_t const& ctx, int surfID, 
									    Vector const& vec, Vector2D& uv )
{
	mtexinfo_t* pTexInfo = MSurf_TexInfo( surfID );

	// base texture coordinate
	uv.x = DotProduct (vec, pTexInfo->textureVecsTexelsPerWorldUnits[0].AsVector3D()) + 
		pTexInfo->textureVecsTexelsPerWorldUnits[0][3];
	uv.x /= pTexInfo->material->GetMappingWidth();

	uv.y = DotProduct (vec, pTexInfo->textureVecsTexelsPerWorldUnits[1].AsVector3D()) + 
		pTexInfo->textureVecsTexelsPerWorldUnits[1][3];
	uv.y /= pTexInfo->material->GetMappingHeight();
}

void SurfComputeLightmapCoordinate( SurfaceCtx_t const& ctx, int surfID, 
										 Vector const& vec, Vector2D& uv )
{
	if ( MSurf_Flags( surfID ) & SURFDRAW_NOLIGHT )
	{
		uv.x = uv.y = 0.5f;
	}
	else
	{
		mtexinfo_t* pTexInfo = MSurf_TexInfo( surfID );

		uv.x = DotProduct (vec, pTexInfo->lightmapVecsLuxelsPerWorldUnits[0].AsVector3D()) + 
			pTexInfo->lightmapVecsLuxelsPerWorldUnits[0][3];
		uv.x -= MSurf_LightmapMins( surfID )[0];
		uv.x += 0.5f;

		uv.y = DotProduct (vec, pTexInfo->lightmapVecsLuxelsPerWorldUnits[1].AsVector3D()) + 
			pTexInfo->lightmapVecsLuxelsPerWorldUnits[1][3];
		uv.y -= MSurf_LightmapMins( surfID )[1];
		uv.y += 0.5f;

		uv *= ctx.m_Scale;
		uv += ctx.m_Offset;

		assert( uv.IsValid() );
	}
}


//-----------------------------------------------------------------------------
// Compute a context necessary for creating vertex data
//-----------------------------------------------------------------------------

void SurfSetupSurfaceContext( SurfaceCtx_t& ctx, int surfID )
{
	materialSystemInterface->GetLightmapPageSize( 
		SortInfoToLightmapPage( MSurf_MaterialSortID( surfID ) ), 
		&ctx.m_LightmapPageSize[0], &ctx.m_LightmapPageSize[1] );
	ctx.m_LightmapSize[0] = ( MSurf_LightmapExtents( surfID )[0] ) + 1;
	ctx.m_LightmapSize[1] = ( MSurf_LightmapExtents( surfID )[1] ) + 1;

	ctx.m_Scale.x = 1.0f / ( float )ctx.m_LightmapPageSize[0];
	ctx.m_Scale.y = 1.0f / ( float )ctx.m_LightmapPageSize[1];

	ctx.m_Offset.x = ( float )MSurf_OffsetIntoLightmapPage( surfID )[0] * ctx.m_Scale.x;
	ctx.m_Offset.y = ( float )MSurf_OffsetIntoLightmapPage( surfID )[1] * ctx.m_Scale.y;

	ctx.m_BumpSTexCoordOffset = ( float )ctx.m_LightmapSize[0] / ( float )ctx.m_LightmapPageSize[0];
}


#endif
