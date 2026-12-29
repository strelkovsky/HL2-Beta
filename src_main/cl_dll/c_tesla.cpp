#include "cbase.h"
#include "fx.h"
#include "view.h"
#include "iviewrender_beams.h"
#include "parsemsg.h"
#include "particles_simple.h"
#include "ClientEffectPrecacheSystem.h"
#include "tier0/memdbgon.h"

CLIENTEFFECT_REGISTER_BEGIN( PrecacheEffectTesla )
CLIENTEFFECT_MATERIAL( "effects/tesla_glow_noz" )
CLIENTEFFECT_REGISTER_END()

class CTeslaInfo
{
public:
	Vector			m_vPos;
	QAngle			m_vAngles;
	int				m_nEntIndex;
	int m_sprite;
	float			m_flBeamWidth;
	int				m_nBeams;
	Vector			m_vColor;
	float			m_flTimeVisible;
	float			m_flRadius;
};

static void FX_BuildTesla(
	C_BaseEntity *pEntity,
	const Vector &vecOrigin,
	const Vector &vecEnd,
	int sprite,
	float flBeamWidth,
	const Vector &vColor,
	int nFlags,
	float flTimeVisible )
{
	BeamInfo_t beamInfo;
	beamInfo.m_nType = TE_BEAMTESLA;
	beamInfo.m_vecStart = vecOrigin;
	beamInfo.m_vecEnd = vecEnd;
	beamInfo.m_nModelIndex = sprite;
	beamInfo.m_flHaloScale = 0.0;
	beamInfo.m_flLife = flTimeVisible;
	beamInfo.m_flWidth = flBeamWidth;
	beamInfo.m_flEndWidth = 1;
	beamInfo.m_flFadeLength = 0.3;
	beamInfo.m_flAmplitude = 16;
	beamInfo.m_flBrightness = 200.0;
	beamInfo.m_flSpeed = 0.0;
	beamInfo.m_nStartFrame = 0.0;
	beamInfo.m_flFrameRate = 1.0;
	beamInfo.m_flRed = vColor.x * 255.0;
	beamInfo.m_flGreen = vColor.y * 255.0;
	beamInfo.m_flBlue = vColor.z * 255.0;
	beamInfo.m_nSegments = 20;
	beamInfo.m_bRenderable = true;
	beamInfo.m_nFlags = nFlags;

	beams->CreateBeamPoints( beamInfo );
}

