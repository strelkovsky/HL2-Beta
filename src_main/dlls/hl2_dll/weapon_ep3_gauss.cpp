//========= Copyright (c) 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose:		Gauss
//
// $NoKeywords: $
//=============================================================================//

#include "cbase.h"
#include "basehlcombatweapon.h"
#include "baseviewmodel.h"
#include "player.h"
#include "gamerules.h"
#include "in_buttons.h"
#include "vstdlib/random.h"
#include "soundenvelope.h"
#include "soundent.h"
#include "shake.h"
#include "beam_shared.h"
#include "IEffects.h"
#include "tier0/memdbgon.h"

static ConVar gauss_debug("ep3_gauss_debug","0");
extern ConVar sk_plr_dmg_gauss;

//-----------------------------------------------------------------------------
// CWeaponEP3Gauss
//-----------------------------------------------------------------------------


class CWeaponEP3Gauss : public CBaseHLCombatWeapon
{
	DECLARE_CLASS( CWeaponEP3Gauss, CBaseHLCombatWeapon );

	DECLARE_SERVERCLASS();
	DECLARE_DATADESC();

public:

	CWeaponEP3Gauss( void );

	void	Precache( void );
	void	PrimaryAttack( void );
	void ItemPostFrame();
	void UpdateOnRemove();
	void	SecondaryAttack( void );
	void	WeaponIdle( void );
	void	AddViewKick( void );
	bool	Deploy( void );
	bool	Holster( CBaseCombatWeapon *pSwitchingTo = NULL );

private:
	void	StopSpinSound( void );
	float	GetFullChargeTime( void );
	void	StartFire( void );
	void	Fire( Vector vecOrigSrc, Vector vecDir, float flDamage );

private:
	int		m_nAttackState;
	bool	m_bPrimaryFire;
	float	m_flStartCharge;
	float	m_flAmmoStartCharge;
	float	m_flPlayAftershock;
	float	m_flNextAmmoBurn;	// while charging, when to absorb another unit of player's ammo?

	CSoundPatch	*m_sndCharge;
};

LINK_ENTITY_TO_CLASS( weapon_ep3_gauss, CWeaponEP3Gauss );

PRECACHE_WEAPON_REGISTER( weapon_ep3_gauss );

BEGIN_DATADESC( CWeaponEP3Gauss )
	DEFINE_FIELD( CWeaponEP3Gauss, m_nAttackState, FIELD_INTEGER ),
	DEFINE_FIELD( CWeaponEP3Gauss, m_bPrimaryFire,	FIELD_BOOLEAN ),
	DEFINE_FIELD( CWeaponEP3Gauss, m_flStartCharge,	FIELD_TIME ),
	DEFINE_FIELD( CWeaponEP3Gauss, m_flAmmoStartCharge,	FIELD_TIME ),
	DEFINE_FIELD( CWeaponEP3Gauss, m_flPlayAftershock,	FIELD_TIME ),
	DEFINE_FIELD( CWeaponEP3Gauss, m_flNextAmmoBurn,	FIELD_TIME ),
	DEFINE_SOUNDPATCH( CWeaponEP3Gauss, m_sndCharge ),
END_DATADESC()

IMPLEMENT_SERVERCLASS_ST(CWeaponEP3Gauss, DT_WeaponEP3Gauss)
END_SEND_TABLE()

//-----------------------------------------------------------------------------
// Purpose: Constructor
//-----------------------------------------------------------------------------
CWeaponEP3Gauss::CWeaponEP3Gauss( void )
{
	m_bReloadsSingly	= false;
	m_bFiresUnderwater	= false;

	m_bPrimaryFire		= false;
	m_nAttackState		= 0;
	m_sndCharge			= NULL;
}

