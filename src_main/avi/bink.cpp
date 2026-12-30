//====== Copyright © 1996-2006, Valve Corporation, All rights reserved. =======
//
// Purpose:
//
//=============================================================================

#include "avi/ibik.h"
#if !defined( _X360 )
#	include "bink/bink.h"
#else
#	include "bink_x360/bink.h"
#endif
#include "filesystem.h"
#include "tier1/strtools.h"
#include "utllinkedlist.h"
#include "imageloader.h"
#include "materialsystem/imaterial.h"
#include "materialsystem/imaterialsystem.h"
#include "materialsystem/imaterialvar.h"
#include "materialsystem/itexture.h"
#include "vtf/vtf.h"
#include "icvar.h"
#include "convar.h"
#include "tier3/tier3.h"


class CBIKMaterial : public ITextureRegenerator
{
public:
	CBIKMaterial();

	// Initializes, shuts down the material
	bool Init( const char *pMaterialName, const char *pFileName, const char *pPathID );
	void Shutdown();

	// Keeps the frames updated
	bool Update( void );

	// Returns the material
	IMaterial *GetMaterial();

	// Returns the texcoord range
	void GetTexCoordRange( float *pMaxU, float *pMaxV );

	// Returns the frame size of the BIK (stored in a subrect of the material itself)
	void GetFrameSize( int *pWidth, int *pHeight );

	// Sets the current time
	void SetTime( float flTime );

	// Returns the frame rate/count of the BIK
	int GetFrameRate( );
	int GetFrameCount( );

	// Sets the frame for an BIK material (use instead of SetTime)
	void SetFrame( float flFrame );


	virtual void RegenerateTextureBits( ITexture *pTexture, IVTFTexture *pVTFTexture, Rect_t *pRect );
	virtual void Release() {}

private:
	void CreateProceduralTextures( const char *pTextureName );
	void DestroyProceduralTextures();
	void CreateProceduralMaterial( const char *pMaterialName );
	void DestroyProceduralMaterial();

	IMaterial *m_Material = NULL;
	ITexture *m_Texture = NULL;
	HBINK m_pHBINK;
	int m_nBIKWidth;
	int m_nBIKHeight;
	int m_nFrameRate;
	int m_nFrameCount;
};

CBIKMaterial::CBIKMaterial()
{
	m_pHBINK = NULL;
}


//-----------------------------------------------------------------------------
// Initializes the material
//-----------------------------------------------------------------------------
bool CBIKMaterial::Init( const char *pMaterialName, const char *pFileName, const char *pPathID )
{
	// Determine the full path name of the BIK
	char pBIKFileName[ 512 ];
	char pFullBIKFileName[ 512 ];
	Q_snprintf( pBIKFileName, sizeof( pBIKFileName ), "%s", pFileName );
	if ( !V_GetFileExtension( pBIKFileName ) )
		V_strncat( pBIKFileName, ".bik", sizeof( pBIKFileName ) );
	if ( !g_pFullFileSystem->RelativePathToFullPath( pBIKFileName, pPathID, pFullBIKFileName, sizeof( pFullBIKFileName ) ) )
	{
		// A file by that name was not found
		Assert( 0 );
		return false;
	}

	m_pHBINK = BinkOpen( pFullBIKFileName, BINKSNDTRACK );
	if ( !m_pHBINK )
	{
		// The file was unable to be opened
		Assert( 0 );

		m_nBIKWidth = 64;
		m_nBIKHeight = 64;
		m_nFrameRate = 1;
		m_nFrameCount = 1;
		return false;
	}

	// Get BIK size
	m_nBIKWidth = m_pHBINK->Width;
	m_nBIKHeight = m_pHBINK->Height;

	// Now we can properly setup out regenerators
	m_nFrameRate = (int)( (float)m_pHBINK->FrameRate / (float)m_pHBINK->FrameRateDiv );
	m_nFrameCount = m_pHBINK->Frames;
	CreateProceduralTextures( pMaterialName );
	CreateProceduralMaterial( pMaterialName );

	ConVar *volumeConVar = g_pCVar->FindVar( "volume" );
	if ( volumeConVar )
	{
		for ( S32 i = 0; i < m_pHBINK->NumTracks; ++i )
			BinkSetVolume( m_pHBINK, BinkGetTrackID( m_pHBINK, i ), (S32)(volumeConVar->GetFloat() * 32768.0f) );
	}
	return true;
}

