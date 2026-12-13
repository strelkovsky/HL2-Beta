//========= Copyright © 1996-2003, Valve LLC, All rights reserved. ============
//
// Purpose: A blood spray effect, like a big exit wound, used when people are
//			violently impaled, skewered, eviscerated, etc.
//
//=============================================================================

#include "cbase.h"
#include "ClientEffectPrecacheSystem.h"
#include "FX_Sparks.h"
#include "iefx.h"
#include "c_te_effect_dispatch.h"
#include "particles_ez.h"
#include "decals.h"
#include "engine/IEngineSound.h"
#include "fx_quad.h"
#include "engine/IVDebugOverlay.h"
#include "shareddefs.h"
#include "fx_blood.h"
#include "particle_util.h"
#include "particle_sheet.h"

CLIENTEFFECT_REGISTER_BEGIN( PrecacheEffectBloodSpray )
CLIENTEFFECT_MATERIAL( "effects/blood_gore" )
CLIENTEFFECT_MATERIAL( "effects/blood_drop" )
CLIENTEFFECT_MATERIAL( "effects/blood_puff" )
CLIENTEFFECT_REGISTER_END()


ConVar	cl_show_bloodspray( "cl_show_bloodspray", "1" );


//-----------------------------------------------------------------------------
// Purpose: 
// Input  : origin - 
//			normal - 
//			scale - 
//-----------------------------------------------------------------------------
void FX_BloodSpray( const Vector &origin, const Vector &normal, float scale, unsigned char r, unsigned char g, unsigned char b, int flags )
{
	if ( cl_show_bloodspray.GetBool() == false )
		return;

	//debugoverlay->AddLineOverlay( origin, origin + normal * 72, 255, 255, 255, true, 10 ); 

	Vector offset;
	float spread	= 0.2f;
	
	//Find area ambient light color and use it to tint smoke
	Vector worldLight = WorldGetLightForPoint( origin, true );
	Vector color = Vector( (float)(worldLight[0] * r) / 255.0f, (float)(worldLight[1] * g) / 255.0f, (float)(worldLight[2] * b) / 255.0f );
	float colorRamp;

	int i;

	Vector	offDir;

	Vector right;
	Vector up;

	if (normal != Vector(0, 0, 1) )
	{
		right = normal.Cross( Vector(0, 0, 1) );
		up = right.Cross( normal );
	}
	else
	{
		right = Vector(0, 0, 1);
		up = right.Cross( normal );
	}

	//
	// Dump out drops
	//
	if (flags & FX_BLOODSPRAY_DROPS)
	{
		TrailParticle *tParticle;

		CSmartPtr<CTrailParticles> pTrailEmitter = CTrailParticles::Create( "blooddrops" );
		if ( !pTrailEmitter )
			return;

		pTrailEmitter->SetSortOrigin( origin );

		// Partial gravity on blood drops.
		pTrailEmitter->SetGravity( 600.0 ); 
		
		// Enable simple collisions with nearby surfaces.
		pTrailEmitter->Setup(origin, &normal, 1, 10, 100, 600, 0.2, 0 );

		PMaterialHandle	hMaterial = g_ParticleMgr.GetPMaterial( "effects/blood_drop" );

		//
		// Long stringy drops of blood.
		//
		for ( i = 0; i < 14; i++ )
		{
			// Originate from within a circle 'scale' inches in diameter.
			offset = origin;
			offset += right * random->RandomFloat( -0.5f, 0.5f ) * scale;
			offset += up * random->RandomFloat( -0.5f, 0.5f ) * scale;

			tParticle = (TrailParticle *) pTrailEmitter->AddParticle( sizeof(TrailParticle), hMaterial, offset );

			if ( tParticle == NULL )
				break;

			tParticle->m_flLifetime	= 0.0f;

			offDir = normal + RandomVector( -0.3f, 0.3f );

			tParticle->m_vecVelocity = offDir * random->RandomFloat( 4.0f * scale, 40.0f * scale );
			tParticle->m_vecVelocity[2] += random->RandomFloat( 4.0f, 16.0f ) * scale;

			tParticle->m_flWidth		= random->RandomFloat( 0.125f, 0.275f ) * scale;
			tParticle->m_flLength		= random->RandomFloat( 0.02f, 0.03f ) * scale;
			tParticle->m_flDieTime		= random->RandomFloat( 0.5f, 1.0f );

			tParticle->m_flColor[0]		= color[0];
			tParticle->m_flColor[1]		= color[1];
			tParticle->m_flColor[2]		= color[2];
			tParticle->m_flColor[3]		= 1.0f;
		}

		//
		// Shorter droplets.
		//
		for ( i = 0; i < 24; i++ )
		{
			// Originate from within a circle 'scale' inches in diameter.
			offset = origin;
			offset += right * random->RandomFloat( -0.5f, 0.5f ) * scale;
			offset += up * random->RandomFloat( -0.5f, 0.5f ) * scale;

			tParticle = (TrailParticle *) pTrailEmitter->AddParticle( sizeof(TrailParticle), hMaterial, offset );

			if ( tParticle == NULL )
				break;

			tParticle->m_flLifetime	= 0.0f;

			offDir = normal + RandomVector( -1.0f, 1.0f );
			offDir[2] += random->RandomFloat(0, 1.0f);

			tParticle->m_vecVelocity = offDir * random->RandomFloat( 2.0f * scale, 25.0f * scale );
			tParticle->m_vecVelocity[2] += random->RandomFloat( 4.0f, 16.0f ) * scale;

			tParticle->m_flWidth		= random->RandomFloat( 0.25f, 0.375f ) * scale;
			tParticle->m_flLength		= random->RandomFloat( 0.0025f, 0.005f ) * scale;
			tParticle->m_flDieTime		= random->RandomFloat( 0.5f, 1.0f );

			tParticle->m_flColor[0]		= color[0];
			tParticle->m_flColor[1]		= color[1];
			tParticle->m_flColor[2]		= color[2];
			tParticle->m_flColor[3]		= 1.0f;
		}
	}

	if ((flags & FX_BLOODSPRAY_GORE) || (flags & FX_BLOODSPRAY_CLOUD))
	{
		CSmartPtr<CBloodSprayEmitter> pSimple = CBloodSprayEmitter::Create( "bloodgore" );
		if ( !pSimple )
			return;

		pSimple->SetSortOrigin( origin );
		pSimple->SetGravity( 0 );

		PMaterialHandle	hMaterial;

		//
		// Tight blossom of blood at the center.
		//
		if (flags & FX_BLOODSPRAY_GORE)
		{
			hMaterial = g_ParticleMgr.GetPMaterial( "effects/blood_gore" );

			SimpleParticle *pParticle;

			for ( i = 0; i < 6; i++ )
			{
				// Originate from within a circle 'scale' inches in diameter.
				offset = origin + ( 0.5 * scale * normal );
				offset += right * random->RandomFloat( -0.5f, 0.5f ) * scale;
				offset += up * random->RandomFloat( -0.5f, 0.5f ) * scale;

				pParticle = (SimpleParticle *) pSimple->AddParticle( sizeof( SimpleParticle ), hMaterial, offset );

				if ( pParticle != NULL )
				{
					pParticle->m_flLifetime = 0.0f;
					pParticle->m_flDieTime	= 0.3f;

					spread = 0.2f;
					pParticle->m_vecVelocity.Random( -spread, spread );
					pParticle->m_vecVelocity += normal * random->RandomInt( 10, 100 );
					//VectorNormalize( pParticle->m_vecVelocity );

					colorRamp = random->RandomFloat( 0.75f, 1.25f );

					pParticle->m_uchColor[0]	= min( 1.0f, color[0] * colorRamp ) * 255.0f;
					pParticle->m_uchColor[1]	= min( 1.0f, color[1] * colorRamp ) * 255.0f;
					pParticle->m_uchColor[2]	= min( 1.0f, color[2] * colorRamp ) * 255.0f;
					
					pParticle->m_uchStartSize	= random->RandomFloat( scale * 0.25, scale );
					pParticle->m_uchEndSize		= pParticle->m_uchStartSize * 2;
					
					pParticle->m_uchStartAlpha	= random->RandomInt( 200, 255 );
					pParticle->m_uchEndAlpha	= 0;
					
					pParticle->m_flRoll			= random->RandomInt( 0, 360 );
					pParticle->m_flRollDelta	= random->RandomFloat( -4.0f, 4.0f );
				}
			}
		}

		//
		// Diffuse cloud just in front of the exit wound.
		//
		if (flags & FX_BLOODSPRAY_CLOUD)
		{
			hMaterial = g_ParticleMgr.GetPMaterial( "effects/blood_puff" );

			SimpleParticle *pParticle;

			for ( i = 0; i < 6; i++ )
			{
				// Originate from within a circle '2 * scale' inches in diameter.
				offset = origin + ( scale * normal );
				offset += right * random->RandomFloat( -1, 1 ) * scale;
				offset += up * random->RandomFloat( -1, 1 ) * scale;

				pParticle = (SimpleParticle *) pSimple->AddParticle( sizeof( SimpleParticle ), hMaterial, offset );

				if ( pParticle != NULL )
				{
					pParticle->m_flLifetime = 0.0f;
					pParticle->m_flDieTime	= random->RandomFloat( 0.5f, 0.8f);

					spread = 0.5f;
					pParticle->m_vecVelocity.Random( -spread, spread );
					pParticle->m_vecVelocity += normal * random->RandomInt( 100, 200 );

					colorRamp = random->RandomFloat( 0.75f, 1.25f );

					pParticle->m_uchColor[0]	= min( 1.0f, color[0] * colorRamp ) * 255.0f;
					pParticle->m_uchColor[1]	= min( 1.0f, color[1] * colorRamp ) * 255.0f;
					pParticle->m_uchColor[2]	= min( 1.0f, color[2] * colorRamp ) * 255.0f;
					
					pParticle->m_uchStartSize	= random->RandomFloat( scale * 1.5f, scale * 2.0f );
					pParticle->m_uchEndSize		= pParticle->m_uchStartSize * 4;
					
					pParticle->m_uchStartAlpha	= random->RandomInt( 80, 128 );
					pParticle->m_uchEndAlpha	= 0;
					
					pParticle->m_flRoll			= random->RandomInt( 0, 360 );
					pParticle->m_flRollDelta	= random->RandomFloat( -4.0f, 4.0f );
				}
			}
		}
	}

	// TODO: Play a sound?
	//CLocalPlayerFilter filter;
	//C_BaseEntity::EmitSound( filter, SOUND_FROM_WORLD, CHAN_VOICE, "Physics.WaterSplash", 1.0, ATTN_NORM, 0, 100, &origin );
}