//-----------------------------------------------------------------------------
// Purpose:
//-----------------------------------------------------------------------------
void CWeaponEP3Gauss::Precache( void )
{
	PrecacheModel( "sprites/smoke.vmt" );
    PrecacheScriptSound( "Weapon_Gauss.Special2" );
    PrecacheScriptSound( "Weapon_Gauss.Single" );
    PrecacheScriptSound( "Weapon_Gauss.Special1" );
    BaseClass::Precache();
}

float CWeaponEP3Gauss::GetFullChargeTime( void )
{
	if ( g_pGameRules->IsMultiplayer() )
	{
		return 1.5;
	}
	else
	{
		return 4;
	}
}

//-----------------------------------------------------------------------------
// Purpose:
//-----------------------------------------------------------------------------
void CWeaponEP3Gauss::PrimaryAttack( void )
{
	CBasePlayer *pPlayer = ToBasePlayer( GetOwner() );
	if ( !pPlayer )
	{
		return;
	}

	if ( pPlayer->GetAmmoCount( m_iPrimaryAmmoType ) < 2 )
	{
		WeaponSound( EMPTY );
		pPlayer->SetNextAttack( gpGlobals->curtime + 0.5 );
		return;
	}

//FIXME	pPlayer->m_iWeaponVolume = GAUSS_PRIMARY_FIRE_VOLUME;
	m_bPrimaryFire = true;

	pPlayer->RemoveAmmo( 2, m_iPrimaryAmmoType );

	StartFire();
	m_nAttackState = 0;
	SetWeaponIdleTime( gpGlobals->curtime + 1.0 );
	pPlayer->SetNextAttack( gpGlobals->curtime + 0.2 );
}