void CBIKMaterial::Shutdown( void )
{
	DestroyProceduralMaterial( );
	DestroyProceduralTextures( );

	if ( m_pHBINK )
	{
		BinkClose( m_pHBINK );
		m_pHBINK = NULL;
	}
}

//-----------------------------------------------------------------------------
// Purpose: Updates our scene
// Output : Returns true on success, false on failure.
//-----------------------------------------------------------------------------
bool CBIKMaterial::Update( void )
{
	// Decompress this frame
	BinkDoFrame( m_pHBINK );

	// Regenerate our textures
	m_Texture->Download();

	if ( BinkWait( m_pHBINK ) )
		return true;

	// skip frames if we need to...
	while ( BinkShouldSkip( m_pHBINK ) )
	{
		BinkNextFrame( m_pHBINK );
		BinkDoFrame( m_pHBINK );
	}

	// is the video done?
	if ( m_pHBINK->FrameNum == m_pHBINK->Frames )
		return false;

	// Move on
	BinkNextFrame( m_pHBINK );

	return true;
}

//-----------------------------------------------------------------------------
// Returns the material
//-----------------------------------------------------------------------------
IMaterial *CBIKMaterial::GetMaterial()
{
	return m_Material;
}


//-----------------------------------------------------------------------------
// Returns the texcoord range
//-----------------------------------------------------------------------------
void CBIKMaterial::GetTexCoordRange( float *pMaxU, float *pMaxV )
{
	if ( m_Texture == NULL )
	{
		*pMaxU = *pMaxV = 1.0f;
		return;
	}

	int nTextureWidth = m_Texture->GetActualWidth();
	int nTextureHeight = m_Texture->GetActualHeight();
	*pMaxU = (float)m_nBIKWidth / (float)nTextureWidth;
	*pMaxV = (float)m_nBIKHeight / (float)nTextureHeight;
}


//-----------------------------------------------------------------------------
// Returns the frame size of the BIK (stored in a subrect of the material itself)
//-----------------------------------------------------------------------------
void CBIKMaterial::GetFrameSize( int *pWidth, int *pHeight )
{
	*pWidth = m_nBIKWidth;
	*pHeight = m_nBIKHeight;
}

//-----------------------------------------------------------------------------
// Computes a power of two at least as big as the passed-in number
//-----------------------------------------------------------------------------
static inline int ComputeGreaterPowerOfTwo( int n )
{
	int i = 1;
	while ( i < n )
	{
		i <<= 1;
	}
	return i;
}

void CBIKMaterial::CreateProceduralTextures( const char *pTextureName )
{
	// Choose power-of-two textures which are at least as big as the BIK
	int nWidth = ComputeGreaterPowerOfTwo( m_nBIKWidth );
	int nHeight = ComputeGreaterPowerOfTwo( m_nBIKHeight );
	m_Texture = materials->CreateProceduralTexture( pTextureName, nWidth, nHeight,
		IMAGE_FORMAT_BGRA8888, TEXTUREFLAGS_CLAMPS | TEXTUREFLAGS_CLAMPT | TEXTUREFLAGS_NOMIP |
		TEXTUREFLAGS_PROCEDURAL | TEXTUREFLAGS_SINGLECOPY | TEXTUREFLAGS_NOLOD );
	m_Texture->SetTextureRegenerator( this );
}

void CBIKMaterial::DestroyProceduralTextures()
{
	if (m_Texture)
	{
		m_Texture->SetTextureRegenerator( NULL );
		m_Texture->DecrementReferenceCount();
		m_Texture = NULL;
	}
}

void CBIKMaterial::CreateProceduralMaterial( const char *pMaterialName )
{
	m_Material = materials->CreateMaterial();
	m_Material->SetShader( "UnlitGeneric" );
	m_Material->SetMaterialVarFlag( MATERIAL_VAR_NOFOG, true );
	m_Material->SetMaterialVarFlag( MATERIAL_VAR_VERTEXCOLOR, true );
	m_Material->FindVar( "$basetexture", NULL, false )->SetTextureValue( m_Texture );
	m_Material->Refresh();
}

void CBIKMaterial::DestroyProceduralMaterial()
{
	if ( m_Material )
	{
		m_Material->DecrementReferenceCount();
		m_Material = NULL;
	}
}