static void FX_Tesla( const CTeslaInfo &teslaInfo )
{
	C_BaseEntity *pEntity = C_BaseEntity::Instance( teslaInfo.m_nEntIndex );

	// Send out beams around us
	int iNumBeamsAround = (teslaInfo.m_nBeams * 2) / 3; // (2/3 of the beams are placed around in a circle)
	int iNumRandomBeams = teslaInfo.m_nBeams - iNumBeamsAround;
	int iTotalBeams = iNumBeamsAround + iNumRandomBeams;
	float flYawOffset = random->RandomFloat(0,360);
	for ( int i = 0; i < iTotalBeams; i++ )
	{
		// Make a couple of tries at it
		int iTries = -1;
		Vector vecForward;
		trace_t tr;
		do
		{
			iTries++;

			// Some beams are deliberatly aimed around the point, the rest are random.
			if ( i < iNumBeamsAround )
			{
				QAngle vecTemp = teslaInfo.m_vAngles;
				vecTemp[YAW] += anglemod( flYawOffset + ((360 / iTotalBeams) * i) );
				AngleVectors( vecTemp, &vecForward );

				// Randomly angle it up or down
				vecForward.z = random->RandomFloat( -1, 1 );
			}
			else
			{
				vecForward.Random( -1, 1 );
			}
			VectorNormalize( vecForward );

			UTIL_TraceLine( teslaInfo.m_vPos, teslaInfo.m_vPos + (vecForward * teslaInfo.m_flRadius), MASK_SHOT, pEntity, COLLISION_GROUP_NONE, &tr );
		} while ( tr.fraction >= 1.0 && iTries < 3 );

		Vector vecEnd = tr.endpos - (vecForward * 8);

		// Only spark & glow if we hit something
		if ( tr.fraction < 1.0 )
		{
			trace_t sight;
			UTIL_TraceLine( vecEnd, MainViewOrigin(), MASK_OPAQUE, pEntity, COLLISION_GROUP_NONE, &sight );
			if ( sight.fraction == 1.0f )
			{
				// Move it towards the camera
				Vector vecFlash = tr.endpos;
				Vector vecForward;
				vecForward = MainViewForward();
				vecFlash -= (vecForward * 8);

				FX_EnergySplash( vecFlash, -vecForward, false );

				// End glow
				CSmartPtr<CSimpleEmitter> pSimple = CSimpleEmitter::Create( "dust" );
				pSimple->SetSortOrigin( vecFlash );
				SimpleParticle *pParticle;
				pParticle = (SimpleParticle *) pSimple->AddParticle( sizeof( SimpleParticle ), pSimple->GetPMaterial( "effects/tesla_glow_noz" ), vecFlash );
				if ( pParticle != NULL )
				{
					pParticle->m_flLifetime = 0.0f;
					pParticle->m_flDieTime	= random->RandomFloat( 0.5, 1 );
					pParticle->m_vecVelocity = vec3_origin;
					Vector color( 1,1,1 );
					float  colorRamp = random->RandomFloat( 0.75f, 1.25f );
					pParticle->m_uchColor[0]	= min( 1.0f, color[0] * colorRamp ) * 255.0f;
					pParticle->m_uchColor[1]	= min( 1.0f, color[1] * colorRamp ) * 255.0f;
					pParticle->m_uchColor[2]	= min( 1.0f, color[2] * colorRamp ) * 255.0f;
					pParticle->m_uchStartSize	= random->RandomFloat( 6,13 );
					pParticle->m_uchEndSize		= pParticle->m_uchStartSize - 2;
					pParticle->m_uchStartAlpha	= 255;
					pParticle->m_uchEndAlpha	= 10;
					pParticle->m_flRoll			= random->RandomFloat( 0,360 );
					pParticle->m_flRollDelta	= 0;
				}
			}
		}

		// Build the tesla
		FX_BuildTesla( pEntity, teslaInfo.m_vPos, tr.endpos, teslaInfo.m_sprite, teslaInfo.m_flBeamWidth, teslaInfo.m_vColor, FBEAM_ONLYNOISEONCE, teslaInfo.m_flTimeVisible );
	}
}

class C_Tesla : public C_BaseEntity
{
	DECLARE_CLASS( C_Tesla, C_BaseEntity );
public:
	DECLARE_CLIENTCLASS();
	virtual void ReceiveMessage( const char *name, int size, void *data );
	virtual void ClientThink();
private:
	int m_sprite;
	CUtlVector<CTeslaInfo> m_arcs;
};

IMPLEMENT_CLIENTCLASS_DT( C_Tesla, DT_Tesla, CTesla )
	RecvPropInt( RECVINFO( m_sprite ) ),
END_RECV_TABLE()

void C_Tesla::ReceiveMessage( const char *name, int size, void *data )
{
	if ( Q_stricmp( name, "Tesla" ) )
		return;
	BEGIN_READ( data, size );
	CTeslaInfo info;
	READ_VEC3COORD( info.m_vPos );
	info.m_vAngles.Init();
	info.m_nEntIndex = READ_SHORT();
	info.m_flRadius = READ_FLOAT();
	for ( int i = 0; i < 3; ++i )
		info.m_vColor[i] = READ_BYTE() / 255.0f;
	READ_BYTE(); // unused alpha
	info.m_nBeams = READ_BYTE();
	info.m_flBeamWidth = READ_FLOAT();
	info.m_flTimeVisible = READ_FLOAT();
	info.m_sprite = m_sprite;
	m_arcs.AddToTail( info );
	SetNextClientThink( CLIENT_THINK_ALWAYS );
}

void C_Tesla::ClientThink()
{
	for ( int i = 0; i < m_arcs.Count(); ++i )
	{
		const CTeslaInfo &info = m_arcs[i];
		if ( info.m_sprite > 0 && info.m_flTimeVisible > 0 && info.m_flRadius > 0 )
		{
			DevMsg( 2, "Tesla arc: %d beams, radius %.0f, width %.1f, life %.2f\n",
				info.m_nBeams, info.m_flRadius, info.m_flBeamWidth, info.m_flTimeVisible );
			FX_Tesla( info );
		}
	}
	m_arcs.RemoveAll();
	SetNextClientThink( CLIENT_THINK_NEVER );
}
