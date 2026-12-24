// Orange Box combine ball glow and eight-sample motion trail.
#include "cbase.h"
#include "materialsystem/IMaterial.h"
#include "cdll_util.h"
#include "ClientEffectPrecacheSystem.h"
#include "tier0/memdbgon.h"

extern void DrawHalo( IMaterial *material, const Vector &origin, float scale, const float *color );

CLIENTEFFECT_REGISTER_BEGIN( PrecacheAR2Ball )
	CLIENTEFFECT_MATERIAL( "effects/ar2_altfire1" )
	CLIENTEFFECT_MATERIAL( "effects/ar2_altfire1b" )
	CLIENTEFFECT_MATERIAL( "effects/combinemuzzle1" )
CLIENTEFFECT_REGISTER_END()

class C_PropCombineBall : public C_BaseAnimating
{
	DECLARE_CLASS( C_PropCombineBall, C_BaseAnimating );
public:
	DECLARE_CLIENTCLASS();
	C_PropCombineBall() : m_body("effects/ar2_altfire1"), m_blur("effects/ar2_altfire1b"),
		m_glow("effects/combinemuzzle1"), m_started(false) {}
	RenderGroup_t GetRenderGroup() { return RENDER_GROUP_TRANSLUCENT_ENTITY; }
	bool IsTransparent() { return true; }
	int DrawModel( int flags )
	{
		const Vector pos = GetAbsOrigin();
		Vector dir = m_started ? pos - m_last : vec3_origin;
		m_started = true;
		m_last = pos;
		const float distance = VectorNormalize( dir );
		const float speed = min( distance, 32.0f );
		const float step = min( speed * 0.5f, 4.0f );
		const float strength = clamp( (speed - 4.0f) / 28.0f, 0.0f, 1.0f );
		float pulse = sinf( gpGlobals->curtime * 25.0f );
		Halo( m_glow, pos, m_flRadius * (2.0f + 0.5f * pulse), 0.25f + 0.05f * pulse );
		for ( int i = 0; i < 8 && strength > 0; ++i )
			Halo( m_blur, pos - dir * ((i+1) * step), m_flRadius, strength * (1.0f - i / 12.0f) );
		Halo( m_body, pos, m_flRadius + pulse, 1.0f );
		return 1;
	}
private:
	void Halo( IMaterial *material, const Vector &pos, float size, float alpha )
	{
		if ( !material ) return;
		float tint[3] = { alpha, alpha, alpha };
		materials->Bind( material, this );
		DrawHalo( material, pos, size, tint );
	}
	CMaterialReference m_body, m_blur, m_glow;
	bool m_started;
	Vector m_last;
	float m_flRadius;
};

IMPLEMENT_CLIENTCLASS_DT( C_PropCombineBall, DT_PropCombineBall, CPropCombineBall )
	RecvPropFloat( RECVINFO( m_flRadius ) ),
END_RECV_TABLE()