// Beta has no Bik YCrCb shader. Let the Bink decoder convert into the texture.
void CBIKMaterial::RegenerateTextureBits( ITexture *, IVTFTexture *pVTFTexture, Rect_t * )
{
	BinkCopyToBuffer( m_pHBINK, pVTFTexture->ImageData(), pVTFTexture->RowSizeInBytes( 0 ),
		pVTFTexture->Height(), 0, 0, BINKSURFACE32 );
}

void CBIKMaterial::SetTime( float flTime )
{
	SetFrame( flTime * m_nFrameRate );
}

int CBIKMaterial::GetFrameRate( )
{
	return m_nFrameRate;
}

int CBIKMaterial::GetFrameCount( )
{
	return m_nFrameCount;
}


//-----------------------------------------------------------------------------
// Sets the frame for an BIK material (use instead of SetTime)
//-----------------------------------------------------------------------------
void CBIKMaterial::SetFrame( float flFrame )
{
	U32 iFrame = (U32)flFrame + 1;

	if ( m_pHBINK->LastFrameNum != iFrame )
	{
		BinkGoto( m_pHBINK, iFrame, 0 );
		BinkDoFrame( m_pHBINK );
		m_Texture->Download();
	}
}

//-----------------------------------------------------------------------------
//
// Implementation of IBik
//
//-----------------------------------------------------------------------------
class CBik : public IBik
{
public:
	CBik();

	// Inherited from IAppSystem
	virtual bool Connect( CreateInterfaceFn factory );
	virtual void Disconnect();
	virtual void *QueryInterface( const char *pInterfaceName );
	virtual InitReturnVal_t Init();
	virtual void Shutdown();

	// Inherited from IBik
	virtual BIKMaterial_t CreateMaterial( const char *pMaterialName, const char *pFileName, const char *pPathID );
	virtual void DestroyMaterial( BIKMaterial_t hMaterial );
	virtual bool Update( BIKMaterial_t hMaterial );
	virtual IMaterial* GetMaterial( BIKMaterial_t hMaterial );
	virtual void GetTexCoordRange( BIKMaterial_t hMaterial, float *pMaxU, float *pMaxV );
	virtual void GetFrameSize( BIKMaterial_t hMaterial, int *pWidth, int *pHeight );
	virtual int GetFrameRate( BIKMaterial_t hMaterial );
	virtual void SetFrame( BIKMaterial_t hMaterial, float flFrame );
	virtual int GetFrameCount( BIKMaterial_t hMaterial );
#if !defined( _X360 )
	virtual bool SetDirectSoundDevice( void *pDevice );
#else
	virtual bool HookXAudio( void );
#endif

private:
	static void * RADLINK BinkMemAlloc( U32 bytes ) { return malloc( bytes ); };
	static void RADLINK BinkMemFree( void PTR4* ptr ) { free( ptr ); };
	// NOTE: Have to use pointers here since BIKMaterials inherit from ITextureRegenerator
	// The realloc screws up the pointers held to ITextureRegenerators in the material system.
	CUtlLinkedList< CBIKMaterial*, BIKMaterial_t > m_BIKMaterials;
};


//-----------------------------------------------------------------------------
// Singleton
//-----------------------------------------------------------------------------
static CBik g_BIK;
EXPOSE_SINGLE_INTERFACE_GLOBALVAR( CBik, IBik, BIK_INTERFACE_VERSION, g_BIK );


//-----------------------------------------------------------------------------
// Constructor/destructor
//-----------------------------------------------------------------------------
CBik::CBik()
{
}


//-----------------------------------------------------------------------------
// Connect/disconnect
//-----------------------------------------------------------------------------
bool CBik::Connect( CreateInterfaceFn factory )
{
	if ( !(  g_pFullFileSystem && materials ) )
	{
		Msg( "Bik failed to connect to a required system\n" );
	}
	return (  g_pFullFileSystem && materials );
}

//-----------------------------------------------------------------------------
// Connect/disconnect
//-----------------------------------------------------------------------------
void CBik::Disconnect( void )
{
}


//-----------------------------------------------------------------------------
// Query Interface
//-----------------------------------------------------------------------------
void *CBik::QueryInterface( const char *pInterfaceName )
{
	if (!Q_strncmp(	pInterfaceName, BIK_INTERFACE_VERSION, Q_strlen(BIK_INTERFACE_VERSION) + 1))
		return (IBik*)this;

	return NULL;
}


