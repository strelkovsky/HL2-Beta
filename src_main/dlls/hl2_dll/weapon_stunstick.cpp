//========= Copyright © 1996-2001, Valve LLC, All rights reserved. ============
//
// Purpose:		Stun Stick- beating stick with a zappy end
//
// $NoKeywords: $
//=============================================================================

#include "cbase.h"
#include "basehlcombatweapon.h"
#include "player.h"
#include "gamerules.h"
#include "ammodef.h"
#include "mathlib.h"
#include "in_buttons.h"
#include "soundent.h"
#include "BaseBludgeonWeapon.h"
#include "decals.h"
#include "AI_BaseNPC.h"
#include "npcevent.h"
#include "npc_metropolice.h"

#define	STUNSTICK_RANGE		48
#define	STUNSTICK_REFIRE	0.6f

ConVar    sk_plr_dmg_stunstick	( "sk_plr_dmg_stunstick","0");
ConVar    sk_npc_dmg_stunstick	( "sk_npc_dmg_stunstick","0");

//-----------------------------------------------------------------------------
// CWeaponStunStick
//-----------------------------------------------------------------------------

class CWeaponStunStick : public CBaseHLBludgeonWeapon
{
	DECLARE_CLASS( CWeaponStunStick, CBaseHLBludgeonWeapon );
public:

	CWeaponStunStick();
	void SetStunState( bool state );
	bool GetStunState() const { return m_bActive; }
	DECLARE_DATADESC();

	DECLARE_SERVERCLASS();

	float		GetRange( void )		{ return STUNSTICK_RANGE; }
	float		GetFireRate( void )		{ return STUNSTICK_REFIRE; }

	void		ImpactEffect( trace_t &traceHit );

	float		GetDamageForActivity( Activity hitActivity );

	void		SecondaryAttack( void )	{}
	DECLARE_ACTTABLE();

	void Operator_HandleAnimEvent( animevent_t *pEvent, CBaseCombatCharacter *pOperator );
private:
	CNetworkVar( bool, m_bActive );
};

BEGIN_DATADESC( CWeaponStunStick )
	DEFINE_FIELD( CWeaponStunStick, m_bActive, FIELD_BOOLEAN ),
END_DATADESC()

IMPLEMENT_SERVERCLASS_ST(CWeaponStunStick, DT_WeaponStunStick)
	SendPropInt( SENDINFO( m_bActive ), 1, SPROP_UNSIGNED ),
END_SEND_TABLE()

LINK_ENTITY_TO_CLASS( weapon_stunstick, CWeaponStunStick );
PRECACHE_WEAPON_REGISTER( weapon_stunstick );

acttable_t CWeaponStunStick::m_acttable[] = 
{
	{ ACT_MELEE_ATTACK1, ACT_MELEE_ATTACK_SWING, true },
};

IMPLEMENT_ACTTABLE(CWeaponStunStick);

//-----------------------------------------------------------------------------
// Constructor
//-----------------------------------------------------------------------------
CWeaponStunStick::CWeaponStunStick( void )
{
	m_bActive = false;
}

void CWeaponStunStick::SetStunState( bool state )
{
	if ( m_bActive == state ) return;
	m_bActive = state;
	EmitSound( state ? "Weapon_StunStick.Activate" : "Weapon_StunStick.Deactivate" );
}

bool SetPoliceStunstickState( CBaseCombatWeapon *weapon, bool state )
{
	CWeaponStunStick *stick = dynamic_cast<CWeaponStunStick *>( weapon );
	if ( !stick ) return false;
	stick->SetStunState( state );
	return true;
}

bool PoliceStunstickActive( CBaseCombatWeapon *weapon )
{
	CWeaponStunStick *stick = dynamic_cast<CWeaponStunStick *>( weapon );
	return stick && stick->GetStunState();
}

//-----------------------------------------------------------------------------
// Purpose: Get the damage amount for the animation we're doing
// Input  : hitActivity - currently played activity
// Output : Damage amount
//-----------------------------------------------------------------------------
float CWeaponStunStick::GetDamageForActivity( Activity hitActivity )
{
	if ( ( GetOwner() != NULL ) && ( GetOwner()->IsPlayer() ) )
		return sk_plr_dmg_stunstick.GetFloat();
	
	return sk_npc_dmg_stunstick.GetFloat();
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CWeaponStunStick::ImpactEffect( trace_t &traceHit )
{
	//Glowing spark effect for hit
	//UTIL_DecalTrace( &m_trLineHit, "PlasmaGlowFade" );
	
	//FIXME: need new decals
	UTIL_ImpactTrace( &traceHit, DMG_CLUB );
}

void CWeaponStunStick::Operator_HandleAnimEvent( animevent_t *pEvent, CBaseCombatCharacter *pOperator )
{
	switch( pEvent->event )
	{
		case EVENT_WEAPON_MELEE_HIT:
		{
			// Match the release swing: trace from the weapon's shoot position
			// towards the enemy rather than starting a large hull inside the NPC.
			Vector direction;
			AngleVectors( pOperator->GetAbsAngles(), &direction );
			CAI_BaseNPC *npc = pOperator->MyNPCPointer();
			CBaseEntity *enemy = npc ? npc->GetEnemy() : NULL;
			Vector start = pOperator->Weapon_ShootPosition();
			if ( enemy )
			{
				Vector delta = enemy->WorldSpaceCenter() - start;
				VectorNormalize( delta );
				Vector facing2d(direction.x, direction.y, 0), delta2d(delta.x, delta.y, 0);
				VectorNormalize( facing2d ); VectorNormalize( delta2d );
				if ( DotProduct(facing2d, delta2d) > 0.8f ) direction = delta;
			}
			CBaseEntity *pHurt = pOperator->CheckTraceHullAttack( start, start + direction * 32.0f,
				Vector(-16,-16,-40), Vector(16,16,16), sk_npc_dmg_stunstick.GetFloat(), DMG_SHOCK | DMG_CLUB );

			// The wide release swing can begin inside level geometry when the
			// officer stands against a wall. Fall back to a clear, short ray;
			// it must hit the current hostile enemy directly.
			if ( !pHurt && enemy && pOperator->IRelationType(enemy) == D_HT )
			{
				trace_t trace;
				UTIL_TraceLine( start, start + direction * 48.0f, MASK_SHOT_HULL,
					pOperator, COLLISION_GROUP_NONE, &trace );
				if ( !trace.startsolid && trace.m_pEnt == enemy )
				{
					CTakeDamageInfo damage( pOperator, pOperator, sk_npc_dmg_stunstick.GetFloat(), DMG_SHOCK | DMG_CLUB );
					CalculateMeleeDamageForce( &damage, direction, start );
					enemy->TakeDamage( damage );
					pHurt = enemy;
				}
			}

			// did I hit someone?
			if ( pHurt )
			{
				CNPC_MetroPolice *cop = dynamic_cast<CNPC_MetroPolice *>( pOperator );
				if ( cop && pHurt->IsPlayer() )
					cop->StunnedTarget( pHurt );
				// play sound
				WeaponSound( MELEE_HIT );
				// punch angles
				// do effect?
			}
			else
			{
				WeaponSound( MELEE_MISS );
			}
		}
		break;
		default:
			BaseClass::Operator_HandleAnimEvent( pEvent, pOperator );
			break;
	}
}
