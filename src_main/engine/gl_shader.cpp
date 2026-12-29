//=========== (C) Copyright 1999 Valve, L.L.C. All rights reserved. ===========
//
// The copyright to the contents herein is the property of Valve, L.L.C.
// The contents may be used and/or copied only with the written permission of
// Valve, L.L.C., or in accordance with the terms and conditions stipulated in
// the agreement/contract under which the contents have been supplied.
//
// $Header: $
// $NoKeywords: $
//
// Entry points to the main material system interface
//=============================================================================

#include "glquake.h"
#include "gl_shader.h"
#include "const.h"
#include "gl_cvars.h"
#include "gl_lightmap.h"
#include "decal_private.h"
#include "gl_model_private.h"
#include "gl_texture.h"
#include "r_local.h"
#include "materialproxyfactory.h"
#include "enginestats.h"
#include "editor_sendcommand.h"
#include "gl_matsysiface.h"
#include "materialsystem/materialsystem_config.h"
#include "vmodes.h"
#include "materialsystem/imaterialsystemhardwareconfig.h"
#include "vstdlib/strtools.h"
#include "filesystem.h"
#include "vid.h"
#include "sys_dll.h"
#include "vstdlib/ICommandLine.h"
#include "tier2/tier2.h"


static CMaterialProxyFactory s_MaterialProxyFactory;

// chains of surfaces sorted by shader.
static int numShaders = 0;

void LoadScriptShaderInterface( void );
void LoadScriptShaderDummyInterface( void );
static int ScriptShaderFindTexture( const char *textureName );
static void GenerateShaders( const char *fileName );
static void DrawSurface( int surfID, bool generateDebugFlatColors );
void R_Shader_DecalSurfaceDraw( void );
static void GenerateFlatColorTable( void );

static float g_floatFlatColors[256*4];

extern vrect_t	window_rect;

//-----------------------------------------------------------------------------
// Connects to other
//-----------------------------------------------------------------------------
static void Shader_ConnectOtherMatSysInterfaces( )
{
	// NOTE: The hardware config has been connected in the tier2 library
	if ( !g_pMaterialSystemHardwareConfig )
	{
		Shader_Disconnect();
		Sys_Error( "Could not get the material system hardware config interface! (2)" );
	}
	materialSystemStatsInterface = (IMaterialSystemStats*)materials->QueryInterface( MATERIAL_SYSTEM_STATS_INTERFACE_VERSION );
	if ( materialSystemStatsInterface )
		g_EngineStats.InstallClientStats( materialSystemStatsInterface );
}


//-----------------------------------------------------------------------------
// Connect to interfaces we need
//-----------------------------------------------------------------------------
bool Shader_Connect( bool bSetProxyFactory )
{
	if ( !materials )
		return false;

	materialSystemInterface = materials;
	int nAdapter = CommandLine()->ParmValue( "-adapter", 0 );
	int nModeFlags = MATERIAL_INIT_ALLOCATE_FULLSCREEN_TEXTURE;
	if ( CommandLine()->FindParm( "-ref" ) )
	{
		nModeFlags |= MATERIAL_INIT_REFERENCE_RASTERIZER;
	}

	materials->SetAdapter( nAdapter, nModeFlags );
	if ( bSetProxyFactory )
		materials->SetMaterialProxyFactory( &s_MaterialProxyFactory );

	Shader_ConnectOtherMatSysInterfaces( );
	return g_pMaterialSystemHardwareConfig != NULL;
}


//-----------------------------------------------------------------------------
// Disconnect from the material system
//-----------------------------------------------------------------------------
void Shader_Disconnect( void )
{
	if ( materialSystemStatsInterface )
		g_EngineStats.RemoveClientStats( materialSystemStatsInterface );
	materialSystemStatsInterface = NULL;
	materialSystemInterface = NULL;
}


#ifndef SWDS
void Shader_ForceDXLevelDefaults( void )
{
	int dxLevel = g_pMaterialSystemHardwareConfig->GetDXSupportLevel();
	
	if( dxLevel < 70 )
	{
		// dx6
		// turn off shadows
		extern ConVar r_shadows;
		r_shadows.SetValue( false );

		// force mat_picmip of at least 2
		if( mat_picmip.GetInt() < 2 )
		{
			mat_picmip.SetValue( 2 );
		}

		// force the fastest sound mode possible
		extern ConVar dsp_off, s_surround;
		dsp_off.SetValue( true );
		s_surround.SetValue( false );

		extern ConVar r_decals;
		// force 
		if( r_decals.GetInt() > 300 )
		{
			r_decals.SetValue( 300 );
		}
	}
}

void Shader_SetMode( void *mainWindow, bool windowed )
{
	MaterialSystem_Config_t config = *g_pMaterialSystemConfig;
	config.SetFlag( MATSYS_VIDCFG_FLAGS_WINDOWED, windowed );
	config.m_VideoMode.m_Width = vid.width;
	config.m_VideoMode.m_Height = vid.height;
	MaterialVideoMode_t displayMode;
	materialSystemInterface->GetDisplayMode( displayMode );
	config.m_VideoMode.m_Format = displayMode.m_Format;
	config.m_VideoMode.m_RefreshRate = 0;
	bool modeSet = materialSystemInterface->SetMode( mainWindow, config );
	if (!modeSet)
	{
		Sys_Error( "Unable to set mode\n" );
	}
}



void Shader_SwapBuffers( void )
{
	assert( materialSystemInterface );
	materialSystemInterface->SwapBuffers();
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : *x - 
//			*y - 
//			*width - 
//			*height - 
// Output : void VID_BeginRendering
//-----------------------------------------------------------------------------
void Shader_BeginRendering ( void )
{
	vid.width  = window_rect.width;
	vid.height = window_rect.height;
}
#endif
