// Client-side material frame control, adapted from SE2007.
#include "cbase.h"
#include "ProxyEntity.h"
#include "BaseAnimatedTextureProxy.h"
#include "material_modify_modes.h"
#include "materialsystem/IMaterial.h"
#include "materialsystem/IMaterialVar.h"
#include "materialsystem/ITexture.h"
#include "vmatrix.h"
#include <KeyValues.h>
#include <ctype.h>

class C_MaterialModifyControl : public C_BaseEntity
{
public:
	DECLARE_CLASS( C_MaterialModifyControl, C_BaseEntity );
	DECLARE_CLIENTCLASS();
	C_MaterialModifyControl() : m_iLastNotificationFrame( -1 ) {}
	bool ShouldDraw() { return false; }

	char m_szMaterialName[255];
	char m_szMaterialVar[255];
	char m_szMaterialVarValue[255];
	int m_nModifyMode;
	float m_flStartValue;
	float m_flEndValue;
	float m_flDuration;
	float m_flStartTime;
	int m_iFrameStart;
	int m_iFrameEnd;
	float m_flFrameRate;
	bool m_bWrap;
	int m_iLastNotificationFrame;
};

IMPLEMENT_CLIENTCLASS_DT( C_MaterialModifyControl, DT_MaterialModifyControl, CMaterialModifyControl )
	RecvPropString( RECVINFO( m_szMaterialName ) ),
	RecvPropString( RECVINFO( m_szMaterialVar ) ),
	RecvPropString( RECVINFO( m_szMaterialVarValue ) ),
	RecvPropInt( RECVINFO( m_nModifyMode ) ),
	RecvPropFloat( RECVINFO( m_flStartValue ) ),
	RecvPropFloat( RECVINFO( m_flEndValue ) ),
	RecvPropFloat( RECVINFO( m_flDuration ) ),
	RecvPropFloat( RECVINFO( m_flStartTime ) ),
	RecvPropInt( RECVINFO( m_iFrameStart ) ),
	RecvPropInt( RECVINFO( m_iFrameEnd ) ),
	RecvPropFloat( RECVINFO( m_flFrameRate ) ),
	RecvPropInt( RECVINFO( m_bWrap ) ),
END_RECV_TABLE()

static bool ApplyMaterialAnimation( C_MaterialModifyControl *control, IMaterialVar *textureVar,
	IMaterialVar *frameVar, C_BaseEntity *entity )
{
	if ( !textureVar || textureVar->GetType() != MATERIAL_VAR_TYPE_TEXTURE || !frameVar ) return false;
	ITexture *texture = textureVar->GetTextureValue();
	const int frameCount = texture ? texture->GetNumAnimationFrames() : 0;
	if ( frameCount <= 0 ) return false;
	const int first = clamp( control->m_iFrameStart, 0, frameCount - 1 );
	const int last = control->m_iFrameEnd < 0 ? frameCount - 1 : clamp( control->m_iFrameEnd, first, frameCount - 1 );
	const int count = last - first + 1;
	const float elapsed = max( 0.0f, gpGlobals->curtime - control->m_flStartTime );
	const float previous = max( 0.0f, elapsed - gpGlobals->frametime );
	const float rate = max( 0.0f, control->m_flFrameRate );
	const double currentFrame = floor( (double)elapsed * rate );
	const double previousFrame = floor( (double)previous * rate );
	const int offset = control->m_bWrap ? (int)fmod( currentFrame, (double)count ) :
		(int)min( currentFrame, (double)( count - 1 ) );
	frameVar->SetIntValue( first + offset );
	const bool wrapped = control->m_bWrap ? floor( previousFrame / count ) < floor( currentFrame / count ) :
		previousFrame < count && currentFrame >= count;
	if ( wrapped && entity && control->m_iLastNotificationFrame != gpGlobals->framecount )
	{
		entity->TextureAnimationWrapped();
		control->m_iLastNotificationFrame = gpGlobals->framecount;
	}
	return true;
}