//-----------------------------------------------------------------------------
// Purpose:
//-----------------------------------------------------------------------------
void CWeaponEP3Gauss::SecondaryAttack( void )
{
	CBasePlayer *pPlayer = ToBasePlayer( GetOwner() );

	if ( !pPlayer )
	{
		return;
	}

	// don't fire underwater
	if ( pPlayer->GetWaterLevel() == 3 )
	{
		if ( m_nAttackState != 0 )
		{
			EmitSound( "Weapon_Gauss.Special2" );
			SendWeaponAnim( ACT_VM_IDLE );
			m_nAttackState = 0;
			StopSpinSound();
		}
		else
		{
			WeaponSound( EMPTY );
		}

		m_flNextSecondaryAttack = m_flNextPrimaryAttack = gpGlobals->curtime + 0.5;
		return;
	}

	if ( m_nAttackState == 0 )
	{
		if ( pPlayer->GetAmmoCount( m_iPrimaryAmmoType ) <= 0 )
		{
			WeaponSound( EMPTY );
			pPlayer->SetNextAttack( gpGlobals->curtime + 0.5 );
			return;
		}

		m_bPrimaryFire = false;

		pPlayer->RemoveAmmo( 1, m_iPrimaryAmmoType );	// take one ammo just to start the spin
		m_flNextAmmoBurn = gpGlobals->curtime + 0.5f;

		// spin up
//FIXME		pPlayer->m_iWeaponVolume = GAUSS_PRIMARY_CHARGE_VOLUME;

		SendWeaponAnim( ACT_VM_PRIMARYATTACK );
		m_nAttackState = 1;
		SetWeaponIdleTime( gpGlobals->curtime + 0.5 );
		m_flStartCharge = gpGlobals->curtime;
		m_flAmmoStartCharge = gpGlobals->curtime + GetFullChargeTime();

		//Start looping sound
		if ( m_sndCharge == NULL )
		{
			CPASAttenuationFilter filter( this );
			m_sndCharge	= (CSoundEnvelopeController::GetController()).SoundCreate( filter, entindex(), CHAN_WEAPON, "weapons/gauss/chargeloop.wav", ATTN_NORM );
		}

		if ( m_sndCharge != NULL )
		{
			(CSoundEnvelopeController::GetController()).Play( m_sndCharge, 1.0f, 110 );
		}
	}
	else if (m_nAttackState == 1)
	{
		if ( HasWeaponIdleTimeElapsed() )
		{
			SendWeaponAnim( ACT_VM_IDLE );
			m_nAttackState = 2;
		}
	}
	else
	{
		// during the charging process, eat one bit of ammo every once in a while
		if ( gpGlobals->curtime >= m_flNextAmmoBurn && gpGlobals->curtime < m_flAmmoStartCharge )
		{
			pPlayer->RemoveAmmo( 1, m_iPrimaryAmmoType );

			if ( g_pGameRules->IsMultiplayer() )
			{
				m_flNextAmmoBurn = gpGlobals->curtime + 0.1;
			}
			else
			{
				m_flNextAmmoBurn = gpGlobals->curtime + 0.3;
			}
		}

		if ( pPlayer->GetAmmoCount( m_iPrimaryAmmoType ) <= 0 )
		{
			// out of ammo! force the gun to fire
			StartFire();
			m_nAttackState = 0;
			SetWeaponIdleTime( gpGlobals->curtime + 1.0 );
			pPlayer->SetNextAttack( gpGlobals->curtime + 1 );
			return;
		}

		int pitch = ( gpGlobals->curtime - m_flStartCharge ) * ( 150 / GetFullChargeTime() ) + 100;
		if ( pitch > 250 )
			 pitch = 250;

		// ALERT( at_console, "%d %d %d\n", m_nAttackState, m_iSoundState, pitch );

//		if ( m_iSoundState == 0 )
//			ALERT( at_console, "sound state %d\n", m_iSoundState );

		if ( m_sndCharge != NULL )
		{
			(CSoundEnvelopeController::GetController()).SoundChangePitch( m_sndCharge, pitch, 0 );
		}

//FIXME		m_pPlayer->m_iWeaponVolume = GAUSS_PRIMARY_CHARGE_VOLUME;

		// m_flTimeWeaponIdle = gpGlobals->curtime + 0.1;
		if ( m_flStartCharge < gpGlobals->curtime - 10 )
		{
			// Player charged up too long. Zap him.
			EmitSound( "Weapon_Gauss.Special2" );
			EmitSound( "Weapon_Gauss.Special2" );

			m_nAttackState = 0;
			SetWeaponIdleTime( gpGlobals->curtime + 1.0 );
			pPlayer->SetNextAttack( gpGlobals->curtime + 1.0 );

			// Add DMG_CRUSH because we don't want any physics force
			pPlayer->TakeDamage( CTakeDamageInfo( this, this, 50, DMG_SHOCK | DMG_CRUSH ) );

			color32 gaussDamage = {255,128,0,128};
			UTIL_ScreenFade( pPlayer, gaussDamage, 2, 0.5, FFADE_IN );

			SendWeaponAnim( ACT_VM_IDLE );

			StopSpinSound();
			// Player may have been killed and this weapon dropped, don't execute any more code after this!
			return;
		}
	}
}