//-----------------------------------------------------------------------------
// Purpose: 
// Input  : bloodtype - 
//			r - 
//			g - 
//			b - 
//-----------------------------------------------------------------------------
void GetBloodColor( int bloodtype, unsigned char &r, unsigned char &g, unsigned char &b )
{
	if (bloodtype == BLOOD_COLOR_RED)
	{
		r = 64;
		g = 0;
		b = 0;
	}
	else if ((bloodtype == BLOOD_COLOR_YELLOW) || (bloodtype == BLOOD_COLOR_GREEN))
	{
		r = 195;
		g = 195;
		b = 0;
	}
	else if (bloodtype == BLOOD_COLOR_MECH)
	{
		r = 20;
		g = 20;
		b = 20;
	}
}


//-----------------------------------------------------------------------------
// Purpose: Intercepts the blood spray message.
//-----------------------------------------------------------------------------
void BloodSprayCallback( const CEffectData &data )
{
	unsigned char r = 0;
	unsigned char g = 0;
	unsigned char b = 0;
	GetBloodColor( data.m_nColor, r, g, b );
	FX_BloodSpray( data.m_vOrigin, data.m_vNormal, data.m_flScale, r, g, b, data.m_fFlags );
}

DECLARE_CLIENT_EFFECT( "bloodspray", BloodSprayCallback );