// Match the scalar, vector and matrix value forms accepted by SE2007.
static void SetMaterialControlValue( IMaterialVar *var, const char *value )
{
	while ( isspace( (unsigned char)*value ) ) ++value;
	VMatrix matrix;
	int count = sscanf( value, " [ %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f %f ]",
		&matrix.m[0][0], &matrix.m[0][1], &matrix.m[0][2], &matrix.m[0][3],
		&matrix.m[1][0], &matrix.m[1][1], &matrix.m[1][2], &matrix.m[1][3],
		&matrix.m[2][0], &matrix.m[2][1], &matrix.m[2][2], &matrix.m[2][3],
		&matrix.m[3][0], &matrix.m[3][1], &matrix.m[3][2], &matrix.m[3][3] );
	if ( count == 16 )
	{
		for ( int row = 0; row < 4; ++row )
			for ( int column = 0; column < 4; ++column )
				if ( !IsFinite( matrix.m[row][column] ) ) return;
		var->SetMatrixValue( matrix );
		return;
	}

	float centerX, centerY, scaleX, scaleY, angle, translateX, translateY;
	count = sscanf( value, " center %f %f scale %f %f rotate %f translate %f %f",
		&centerX, &centerY, &scaleX, &scaleY, &angle, &translateX, &translateY );
	if ( count == 7 )
	{
		if ( !IsFinite( centerX ) || !IsFinite( centerY ) || !IsFinite( scaleX ) ||
			 !IsFinite( scaleY ) || !IsFinite( angle ) || !IsFinite( translateX ) || !IsFinite( translateY ) ) return;
		VMatrix temp;
		MatrixBuildTranslation( matrix, -centerX, -centerY, 0.0f );
		MatrixBuildScale( temp, scaleX, scaleY, 1.0f );
		MatrixMultiply( temp, matrix, matrix );
		MatrixBuildRotateZ( temp, angle );
		MatrixMultiply( temp, matrix, matrix );
		MatrixBuildTranslation( temp, centerX + translateX, centerY + translateY, 0.0f );
		MatrixMultiply( temp, matrix, matrix );
		var->SetMatrixValue( matrix );
		return;
	}
	if ( *value == '[' || *value == '{' )
	{
		const bool color = *value++ == '{';
		float components[4] = { 0, 0, 0, 0 };
		int count = 0;
		while ( count < 4 )
		{
			while ( isspace( (unsigned char)*value ) ) ++value;
			if ( !*value || *value == ']' || *value == '}' ) break;
			char *end = NULL;
			components[count] = (float)strtod( value, &end );
			if ( end == value || !IsFinite( components[count] ) ) return;
			if ( color ) components[count] *= 1.0f / 255.0f;
			++count;
			value = end;
		}
		if ( count >= 2 ) var->SetVecValue( components, count );
		return;
	}

	char *end = NULL;
	long integer = strtol( value, &end, 10 );
	while ( end && isspace( (unsigned char)*end ) ) ++end;
	if ( end && end != value && !*end )
	{
		var->SetIntValue( (int)integer );
		return;
	}
	double number = strtod( value, &end );
	while ( end && isspace( (unsigned char)*end ) ) ++end;
	if ( end && end != value && !*end )
	{
		if ( IsFinite( (float)number ) ) var->SetFloatValue( (float)number );
	}
	else var->SetStringValue( value );
}