//=========================================================
// StartFire- since all of this code has to run and then
// call Fire(), it was easier at this point to rip it out
// of weaponidle() and make its own function then to try to
// merge this into Fire(), which has some identical variable names
//=========================================================
void CWeaponEP3Gauss::StartFire( void )
{
	float flDamage;

	CBasePlayer *pPlayer = ToBasePlayer( GetOwner() );

	if ( !pPlayer )
	{
		return;
	}

	Vector vecAiming	= pPlayer->GetAutoaimVector( 0 );
	Vector vecSrc		= pPlayer->Weapon_ShootPosition( );

	if ( gpGlobals->curtime - m_flStartCharge > GetFullChargeTime() )
	{
		flDamage = 200;
	}
	else
	{
		flDamage = 200 * (( gpGlobals->curtime - m_flStartCharge) / GetFullChargeTime() );
	}

	if ( m_bPrimaryFire )
	{
		flDamage = sk_plr_dmg_gauss.GetFloat();
	}

	//ALERT ( at_console, "Time:%f Damage:%f\n", gpGlobals->curtime - m_flStartCharge, flDamage );
	Vector	vecNewVel	= pPlayer->GetAbsVelocity();
	float	flZVel		= vecNewVel.z;

	if ( !m_bPrimaryFire )
	{
		vecNewVel = vecNewVel - vecAiming * flDamage * 5;
		pPlayer->SetAbsVelocity( vecNewVel );
	}

	if ( !g_pGameRules->IsMultiplayer() )
	{
		// in deathmatch, gauss can pop you up into the air. Not in single play.
		vecNewVel.z = flZVel;
		pPlayer->SetAbsVelocity( vecNewVel );
	}

	// player "shoot" animation
	pPlayer->SetAnimation( PLAYER_ATTACK1 );

	// time until aftershock 'static discharge' sound
	m_flPlayAftershock = gpGlobals->curtime + random->RandomFloat( 0.3, 0.8 );

	Fire( vecSrc, vecAiming, flDamage );
}

void CWeaponEP3Gauss::ItemPostFrame()
{
    CBasePlayer *p = ToBasePlayer(GetOwner());
    if ( !p ) return;
    if ( m_nAttackState )
    {
        if ( (p->m_nButtons & IN_ATTACK2) || p->GetWaterLevel() == 3 ) SecondaryAttack();
        else
        {
            StartFire();
            m_nAttackState = 0;
            SetWeaponIdleTime(gpGlobals->curtime+2.f);
        }
    }
    else if ( gpGlobals->curtime >= m_flNextPrimaryAttack && (p->m_nButtons & IN_ATTACK2) ) SecondaryAttack();
    else if ( gpGlobals->curtime >= m_flNextPrimaryAttack && (p->m_nButtons & IN_ATTACK) ) PrimaryAttack();
    else WeaponIdle();
}

void CWeaponEP3Gauss::UpdateOnRemove()
{
    StopSpinSound();
    BaseClass::UpdateOnRemove();
}

