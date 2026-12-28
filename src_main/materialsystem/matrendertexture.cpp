//=========== (C) Copyright 1999 Valve, L.L.C. All rights reserved. ===========
//
// The copyright to the contents herein is the property of Valve, L.L.C.
// The contents may be used and/or copied only with the written permission of
// Valve, L.L.C., or in accordance with the terms and conditions stipulated in
// the agreement/contract under which the contents have been supplied.
//
// Purpose: 
// This is where all rendertaget declaration and creation related stuff is...
//
//=============================================================================

#include "materialsystem_global.h"
#include "imageloader.h"
#include "matrendertexture.h"
#include "convar.h"
#include "IHardwareConfigInternal.h"
#include "vstdlib/icommandline.h"

//=============================================================================
//
// List of named renderable textures:
//
//  FB post-processing (refraction, etc.)
//   _rt_PowerOfTwoFB
//   _rt_FullFrameFB
//
//  Water rendering
//   _rt_WaterReflection
//   _rt_WaterRefraction
//
//  HDR post-processing
//   _rt_SmallHDR0
//   _rt_SmallHDR1
//
//  Camera render target
//   _rt_Camera
//=============================================================================

void GetPowerOfTwoRenderTargetDimensionsSmallerOrEqualToFrameBuffer( int &width, int &height )
{
	int fbWidth, fbHeight;
	MaterialSystem()->GetBackBufferDimensions( fbWidth, fbHeight );
	while( width > fbWidth )
	{
		width >>= 1;
	}
	while( height > fbHeight )
	{
		height >>= 1;
	}
}

ITexture *CreatePowerOfTwoFBTexture( )
{
	int width = 512;
	int height = 512;
	GetPowerOfTwoRenderTargetDimensionsSmallerOrEqualToFrameBuffer( width, height );
	return MaterialSystem()->CreateNamedRenderTargetTexture( "_rt_PowerOfTwoFB",
		width, height, MaterialSystem()->GetBackBufferFormat(), false );
}

ITexture *CreateFullFrameFBTexture( )
{
	int width, height;
	MaterialSystem()->GetBackBufferDimensions( width, height );

	return MaterialSystem()->CreateNamedRenderTargetTexture("_rt_FullFrameFB",
		width, height, MaterialSystem()->GetBackBufferFormat(), false );
}

// Separate full-frame input for the primary intro camera.
ITexture *CreateIntroFBTexture()
{
	int width, height;
	MaterialSystem()->GetBackBufferDimensions( width, height );
	return MaterialSystem()->CreateNamedRenderTargetTexture( "_rt_IntroFB",
		width, height, MaterialSystem()->GetBackBufferFormat(), false );
}

// hook into engine's mat_picmip convar
ConVar mat_picmip( "mat_picmip", "0" );

void GetWaterRenderTargetDimensions( int &width, int &height )
{
	int fbWidth, fbHeight;
	MaterialSystem()->GetBackBufferDimensions( fbWidth, fbHeight );
	// Vulkan samples projected UVs, so these two views need not be square.
	// Keep the Win32 color + depth allocations bounded at large resolutions.
	const char *driver = HardwareConfig()->GetShaderDLLName();
	if ( driver && !stricmp( driver, "shaderapivulkan" ) && !CommandLine()->FindParm( "-vkclassic" )
		&& fbWidth > 0 && fbHeight > 0 )
	{
		float scale = min( 1.f, min( 1920.f / fbWidth, 1080.f / fbHeight ) );
		width = max( 1, int( fbWidth * scale + 0.5f ) );
		height = max( 1, int( fbHeight * scale + 0.5f ) );
	}
	else
	{
		width = 512;
		height = 512;
	}
	int picmip = mat_picmip.GetInt();
	while( picmip > 0 && width > 1 && height > 1 )
	{
		width >>= 1;
		height >>= 1;
		picmip--;
	}

	while( width > fbWidth )
	{
		width >>= 1;
	}
	while( height > fbHeight )
	{
		height >>= 1;
	}
}

ITexture *CreateWaterReflectionTexture( )
{
	int width, height;
	GetWaterRenderTargetDimensions( width, height );
	return MaterialSystem()->CreateNamedRenderTargetTexture( "_rt_WaterReflection",
		width, height, MaterialSystem()->GetBackBufferFormat(), true );
}

ITexture *CreateWaterRefractionTexture( )
{
	int width, height;
	GetWaterRenderTargetDimensions( width, height );
	return MaterialSystem()->CreateNamedRenderTargetTexture( "_rt_WaterRefraction",
		width, height, MaterialSystem()->GetBackBufferFormat(), true );
}

ITexture *CreateCameraTexture( )
{
	int width = 256;
	int height = 256;
	GetPowerOfTwoRenderTargetDimensionsSmallerOrEqualToFrameBuffer( width, height );
	// The camera color texture is single-sampled. It needs its own compatible
	// depth surface when the main back buffer uses MSAA.
	return MaterialSystem()->CreateNamedRenderTargetTexture( "_rt_Camera",
		width, height, MaterialSystem()->GetBackBufferFormat(), true, false );
}

ITexture *CreateSmallHDR0Texture( )
{
	int width, height;
	MaterialSystem()->GetBackBufferDimensions( width, height );

	return MaterialSystem()->CreateNamedRenderTargetTexture( "_rt_SmallHDR0",
		CLAMP_BLUR_IMAGE_WIDTH( width / 4 ), CLAMP_BLUR_IMAGE_HEIGHT( height / 4 ),
		IMAGE_FORMAT_RGBA16161616, false );
}

ITexture *CreateSmallHDR1Texture( )
{
	int width, height;
	MaterialSystem()->GetBackBufferDimensions( width, height );

	return MaterialSystem()->CreateNamedRenderTargetTexture( "_rt_SmallHDR1",
		CLAMP_BLUR_IMAGE_WIDTH( width / 4 ), CLAMP_BLUR_IMAGE_HEIGHT( height / 4 ),
		IMAGE_FORMAT_RGBA16161616, false );
}

RenderTextureDescriptor_t rtDescriptors[] = 
{
	{ "_rt_PowerOfTwoFB",		CreatePowerOfTwoFBTexture },
	{ "_rt_FullFrameFB",		CreateFullFrameFBTexture },
	{ "_rt_IntroFB",			CreateIntroFBTexture },
	{ "_rt_WaterReflection",	CreateWaterReflectionTexture },
	{ "_rt_WaterRefraction",	CreateWaterRefractionTexture },
	{ "_rt_Camera",			    CreateCameraTexture },
	{ "_rt_SmallHDR0",			CreateSmallHDR0Texture },
	{ "_rt_SmallHDR1",			CreateSmallHDR1Texture },
	{ "",						NULL}
};