namespace
{
// blood_impact.pcf, blood_impact_red_01 and its four instantaneous children.
// The old particle manager has no DMX operator graph. Use the same emission
// ranges here and read frame coordinates from the original texture sheets.
enum BloodLayer { DUST, MIST, SPRAY, DROPLET, CHUNK };
struct BloodEmitterDef
{
	const char *material;
	int count;
	float lifeMin, lifeMax, radiusMin, radiusMax, drag, gravity;
	int red, green, blue, red2, green2, blue2, alphaMin, alphaMax;
};
const BloodEmitterDef bloodLayers[] =
{
	{ "particle/smoke1/smoke1_nearcull2", 7, .7f,1.2f, 2,3, .125f,5, 205,188,173, 124,106,86, 25,40 },
	{ "effects/blood_core", 2, .25f,.35f, 9,19, .125f,-175, 107,16,16, 14,1,1, 80,255 },
	{ "particle/antlion_goop3/antlion_goop3", 3, 0,0, 8,21, .025f,-400, 93,8,8, 48,9,5, 255,255 },
	{ "particle/particle_glow_03", 40, .2f,.8f, .35f,.65f, .015f,-500, 134,1,1, 27,3,3, 128,200 },
	{ "particle/antlion_goop3/antlion_goop3", 15, .1f,.7f, .3f,2, .1f,-400, 0,0,0, 17,53,81, 255,255 }
};

CParticleSheet smokeSheet, spraySheet;
class CBloodImpactPrecache : public CClientEffect
{
public:
	void Cache( bool precache )
	{
		for ( int i=0; i<ARRAYSIZE( bloodLayers ); ++i )
			if ( i != CHUNK ) ReferenceMaterial( bloodLayers[i].material, precache );
		if ( precache )
		{
			if ( !smokeSheet.Load( "materials/particle/smoke1/smoke1.vtf" ) )
				Warning( "BloodImpact: smoke sprite sheet unavailable\n" );
			if ( !spraySheet.Load( "materials/particle/antlion_goop3/antlion_goop3.vtf" ) )
				Warning( "BloodImpact: spray sprite sheet unavailable\n" );
		}
	}
} precacheBloodImpact;

struct BloodParticle : public Particle
{
	Vector velocity, color;
	float age, lifetime, radius, angle, alpha, fadeTime;
	int layer;
	const CParticleSheet::Sequence *sequence;
	bool flip;
};

class CBloodImpact : public CParticleEffect
{
public:
	CBloodImpact( const Vector &origin ) : CParticleEffect( "blood_impact_red_01" )
	{
		SetSortOrigin( origin );
		SetDynamicallyAllocated();
	}

