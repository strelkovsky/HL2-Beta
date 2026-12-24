#include "cbase.h"
#include "baseanimating.h"
#include "tier0/memdbgon.h"

// The pre-landed variant used on Highway 17. Flight and payload launch
// require a separate trajectory simulation and are not static props.
class CLandedHeadcrabCanister : public CBaseAnimating
{
	DECLARE_CLASS( CLandedHeadcrabCanister, CBaseAnimating );
	DECLARE_DATADESC();
	enum { START_IMPACTED = 0x1000, WAIT_TO_OPEN = 0x4000 };
public:
	void Precache()
	{
		BaseClass::Precache();
		PrecacheModel( "models/props_combine/headcrabcannister01b.mdl" );
		PrecacheScriptSound( "HeadcrabCanister.AfterLanding" );
	}

	void Spawn()
	{
		if ( !HasSpawnFlags( START_IMPACTED ) || HasSpawnFlags( WAIT_TO_OPEN ) )
		{
			Warning( "env_headcrabcanister: airborne or delayed opening is not supported yet\n" );
			UTIL_Remove( this );
			return;
		}
		Precache();
		SetModel( "models/props_combine/headcrabcannister01b.mdl" );
		SetMoveType( MOVETYPE_NONE );
		SetSolid( SOLID_VPHYSICS );
		VPhysicsInitStatic();
		m_fEffects |= EF_NOINTERP;
		ResetSequence( LookupSequence( "idle_open" ) );
		EmitSound( "HeadcrabCanister.AfterLanding" );
		m_OnOpened.FireOutput( this, this );
	}

	void UpdateOnRemove()
	{
		StopSound( "HeadcrabCanister.AfterLanding" );
		BaseClass::UpdateOnRemove();
	}
private:
	COutputEvent m_OnOpened;
};

LINK_ENTITY_TO_CLASS( env_headcrabcanister, CLandedHeadcrabCanister );
BEGIN_DATADESC( CLandedHeadcrabCanister )
	DEFINE_OUTPUT( CLandedHeadcrabCanister, m_OnOpened, "OnOpened" ),
END_DATADESC()
