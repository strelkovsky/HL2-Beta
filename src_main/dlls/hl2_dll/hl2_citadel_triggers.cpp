// Citadel trigger behavior adapted from Orange Box hl2_triggers.cpp.
#include "cbase.h"
#include "triggers.h"
#include "saverestore_utlvector.h"
#include "weapon_physcannon.h"
#include "engine/IEngineSound.h"

void StartEntityDissolve( CBaseEntity *subject );

class CTriggerWeaponStrip : public CBaseTrigger
{
	DECLARE_CLASS( CTriggerWeaponStrip, CBaseTrigger );
public:
	DECLARE_DATADESC();
	void Spawn() { InitTrigger(); }
	void StartTouch( CBaseEntity *other );
private:
	void StripOne( CBaseCombatCharacter *owner, CBaseCombatWeapon *weapon, bool active );
	bool m_bKillWeapons;
};

LINK_ENTITY_TO_CLASS( trigger_weapon_strip, CTriggerWeaponStrip );
BEGIN_DATADESC( CTriggerWeaponStrip )
	DEFINE_KEYFIELD( CTriggerWeaponStrip, m_bKillWeapons, FIELD_BOOLEAN, "KillWeapons" ),
END_DATADESC()

void CTriggerWeaponStrip::StripOne( CBaseCombatCharacter *owner, CBaseCombatWeapon *weapon, bool active )
{
	bool remove = m_bKillWeapons || FClassnameIs( weapon, "weapon_bugbait" );
	QAngle angles;
	VectorAngles( owner->BodyDirection2D(), angles );
	if ( !FClassnameIs( weapon, "weapon_physcannon" ) )
	{
		angles.y += random->RandomFloat( -60, 60 );
		angles.x = random->RandomFloat( -25, 25 );
	}
	Vector dir;
	AngleVectors( angles, &dir );
	Vector velocity = dir * ( active ? random->RandomFloat( 800, 1000 ) : random->RandomFloat( 400, 600 ) );
	owner->Weapon_Drop( weapon, NULL, &velocity );
	if ( remove )
	{
		UTIL_Remove( weapon );
		return;
	}

	// A pickup trigger cannot touch the motion and dissolve triggers.
	weapon->SetRemoveable( false );
	weapon->SetThink( NULL );
	weapon->SetTouch( NULL );
	weapon->RemoveSolidFlags( FSOLID_TRIGGER );
	weapon->Relink();
	DevMsg( 2, "Weapon strip dropped %s\n", weapon->GetClassname() );
}

void CTriggerWeaponStrip::StartTouch( CBaseEntity *other )
{
	CBaseCombatCharacter *owner = other->MyCombatCharacterPointer();
	if ( !owner || !PassesTriggerFilters( other ) || IsTouching( other ) )
		return;
	BaseClass::StartTouch( other );
	// Drop the active weapon last so switching never selects a confiscated gun.
	CBaseCombatWeapon *active = owner->GetActiveWeapon();
	for ( int i = 0; i < owner->WeaponCount(); ++i )
	{
		CBaseCombatWeapon *weapon = owner->GetWeapon( i );
		if ( weapon && weapon != active )
			StripOne( owner, weapon, false );
	}
	if ( active )
		StripOne( owner, active, true );
}

class CTriggerWeaponDissolve : public CBaseTrigger
{
	DECLARE_CLASS( CTriggerWeaponDissolve, CBaseTrigger );
public:
	DECLARE_DATADESC();
	void Spawn() { Precache(); InitTrigger(); }
	void Precache();
	void StartTouch( CBaseEntity *other );
	void DissolveThink();
	void InputStopSound( inputdata_t &data );
private:
	void Beam( CBaseEntity *target, bool charge );
	CUtlVector<EHANDLE> m_weapons;
	string_t m_emitter;
	int m_sprite;
	COutputEvent m_OnDissolveWeapon;
	COutputEvent m_OnChargingPhyscannon;
};

LINK_ENTITY_TO_CLASS( trigger_weapon_dissolve, CTriggerWeaponDissolve );
BEGIN_DATADESC( CTriggerWeaponDissolve )
	DEFINE_KEYFIELD( CTriggerWeaponDissolve, m_emitter, FIELD_STRING, "emittername" ),
	DEFINE_UTLVECTOR( CTriggerWeaponDissolve, m_weapons, FIELD_EHANDLE ),
	DEFINE_THINKFUNC( CTriggerWeaponDissolve, DissolveThink ),
	DEFINE_INPUTFUNC( CTriggerWeaponDissolve, FIELD_VOID, "StopSound", InputStopSound ),
	DEFINE_OUTPUT( CTriggerWeaponDissolve, m_OnDissolveWeapon, "OnDissolveWeapon" ),
	DEFINE_OUTPUT( CTriggerWeaponDissolve, m_OnChargingPhyscannon, "OnChargingPhyscannon" ),