class CMaterialModifyProxy : public CEntityMaterialProxy
{
public:
	CMaterialModifyProxy() : m_pMaterial( NULL ) {}
	bool Init( IMaterial *material, KeyValues *keys ) { m_pMaterial = material; return true; }

protected:
	void OnBind( C_BaseEntity *entity )
	{
		for ( C_BaseEntity *child = entity->FirstMoveChild(); child; child = child->NextMovePeer() )
		{
			C_MaterialModifyControl *control = dynamic_cast<C_MaterialModifyControl *>( child );
			if ( !control || Q_stricmp( control->m_szMaterialName, m_pMaterial->GetName() ) ||
				 !control->m_szMaterialVar[0] )
				continue;

			bool found = false;
			IMaterialVar *var = m_pMaterial->FindVar( control->m_szMaterialVar, &found, false );
			if ( !found ) continue;
			if ( control->m_nModifyMode == MATERIAL_MODIFY_SETVAR && control->m_szMaterialVarValue[0] )
				SetMaterialControlValue( var, control->m_szMaterialVarValue );
			else if ( control->m_nModifyMode == MATERIAL_MODIFY_FLOAT_LERP )
			{
				const float t = control->m_flDuration > 0.0f ?
					clamp( ( gpGlobals->curtime - control->m_flStartTime ) / control->m_flDuration, 0.0f, 1.0f ) : 1.0f;
				var->SetFloatValue( control->m_flStartValue + ( control->m_flEndValue - control->m_flStartValue ) * t );
			}
			else if ( control->m_nModifyMode == MATERIAL_MODIFY_ANIMATION )
			{
				bool textureFound = false;
				IMaterialVar *texture = m_pMaterial->FindVar( "$basetexture", &textureFound, false );
				if ( textureFound ) ApplyMaterialAnimation( control, texture, var, entity );
			}
		}
	}

private:
	IMaterial *m_pMaterial;
};

EXPOSE_INTERFACE( CMaterialModifyProxy, IMaterialProxy, "MaterialModify" IMATERIAL_PROXY_INTERFACE_VERSION );

class CMaterialModifyAnimatedProxy : public CBaseAnimatedTextureProxy
{
public:
	CMaterialModifyAnimatedProxy() : m_pMaterial( NULL ), m_pTexture( NULL ), m_pFrame( NULL ) {}
	bool Init( IMaterial *material, KeyValues *keys )
	{
		if ( !CBaseAnimatedTextureProxy::Init( material, keys ) ) return false;
		bool textureFound = false, frameFound = false;
		m_pMaterial = material;
		m_pTexture = material->FindVar( keys->GetString( "animatedTextureVar" ), &textureFound, false );
		m_pFrame = material->FindVar( keys->GetString( "animatedTextureFrameNumVar" ), &frameFound, false );
		return textureFound && frameFound;
	}
	void OnBind( void *renderable )
	{
		IClientRenderable *rend = (IClientRenderable *)renderable;
		C_BaseEntity *entity = rend ? rend->GetIClientUnknown()->GetBaseEntity() : NULL;
		for ( C_BaseEntity *child = entity ? entity->FirstMoveChild() : NULL; child; child = child->NextMovePeer() )
		{
			C_MaterialModifyControl *control = dynamic_cast<C_MaterialModifyControl *>( child );
			if ( control && control->m_nModifyMode == MATERIAL_MODIFY_ANIMATION &&
				 !Q_stricmp( control->m_szMaterialName, m_pMaterial->GetName() ) &&
				 ApplyMaterialAnimation( control, m_pTexture, m_pFrame, entity ) ) return;
		}
		CBaseAnimatedTextureProxy::OnBind( renderable );
	}
	float GetAnimationStartTime( void *renderable )
	{
		IClientRenderable *rend = (IClientRenderable *)renderable;
		C_BaseEntity *entity = rend ? rend->GetIClientUnknown()->GetBaseEntity() : NULL;
		return entity ? entity->GetTextureAnimationStartTime() : 0.0f;
	}
	void AnimationWrapped( void *renderable )
	{
		IClientRenderable *rend = (IClientRenderable *)renderable;
		C_BaseEntity *entity = rend ? rend->GetIClientUnknown()->GetBaseEntity() : NULL;
		if ( entity ) entity->TextureAnimationWrapped();
	}
private:
	IMaterial *m_pMaterial;
	IMaterialVar *m_pTexture;
	IMaterialVar *m_pFrame;
};

EXPOSE_INTERFACE( CMaterialModifyAnimatedProxy, IMaterialProxy, "MaterialModifyAnimated" IMATERIAL_PROXY_INTERFACE_VERSION );
