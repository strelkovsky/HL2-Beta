//========= Copyright © 1996-2001, Valve LLC, All rights reserved. ============
//
// Purpose: 
//
//=============================================================================

#include "cbase.h"
#include "basehlcombatweapon.h"
#include "player.h"
#include "gamerules.h"
#include "grenade_frag.h"
#include "npcevent.h"
#include "engine/IEngineSound.h"
#include "items.h"
#include "in_buttons.h"
#include "baseviewmodel_shared.h"

#define GRENADE_TIMER	3.0f //Seconds

//-----------------------------------------------------------------------------
// Fragmentation grenades
//-----------------------------------------------------------------------------
class CWeaponFrag: public CBaseHLCombatWeapon
{
	DECLARE_CLASS( CWeaponFrag, CBaseHLCombatWeapon );
public:
	DECLARE_SERVERCLASS();

	void	Precache( void );
	void	Operator_HandleAnimEvent( animevent_t *pEvent, CBaseCombatCharacter *pOperator );
	void	PrimaryAttack( void );
	void	SecondaryAttack( void );
	void	DecrementAmmo( CBaseCombatCharacter *pOwner );
	void	ItemPostFrame( void );

	bool	Deploy( void );
	bool	Holster( void );

	int		CapabilitiesGet( void ) { return bits_CAP_WEAPON_RANGE_ATTACK1; }
	
	bool	Reload( void );

private:
	void	BeginThrow( int button, Activity activity );
	void	CheckThrowPosition( CBasePlayer *pPlayer, const Vector &start, Vector &src );
	void	ThrowGrenade( CBasePlayer *pPlayer );
	void	RollGrenade( CBasePlayer *pPlayer );
	void	LobGrenade( CBasePlayer *pPlayer );

	int		m_iThrowButton;
	bool	m_bDrawbackFinished;
	bool	m_bRedraw;	//Draw the weapon again after throwing a grenade

	DECLARE_DATADESC();
};


BEGIN_DATADESC( CWeaponFrag )
	DEFINE_FIELD( CWeaponFrag, m_iThrowButton, FIELD_INTEGER ),
	DEFINE_FIELD( CWeaponFrag, m_bDrawbackFinished, FIELD_BOOLEAN ),
	DEFINE_FIELD( CWeaponFrag, m_bRedraw, FIELD_BOOLEAN ),
END_DATADESC()

/*
acttable_t	CWeaponFrag::m_acttable[] = 
{
	{ ACT_RANGE_ATTACK1, ACT_RANGE_ATTACK_SLAM, true },
};

IMPLEMENT_ACTTABLE(CWeaponFrag);
*/

IMPLEMENT_SERVERCLASS_ST(CWeaponFrag, DT_WeaponFrag)
END_SEND_TABLE()