END_DATADESC()

void CTriggerWeaponDissolve::Precache()
{
	BaseClass::Precache();
	m_sprite = PrecacheModel( "sprites/lgtning.vmt" );
	PrecacheScriptSound( "WeaponDissolve.Dissolve" );
	PrecacheScriptSound( "WeaponDissolve.Charge" );
	PrecacheScriptSound( "WeaponDissolve.Beam" );
}

void CTriggerWeaponDissolve::InputStopSound( inputdata_t &data )
{
	StopSound( "WeaponDissolve.Beam" );
	StopSound( "WeaponDissolve.Charge" );
}

void CTriggerWeaponDissolve::StartTouch( CBaseEntity *other )
{
	CBaseCombatWeapon *weapon = dynamic_cast<CBaseCombatWeapon *>( other );
	if ( !weapon || weapon->GetOwner() || !PassesTriggerFilters( other ) || IsTouching( other ) )
		return;
	BaseClass::StartTouch( other );
	EHANDLE handle = weapon;
	if ( m_weapons.Find( handle ) != m_weapons.InvalidIndex() )
		return;
	m_weapons.AddToTail( handle );
	if ( m_weapons.Count() == 1 )
	{
		SetThink( &CTriggerWeaponDissolve::DissolveThink );
		SetNextThink( gpGlobals->curtime + 0.1f );
	}
}

void CTriggerWeaponDissolve::Beam( CBaseEntity *target, bool charge )
{
	CBroadcastRecipientFilter filter;
	CBaseEntity *point = NULL;
	while ( ( point = gEntList.FindEntityByName( point, m_emitter, NULL ) ) != NULL )
	{
		float life = charge ? 4.0f : random->RandomFloat( 2.5f, 4.0f );
		te->BeamEntPoint( filter, 0, 0, &point->GetAbsOrigin(), target->entindex(), NULL,
			m_sprite, 0, 1, 30, life, 16, 4, 0, 8, 255, 255, 255, 255, 16 );
		if ( !charge )
			break;
	}
	EmitSound( "WeaponDissolve.Beam" );
}

void CTriggerWeaponDissolve::DissolveThink()
{
	for ( int i = m_weapons.Count() - 1; i >= 0; --i )
	{
		CBaseCombatWeapon *weapon = dynamic_cast<CBaseCombatWeapon *>( m_weapons[i].Get() );
		if ( !weapon || weapon->GetOwner() || weapon->IsMarkedForDeletion() )
			m_weapons.Remove( i );
	}
	for ( int i = 0; i < m_weapons.Count(); ++i )
	{
		CBaseEntity *weapon = m_weapons[i];
		CWeaponPhysCannon *cannon = dynamic_cast<CWeaponPhysCannon *>( weapon );
		if ( cannon && m_weapons.Count() > 1 )
			continue;
		m_weapons.Remove( i );
		Beam( weapon, cannon != NULL );
		if ( cannon )
		{
			cannon->BeginUpgrade();
			m_OnChargingPhyscannon.FireOutput( this, this );
		}
		else
		{
			weapon->EmitSound( "WeaponDissolve.Dissolve" );
			StartEntityDissolve( weapon );
			m_OnDissolveWeapon.FireOutput( this, this );
		}
		if ( m_weapons.Count() )
			SetNextThink( gpGlobals->curtime + random->RandomFloat( 0.5f, 1.5f ) );
		return;
	}
}

class CTriggerPhysicsTrap : public CBaseTrigger
{
	DECLARE_CLASS( CTriggerPhysicsTrap, CBaseTrigger );
public:
	void Spawn() { InitTrigger(); }
	void StartTouch( CBaseEntity *other )
	{
		if ( other->IsPlayer() || !other->GetBaseAnimating() || !PassesTriggerFilters( other ) || IsTouching( other ) )
			return;
		BaseClass::StartTouch( other );
		CWeaponPhysCannon *cannon = dynamic_cast<CWeaponPhysCannon *>( other );
		if ( cannon )
			cannon->BeginUpgrade();
		else
			StartEntityDissolve( other );
	}
};

LINK_ENTITY_TO_CLASS( trigger_physics_trap, CTriggerPhysicsTrap );
