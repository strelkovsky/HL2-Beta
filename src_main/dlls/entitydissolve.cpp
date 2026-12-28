// Normal Orange Box dissolve. Server ragdolls keep the effect in saved games.
#include "cbase.h"
#include "physics.h"
#include "basecombatweapon.h"
#include "physics_prop_ragdoll.h"
#include "movevars_shared.h"
#include "tier0/memdbgon.h"

class CEntityDissolve : public CBaseEntity
{
	DECLARE_CLASS( CEntityDissolve, CBaseEntity );
	DECLARE_SERVERCLASS();
	DECLARE_DATADESC();
public:
	CNetworkHandle( CBaseEntity, m_hSubject );
	CNetworkVar( float, m_flStartTime );
	void DissolveThink();
};

LINK_ENTITY_TO_CLASS( entity_dissolve, CEntityDissolve );
IMPLEMENT_SERVERCLASS_ST( CEntityDissolve, DT_EntityDissolve )
	SendPropEHandle( SENDINFO( m_hSubject ) ),
	SendPropTime( SENDINFO( m_flStartTime ) ),
END_SEND_TABLE()

BEGIN_DATADESC( CEntityDissolve )
	DEFINE_FIELD( CEntityDissolve, m_hSubject, FIELD_EHANDLE ),
	DEFINE_FIELD( CEntityDissolve, m_flStartTime, FIELD_TIME ),
	DEFINE_THINKFUNC( CEntityDissolve, DissolveThink ),
END_DATADESC()

void StartEntityDissolve( CBaseEntity *subject )
{
	CEntityDissolve *effect = static_cast<CEntityDissolve *>( CreateEntityByName( "entity_dissolve" ) );
	if ( !effect ) return;
	effect->m_flStartTime = gpGlobals->curtime;
	effect->m_hSubject = subject;
	// A model-less effect still needs a client entity in the subject's PVS.
	effect->AddEFlags( EFL_FORCE_CHECK_TRANSMIT );
	effect->SetAbsOrigin( subject->GetAbsOrigin() );
	effect->SetParent( subject );
	effect->Relink();
	// Do not block the rest of the same swept ball trace with a new corpse.
	subject->AddSolidFlags( FSOLID_NOT_SOLID );
	// A dissolving weapon is no longer available for pickup.
	if ( dynamic_cast<CBaseCombatWeapon *>(subject) )
	{
		subject->SetThink( NULL );
		subject->SetTouch( NULL );
		subject->RemoveSolidFlags( FSOLID_TRIGGER );
		// Dropped weapons already occupy the trigger partition this frame.
		subject->Relink();
	}
	effect->SetThink( &CEntityDissolve::DissolveThink );
	effect->SetNextThink( gpGlobals->curtime );
	DevMsg( 2, "Dissolve start %s at %.2f\n", subject->GetClassname(), gpGlobals->curtime );
}

static void LiftBody( IPhysicsObject *obj, float step )
{
	if ( !obj || !obj->IsMoveable() ) return;
	obj->EnableGravity( false );
	Vector velocity;
	obj->GetVelocity( &velocity, NULL );
	// The retail motion controller offsets gravity by 102 percent.
	velocity.z += 0.02f * sv_gravity.GetFloat() * step;
	float speed = velocity.Length();
	if ( speed > 50 ) velocity *= max( 50.0f, speed - 40.0f ) / speed;
	obj->SetVelocity( &velocity, NULL );
}

void CEntityDissolve::DissolveThink()
{
	CBaseEntity *subject = m_hSubject;
	float age = gpGlobals->curtime - m_flStartTime;
	if ( !subject || age >= 2.0f )
	{
		if ( subject )
		{
			DevMsg( 2, "Dissolve finished %s at %.2f\n", subject->GetClassname(), gpGlobals->curtime );
			UTIL_Remove( subject );
		}
		UTIL_Remove( this );
		return;
	}

	CRagdollProp *body = dynamic_cast<CRagdollProp *>(subject);
	if ( body )
	{
		ragdoll_t *rag = body->GetRagdoll();
		for ( int i = 0; i < rag->listCount; ++i )
			LiftBody( rag->list[i].pObject, gpGlobals->frametime );
	}
	else
		LiftBody( subject->VPhysicsGetObject(), gpGlobals->frametime );

	byte shade = (byte)(255 * clamp(1.0f - age, 0.0f, 1.0f));
	byte alpha = (byte)(255 * clamp((2.0f - age) * 10.0f, 0.0f, 1.0f));
	subject->m_nRenderMode = kRenderTransColor;
	subject->SetRenderColor( shade, shade, shade, alpha );
	SetNextThink( gpGlobals->curtime + gpGlobals->frametime );
}