LINK_ENTITY_TO_CLASS( weapon_frag, CWeaponFrag );
PRECACHE_WEAPON_REGISTER(weapon_frag);

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CWeaponFrag::Precache( void )
{
	BaseClass::Precache();

	UTIL_PrecacheOther( "npc_grenade_frag" );
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
bool CWeaponFrag::Deploy( void )
{
	m_bRedraw = false;

	m_iThrowButton = 0;
	m_bDrawbackFinished = false;
	return BaseClass::Deploy();
}

//-----------------------------------------------------------------------------
// Purpose: 
// Output : Returns true on success, false on failure.
//-----------------------------------------------------------------------------
bool CWeaponFrag::Holster( void )
{
	m_bRedraw = false;

	m_iThrowButton = 0;
	m_bDrawbackFinished = false;
	return BaseClass::Holster();
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : *pEvent - 
//			*pOperator - 
//-----------------------------------------------------------------------------
void CWeaponFrag::Operator_HandleAnimEvent( animevent_t *pEvent, CBaseCombatCharacter *pOperator )
{
	CBasePlayer *pOwner = ToBasePlayer( GetOwner() );
	if ( !pOwner )
		return;

	switch ( pEvent->event )
	{
	case EVENT_WEAPON_SEQUENCE_FINISHED:
		m_bDrawbackFinished = m_iThrowButton != 0;
		return;
	case EVENT_WEAPON_THROW:
		ThrowGrenade( pOwner );
		EmitSound( "WeaponFrag.Throw" );
		break;
	case EVENT_WEAPON_THROW2:
		RollGrenade( pOwner );
		break;
	case EVENT_WEAPON_THROW3:
		LobGrenade( pOwner );
		break;
	default:
		BaseClass::Operator_HandleAnimEvent( pEvent, pOperator );
		return;
	}

	m_flNextPrimaryAttack = m_flNextSecondaryAttack = gpGlobals->curtime + 0.5f;
	m_flTimeWeaponIdle = FLT_MAX;
	DecrementAmmo( pOwner );
}

//-----------------------------------------------------------------------------
// Purpose: 
// Output : Returns true on success, false on failure.
//-----------------------------------------------------------------------------
bool CWeaponFrag::Reload( void )
{
	if ( ( m_bRedraw ) && ( m_flNextPrimaryAttack <= gpGlobals->curtime ) && ( m_flNextSecondaryAttack <= gpGlobals->curtime ) )
	{
		//Redraw the weapon
		SendWeaponAnim( ACT_VM_DRAW );

		//Update our times
		m_flNextPrimaryAttack	= gpGlobals->curtime + SequenceDuration();
		m_flNextSecondaryAttack	= gpGlobals->curtime + SequenceDuration();
		m_flTimeWeaponIdle = gpGlobals->curtime + SequenceDuration();

		//Mark this as done
		m_bRedraw = false;
	}

	return true;
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CWeaponFrag::BeginThrow( int button, Activity activity )
{
	if ( m_bRedraw || m_iThrowButton || !HasPrimaryAmmo() || !ToBasePlayer( GetOwner() ) )
		return;

	m_iThrowButton = button;
	m_bDrawbackFinished = false;
	SendWeaponAnim( activity );
	m_flTimeWeaponIdle = FLT_MAX;
}

void CWeaponFrag::SecondaryAttack( void )
{
	BeginThrow( IN_ATTACK2, ACT_VM_PULLBACK_LOW );
}

void CWeaponFrag::PrimaryAttack( void )
{
	BeginThrow( IN_ATTACK, ACT_VM_PULLBACK_HIGH );
}

void CWeaponFrag::DecrementAmmo( CBaseCombatCharacter *pOwner )
{
	pOwner->RemoveAmmo( 1, m_iPrimaryAmmoType );
	if (pOwner->GetAmmoCount(m_iPrimaryAmmoType) <= 0)
	{
		pOwner->Weapon_Drop( this );
		UTIL_Remove(this);
	}
}

void CWeaponFrag::ItemPostFrame( void )
{
	CBasePlayer *pOwner = ToBasePlayer( GetOwner() );
	if ( !pOwner )
		return;

	if ( m_iThrowButton )
	{
		// The pin animation must reach event 3900 even for a quick click.
		if ( m_bDrawbackFinished && !(pOwner->m_nButtons & m_iThrowButton) )
		{
			Activity throwActivity = ACT_VM_THROW;
			if ( m_iThrowButton == IN_ATTACK2 )
				throwActivity = (pOwner->m_nButtons & IN_DUCK) ? ACT_VM_SECONDARYATTACK : ACT_VM_HAULBACK;

			m_iThrowButton = 0;
			m_bDrawbackFinished = false;
			SendWeaponAnim( throwActivity );
			m_flNextPrimaryAttack = m_flNextSecondaryAttack = gpGlobals->curtime + SequenceDuration();
		}
		return;
	}

	BaseClass::ItemPostFrame();
	if ( m_bRedraw && HasPrimaryAmmo() )
	{
		CBaseViewModel *view = pOwner->GetViewModel( m_nViewModelIndex );
		if ( !view || view->IsSequenceFinished() )
			Reload();
	}
}

static const float GRENADE_RADIUS = 4.0f;

void CWeaponFrag::CheckThrowPosition( CBasePlayer *pPlayer, const Vector &start, Vector &src )
{
	// Leave room for the grenade even when throwing flush against a wall.
	const float size = GRENADE_RADIUS + 2.0f;
	const Vector extent( size, size, size );
	trace_t tr;
	UTIL_TraceHull( start, src, -extent, extent, pPlayer->PhysicsSolidMaskForEntity(),
		pPlayer, pPlayer->GetCollisionGroup(), &tr );
	if ( tr.fraction < 1.0f || tr.startsolid )
		src = tr.endpos;
}

void CWeaponFrag::ThrowGrenade( CBasePlayer *pPlayer )
{
	Vector	vecSrc = pPlayer->EyePosition();
	Vector	vForward, vRight;

	pPlayer->EyeVectors( &vForward, &vRight, NULL );
	vecSrc += vForward * 18.0f + vRight * 8.0f;

	CheckThrowPosition( pPlayer, pPlayer->EyePosition(), vecSrc );
	vForward[2] += 0.1f;

	Vector vecThrow;
	pPlayer->GetVelocity( &vecThrow, NULL );
	vecThrow += vForward * 1200;
	Fraggrenade_Create( vecSrc, vec3_angle, vecThrow, AngularImpulse(600,random->RandomInt(-1200,1200),0), pPlayer, GRENADE_TIMER );

	m_bRedraw = true;
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : *pPlayer - 
//-----------------------------------------------------------------------------
void CWeaponFrag::LobGrenade( CBasePlayer *pPlayer )
{
	Vector	vecSrc = pPlayer->EyePosition();
	Vector	vForward, vRight;

	pPlayer->EyeVectors( &vForward, &vRight, NULL );
	vecSrc += vForward * 18.0f + vRight * 8.0f + Vector( 0, 0, -8 );
	
	CheckThrowPosition( pPlayer, pPlayer->EyePosition(), vecSrc );
	Vector vecThrow;
	pPlayer->GetVelocity( &vecThrow, NULL );
	vecThrow += vForward * 350 + Vector( 0, 0, 50 );
	Fraggrenade_Create( vecSrc, vec3_angle, vecThrow, AngularImpulse(200,random->RandomInt(-600,600),0), pPlayer, GRENADE_TIMER );

	// Play throw sound
	EmitSound( "WeaponFrag.Throw" );

	m_bRedraw = true;
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : *pPlayer - 
//-----------------------------------------------------------------------------
void CWeaponFrag::RollGrenade( CBasePlayer *pPlayer )
{
	Vector vecSrc( pPlayer->WorldSpaceCenter().x, pPlayer->WorldSpaceCenter().y, pPlayer->GetAbsMins().z + GRENADE_RADIUS );
	Vector vecFacing = pPlayer->BodyDirection2D( );
	// no up/down direction
	vecFacing.z = 0;
	VectorNormalize( vecFacing );
	trace_t tr;
	UTIL_TraceLine( vecSrc, vecSrc - Vector(0,0,16), MASK_PLAYERSOLID, pPlayer, COLLISION_GROUP_NONE, &tr );
	if ( tr.fraction != 1.0 )
	{
		// compute forward vec parallel to floor plane and roll grenade along that
		Vector tangent;
		CrossProduct( vecFacing, tr.plane.normal, tangent );
		CrossProduct( tr.plane.normal, tangent, vecFacing );
	}
	vecSrc += vecFacing * 18.0f;
	CheckThrowPosition( pPlayer, pPlayer->WorldSpaceCenter(), vecSrc );
	Vector vecThrow;
	pPlayer->GetVelocity( &vecThrow, NULL );
	vecThrow += vecFacing * 700.0f;
	// put it on its side
	QAngle orientation(0,pPlayer->GetLocalAngles().y,-90);
	// roll it
	AngularImpulse rotSpeed(0,0,720);
	Fraggrenade_Create( vecSrc, orientation, vecThrow, rotSpeed, pPlayer, GRENADE_TIMER );

	// Play throw sound
	EmitSound( "WeaponFrag.Roll" );

	m_bRedraw = true;
}