	void Emit( const Vector &origin, Vector forward )
	{
		if ( VectorNormalize( forward ) == 0 ) forward.Init( 0, 0, 1 );
		Vector right, up;
		VectorVectors( forward, right, up );
		for ( int i=0; i<ARRAYSIZE( bloodLayers ); ++i )
		{
			const BloodEmitterDef &def = bloodLayers[i];
			PMaterialHandle material = GetPMaterial( def.material );
			if ( !material ) continue;
			for ( int j=0; j<def.count; ++j )
			{
				const CParticleSheet::Sequence *seq = NULL;
				if ( i == DUST ) seq = smokeSheet.Get( random->RandomInt( 0, 15 ) );
				if ( i == SPRAY ) seq = spraySheet.Get( random->RandomInt( 0, 5 ) );
				if ( i == CHUNK ) seq = spraySheet.Get( random->RandomInt( 8, 12 ) );
				if ( !seq && (i == DUST || i == SPRAY || i == CHUNK) ) continue;

				Vector dir = RandomVector( -1, 1 );
				VectorNormalize( dir );
				Vector pos = origin;
				if ( i == SPRAY ) pos += dir * FRand( 0, 2 );
				if ( i == DROPLET ) pos += dir * FRand( 4, 8 );
				BloodParticle *p = (BloodParticle *)AddParticle( sizeof( BloodParticle ), material, pos );
				if ( !p ) return;
				p->layer = i;
				p->sequence = seq;
				p->age = 0;
				p->lifetime = i == SPRAY ? seq->count / 35.0f : FRand( def.lifeMin, def.lifeMax );
				p->angle = FRand( 0, 2*M_PI );
				p->fadeTime = i == SPRAY ? FRand( .25f, .5f ) : 0;
				p->flip = i == SPRAY && random->RandomInt( 0, 1 );
				float scale = FRand( 0, 1 );
				if ( i == DROPLET ) scale = powf( scale, .1f );
				p->radius = FLerp( def.radiusMin, def.radiusMax, scale );
				p->alpha = FRand( def.alphaMin, def.alphaMax ) / 255.0f;
				p->color = VecLerp( Vector( def.red, def.green, def.blue ), Vector( def.red2, def.green2, def.blue2 ), FRand( 0, 1 ) ) / 255.0f;
				if ( i == DUST || i == MIST )
					p->velocity = dir*FRand( 3,15 ) + forward*FRand( 10, i == DUST ? 90 : 30 ) + right*FRand( -5,5 ) + up*FRand( -5,5 );
				else if ( i == SPRAY )
					p->velocity = dir*FRand( 0,32 ) + forward*FRand( 26,42 ) + up*FRand( 24,50 );
				else if ( i == DROPLET )
					p->velocity = dir*FRand( 75,150 ) + up*FRand( 30,90 );
				else
					p->velocity = dir*FRand( 50,150 ) + up*FRand( 20,100 );
			}
		}
	}