// Use the existing beam renderer for each section of the EP3 ray.
void CWeaponEP3Gauss::Fire( Vector start, Vector dir, float damage )
{
    CBasePlayer *p = ToBasePlayer(GetOwner());
    if ( !p ) return;
    StopSpinSound();
    if ( gauss_debug.GetBool() ) Msg("Gauss %s damage=%.1f ammo=%d\n",
        m_bPrimaryFire ? "primary" : "charged", damage, p->GetAmmoCount(m_iPrimaryAmmoType));
    CBaseEntity *ignore = p;
    bool punched = false;
    for ( int i = 0; i < 10 && damage > 10; ++i )
    {
        Vector dest = start + dir * MAX_TRACE_LENGTH;
        trace_t tr;
        UTIL_TraceLine(start,dest,MASK_SHOT,ignore,COLLISION_GROUP_NONE,&tr);
        if ( tr.allsolid ) break;
        CBeam *beam = CBeam::BeamCreate("sprites/smoke.vmt",m_bPrimaryFire ? 2.f : 5.f);
        if ( beam )
        {
            if ( !i && p->GetViewModel() )
            {
                beam->PointEntInit( tr.endpos, p->GetViewModel() );
                beam->SetEndAttachment(1);
            }
            else beam->PointsInit(start,tr.endpos);
            beam->SetColor(255,m_bPrimaryFire ? 150 : 215,70);
            beam->SetBrightness(255);
            beam->LiveForTime(0.1f);
        }
        CBaseEntity *hit = tr.m_pEnt;
        if ( !hit || (tr.surface.flags & SURF_SKY) ) break;
        if ( hit->m_takedamage != DAMAGE_NO )
        {
            CTakeDamageInfo info(this,p,damage,DMG_ENERGYBEAM);
            CalculateMeleeDamageForce(&info,dir,tr.endpos);
            ClearMultiDamage();
            hit->DispatchTraceAttack(info,dir,&tr);
            ApplyMultiDamage();
            start = tr.endpos + dir;
            ignore = hit;
            continue;
        }
        if ( !hit->IsBSPModel() ) break;
        ignore = NULL;
        float incidence = clamp(-DotProduct(tr.plane.normal,dir),0.f,1.f);
        g_pEffects->Sparks(tr.endpos);
        UTIL_ImpactTrace(&tr,DMG_ENERGYBEAM);
        if ( incidence < 0.5f )
        {
            dir += tr.plane.normal * (2 * incidence);
            start = tr.endpos + dir;
            if ( incidence > 0 )
                RadiusDamage(CTakeDamageInfo(this,p,damage*incidence,DMG_BLAST),
                    tr.endpos,damage*incidence*2.5f,CLASS_NONE);
            damage *= 1.f - (incidence == 0 ? 0.1f : incidence);
            if ( gauss_debug.GetBool() ) Msg("Gauss reflect remaining=%.1f\n",damage);
            continue;
        }
        if ( m_bPrimaryFire || punched ) break;
        punched = true;
        trace_t through, back;
        UTIL_TraceLine(tr.endpos + dir*8,dest,MASK_SHOT,NULL,COLLISION_GROUP_NONE,&through);
        if ( through.allsolid ) break;
        UTIL_TraceLine(through.endpos,tr.endpos,MASK_SHOT,NULL,COLLISION_GROUP_NONE,&back);
        if ( back.allsolid || back.fraction == 1 ) break;
        damage -= max(1.f,(back.endpos-tr.endpos).Length());
        if ( damage <= 0 ) break;
        UTIL_ImpactTrace(&back,DMG_ENERGYBEAM);
        RadiusDamage(CTakeDamageInfo(this,p,damage,DMG_BLAST),back.endpos+dir*8,
            damage*(g_pGameRules->IsMultiplayer() ? 1.75f : 2.5f),CLASS_NONE);
        start = back.endpos + dir;
        if ( gauss_debug.GetBool() ) Msg("Gauss through wall remaining=%.1f\n",damage);
    }
    CSoundEnt::InsertSound(SOUND_COMBAT,GetAbsOrigin(),600,0.5f,p);
    p->ViewPunch(QAngle(-2,0,0));
    SendWeaponAnim(ACT_VM_PRIMARYATTACK);
    WeaponSound(SINGLE);
    m_flNextPrimaryAttack = m_flNextSecondaryAttack = gpGlobals->curtime + 0.2f;
}

void CWeaponEP3Gauss::WeaponIdle( void )
{
	CBasePlayer *pPlayer = ToBasePlayer( GetOwner() );
	if ( !pPlayer )
	{
		return;
	}

	// play aftershock static discharge
	if ( m_flPlayAftershock && m_flPlayAftershock < gpGlobals->curtime )
	{
		EmitSound( "Weapon_Gauss.Special2" );
		m_flPlayAftershock = 0.0;
	}

	if ( !HasWeaponIdleTimeElapsed() )
		return;

	SendWeaponAnim(ACT_VM_IDLE);
	SetWeaponIdleTime(gpGlobals->curtime + 10.f);
}

void CWeaponEP3Gauss::AddViewKick( void )
{
}

bool CWeaponEP3Gauss::Deploy()
{
    m_flPlayAftershock = 0;
    return BaseClass::Deploy();
}

bool CWeaponEP3Gauss::Holster( CBaseCombatWeapon *pSwitchingTo )
{

	StopSpinSound();
	m_nAttackState = 0;

	return BaseClass::Holster(pSwitchingTo);
}

void CWeaponEP3Gauss::StopSpinSound( void )
{
	if ( m_sndCharge != NULL )
	{
		(CSoundEnvelopeController::GetController()).SoundDestroy( m_sndCharge );
		m_sndCharge = NULL;
	}
}
