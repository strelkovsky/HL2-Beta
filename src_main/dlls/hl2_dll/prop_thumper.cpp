// Highway 17 antlion exclusion volumes and animated thumpers.
// Based on the Orange Box prop_thumper and CAntlionRepellant.
#include "cbase.h"
#include "prop_thumper.h"
#include "soundent.h"
#include "soundenvelope.h"
#include "engine/IEngineSound.h"
#include "IEffects.h"

class CAntlionRepellant : public CBaseAnimating
{
public:
	DECLARE_CLASS( CAntlionRepellant, CBaseAnimating );
	DECLARE_DATADESC();
public:
	CAntlionRepellant();
	~CAntlionRepellant();
	bool Contains( const Vector &p ) const
	{
		return m_enabled && m_radius > 0 && (p - GetAbsOrigin()).LengthSqr() <= m_radius * m_radius;
	}
protected:
	virtual void SetEnabled( bool active ) { m_enabled = active; }
	void InputEnable( inputdata_t & ) { SetEnabled( true ); }
	void InputDisable( inputdata_t & ) { SetEnabled( false ); }
	bool m_enabled;
	float m_radius;
};

static CUtlVector<CAntlionRepellant *> s_repellants;

CAntlionRepellant::CAntlionRepellant() : m_enabled(true), m_radius(0)
{
	s_repellants.AddToTail( this );
}

CAntlionRepellant::~CAntlionRepellant()
{
	s_repellants.FindAndRemove( this );
}

bool IsAntlionPositionFree( const Vector &position )
{
	for ( int i = 0; i < s_repellants.Count(); ++i )
		if ( s_repellants[i]->Contains( position ) )
			return false;
	return true;
}

LINK_ENTITY_TO_CLASS( point_antlion_repellant, CAntlionRepellant );
BEGIN_DATADESC( CAntlionRepellant )
	DEFINE_KEYFIELD( CAntlionRepellant, m_radius, FIELD_FLOAT, "repelradius" ),
	DEFINE_FIELD( CAntlionRepellant, m_enabled, FIELD_BOOLEAN ),
	DEFINE_INPUTFUNC( CAntlionRepellant, FIELD_VOID, "Enable", InputEnable ),
	DEFINE_INPUTFUNC( CAntlionRepellant, FIELD_VOID, "Disable", InputDisable ),
END_DATADESC()

class CPropThumper : public CAntlionRepellant
{
public:
	DECLARE_CLASS( CPropThumper, CAntlionRepellant );
	DECLARE_DATADESC();
public:
	void Spawn();
	void Precache();
	void UpdateOnRemove();
	void ThumperThink();
	bool HandleNamedModelEvent( const char *name, animevent_t *event );
protected:
	void SetEnabled( bool active );
private:
	int m_dustScale;
	int m_hammer;
	CSoundPatch *m_motor;
	COutputEvent m_onThumped;
};

LINK_ENTITY_TO_CLASS( prop_thumper, CPropThumper );
BEGIN_DATADESC( CPropThumper )
	DEFINE_KEYFIELD( CPropThumper, m_dustScale, FIELD_INTEGER, "dustscale" ),
	DEFINE_FIELD( CPropThumper, m_hammer, FIELD_INTEGER ),
	DEFINE_SOUNDPATCH( CPropThumper, m_motor ),
	DEFINE_THINKFUNC( CPropThumper, ThumperThink ),
	DEFINE_OUTPUT( CPropThumper, m_onThumped, "OnThumped" ),
END_DATADESC()

void CPropThumper::Precache()
{
	BaseClass::Precache();
	if ( GetModelName() == NULL_STRING )
		SetModelName( AllocPooledString("models/props_combine/CombineThumper002.mdl") );
	engine->PrecacheModel( STRING( GetModelName() ) );
	PrecacheScriptSound( "coast.thumper_ambient" );
	PrecacheScriptSound( "coast.thumper_dust" );
	PrecacheScriptSound( "coast.thumper_hit" );
	PrecacheScriptSound( "coast.thumper_large_hit" );
	PrecacheScriptSound( "coast.thumper_shutdown" );
	PrecacheScriptSound( "coast.thumper_startup" );
}

void CPropThumper::Spawn()
{
	Precache();
	SetModel( STRING( GetModelName() ) );
	SetSolid( SOLID_VPHYSICS );
	SetMoveType( MOVETYPE_NONE );
	VPhysicsInitStatic();
	BaseClass::Spawn();
	m_radius = 1000;
	if ( m_dustScale <= 0 ) m_dustScale = 128;
	m_hammer = LookupAttachment( "hammer" );
	int idle = SelectHeaviestSequence( ACT_IDLE );
	if ( idle >= 0 )
	{
		SetSequence( idle );
		ResetSequenceInfo();
		m_flPlaybackRate = random->RandomFloat( 0, 1 );
	}
	SetThink( &CPropThumper::ThumperThink );
	SetNextThink( gpGlobals->curtime + 1 );
}

void CPropThumper::SetEnabled( bool active )
{
	BaseClass::SetEnabled( active );
	EmitSound( active ? "coast.thumper_startup" : "coast.thumper_shutdown" );
}

void CPropThumper::ThumperThink()
{
	StudioFrameAdvance();
	DispatchAnimEvents( this );
	SetNextThink( gpGlobals->curtime + 0.1f );
	m_flPlaybackRate = clamp( m_flPlaybackRate + (m_enabled ? 0.02f : -0.02f), 0.0f, 1.0f );
	CSoundEnvelopeController &sound = CSoundEnvelopeController::GetController();
	if ( !m_motor )
	{
		CPASAttenuationFilter filter( this );
		m_motor = sound.SoundCreate( filter, entindex(), CHAN_STATIC, "coast.thumper_ambient", ATTN_NORM );
	}
	if ( m_motor )
		sound.Play( m_motor, m_flPlaybackRate > 0 ? 1.0f : 0.0f, m_flPlaybackRate * 100 );
}

void CPropThumper::UpdateOnRemove()
{
	if ( m_motor )
	{
		CSoundEnvelopeController::GetController().SoundDestroy( m_motor );
		m_motor = NULL;
	}
	BaseClass::UpdateOnRemove();
}

bool CPropThumper::HandleNamedModelEvent( const char *name, animevent_t *event )
{
	if ( Q_stricmp( name, "AE_THUMPER_THUMP" ) )
		return BaseClass::HandleNamedModelEvent( name, event );

	Vector origin;
	QAngle angles;
	if ( m_hammer > 0 && GetAttachment( m_hammer, origin, angles ) )
	{
		g_pEffects->Dust( origin, Vector(0,0,1), m_dustScale * m_flPlaybackRate, 32 );
		UTIL_ScreenShake( origin, 10 * m_flPlaybackRate, m_flPlaybackRate, m_flPlaybackRate / 2, m_radius * m_flPlaybackRate, SHAKE_START, false );
	}
	EmitSound( "coast.thumper_dust" );
	CSoundEnt::InsertSound( SOUND_THUMPER, GetAbsOrigin(), m_radius * m_flPlaybackRate, 1.5f, this );
	if ( m_flPlaybackRate >= 0.7f )
	{
		EmitSound( m_dustScale == 128 ? "coast.thumper_hit" : "coast.thumper_large_hit" );
		m_onThumped.FireOutput( this, this );
	}
	return true;
}