	bool SimulateAndRender( Particle *particle, ParticleDraw *draw, float &sortKey )
	{
		BloodParticle *p = (BloodParticle *)particle;
		const BloodEmitterDef &def = bloodLayers[p->layer];
		Vector pos;
		TransformParticle( g_ParticleMgr.GetModelView(), p->m_Pos, pos );
		sortKey = pos.z;
		float t = p->age / p->lifetime;
		float radius = p->radius;
		// SpriteCard sizes use eye distance. Fade near the view plane as
		// the legacy renderer lacks depth blending against the camera.
		const float distance = pos.Length();
		float alpha = p->alpha * GetAlphaDistanceFade( pos, 6, 26 );
		switch ( p->layer )
		{
		case DUST:
			radius *= 1 + 3*t;
			alpha *= clamp( (1-t)/.75f, 0.f, 1.f ) * clamp( ( distance*.1f-radius ) / max( .001f, distance*.025f ), 0.f, 1.f );
			break;
		case MIST:
			radius = min( radius * 2 * Bias( t, .75f ), distance*.25f );
			alpha *= min( 1.f, (1-t)*2 );
			break;
		case SPRAY:
			radius = min( radius, distance*.35f );
			alpha *= min( 1.f, (1-t)/p->fadeTime );
			break;
		case DROPLET:
			radius *= 1 - max( 0.f, t-.5f )*.5f;
			alpha *= min( 1.f, (1-t)/.15f );
			break;
		case CHUNK:
			alpha *= min( 1.f, (1-t)*2 ) * GetAlphaDistanceFade( pos, 16, 48 );
			break;
		}
		ParticleUV uv = { 0,0,1,1 };
		if ( p->sequence ) uv = p->sequence->frames[min( (int)(p->age*35), p->sequence->count-1 )];
		RenderParticle_ColorSizeAngle( draw, pos, p->color, alpha, radius, p->angle,
			p->flip ? uv.u1 : uv.u0, uv.v0, p->flip ? uv.u0 : uv.u1, uv.v1 );
		const float dt = draw->GetTimeDelta();
		if ( dt <= 0 ) return true;
		if ( p->layer == SPRAY ) p->angle += DEG2RAD( 4.f ) * dt * (1-t);
		p->velocity *= powf( 1-def.drag, 30*dt );
		p->velocity.z += def.gravity*dt;
		p->m_Pos += p->velocity*dt;
		p->age += dt;
		return p->age < p->lifetime;
	}
};
}

static void BloodImpactCallback( const CEffectData &data )
{
	if ( !cl_show_bloodspray.GetBool() || data.m_nColor != BLOOD_COLOR_RED ) return;
	CSmartPtr<CBloodImpact> effect = new CBloodImpact( data.m_vOrigin );
	effect->Emit( data.m_vOrigin, -data.m_vNormal );
}
DECLARE_CLIENT_EFFECT( "bloodimpact", BloodImpactCallback );