//-----------------------------------------------------------------------------
// Init/shutdown
//-----------------------------------------------------------------------------
InitReturnVal_t CBik::Init()
{
	BinkSetMemory( BinkMemAlloc, BinkMemFree );

	return INIT_OK;
}

void CBik::Shutdown()
{
}


//-----------------------------------------------------------------------------
// Create/destroy an BIK material
//-----------------------------------------------------------------------------
BIKMaterial_t CBik::CreateMaterial( const char *pMaterialName, const char *pFileName, const char *pPathID )
{
	BIKMaterial_t h = m_BIKMaterials.AddToTail();
	m_BIKMaterials[h] = new CBIKMaterial;
	if ( m_BIKMaterials[h]->Init( pMaterialName, pFileName, pPathID ) == false )
	{
		delete m_BIKMaterials[h];
		m_BIKMaterials.Remove( h );
		return BIKMATERIAL_INVALID;
	}

	return h;
}

void CBik::DestroyMaterial( BIKMaterial_t h )
{
	if ( h != BIKMATERIAL_INVALID )
	{
		m_BIKMaterials[h]->Shutdown();
		delete m_BIKMaterials[h];
		m_BIKMaterials.Remove( h );
	}
}


//-----------------------------------------------------------------------------
// Purpose:
// Input  : hMaterial -
// Output : Returns true on success, false on failure.
//-----------------------------------------------------------------------------
bool CBik::Update( BIKMaterial_t hMaterial )
{
	if ( hMaterial == BIKMATERIAL_INVALID )
		return false;

	return m_BIKMaterials[hMaterial]->Update();
}

//-----------------------------------------------------------------------------
// Gets the IMaterial associated with an BIK material
//-----------------------------------------------------------------------------
IMaterial* CBik::GetMaterial( BIKMaterial_t h )
{
	if ( h != BIKMATERIAL_INVALID )
		return m_BIKMaterials[h]->GetMaterial();

	return NULL;
}


//-----------------------------------------------------------------------------
// Returns the max texture coordinate of the BIK
//-----------------------------------------------------------------------------
void CBik::GetTexCoordRange( BIKMaterial_t h, float *pMaxU, float *pMaxV )
{
	if ( h != BIKMATERIAL_INVALID )
	{
		m_BIKMaterials[h]->GetTexCoordRange( pMaxU, pMaxV );
	}
	else
	{
		*pMaxU = *pMaxV = 1.0f;
	}
}


//-----------------------------------------------------------------------------
// Returns the frame size of the BIK (is a subrect of the material itself)
//-----------------------------------------------------------------------------
void CBik::GetFrameSize( BIKMaterial_t h, int *pWidth, int *pHeight )
{
	if ( h != BIKMATERIAL_INVALID )
	{
		m_BIKMaterials[h]->GetFrameSize( pWidth, pHeight );
	}
	else
	{
		*pWidth = *pHeight = 1;
	}
}

//-----------------------------------------------------------------------------
// Returns the frame size of the BIK (is a subrect of the material itself)
//-----------------------------------------------------------------------------
int CBik::GetFrameRate( BIKMaterial_t h )
{
	if ( h == BIKMATERIAL_INVALID )
		return -1;

	return m_BIKMaterials[h]->GetFrameRate();;
}

//-----------------------------------------------------------------------------
// Returns the frame rate of the BIK
//-----------------------------------------------------------------------------
int CBik::GetFrameCount( BIKMaterial_t h )
{
	if ( h == BIKMATERIAL_INVALID )
		return -1;

	return m_BIKMaterials[h]->GetFrameCount();
}


//-----------------------------------------------------------------------------
// Sets the frame for an BIK material (use instead of SetTime)
//-----------------------------------------------------------------------------
void CBik::SetFrame( BIKMaterial_t h, float flFrame )
{
	if ( h != BIKMATERIAL_INVALID )
	{
		m_BIKMaterials[h]->SetFrame( flFrame );
	}
}


#if !defined( _X360 )
//-----------------------------------------------------------------------------
// Purpose:
// Input  : pDevice -
// Output : Returns true on success, false on failure.
//-----------------------------------------------------------------------------
bool CBik::SetDirectSoundDevice( void *pDevice )
{
	return ( BinkSoundUseDirectSound( pDevice ) != 0 );
}
#else
bool CBik::HookXAudio( void )
{
	return ( BinkSoundUseXAudio() != 0 );
}
#endif
