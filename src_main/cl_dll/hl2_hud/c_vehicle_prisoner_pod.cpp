//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose:
//
//=============================================================================//

#include "cbase.h"
#include "hud.h"
#include "c_physicsprop.h"
#include "IClientVehicle.h"
#include "prisoner_pod_view.h"
#include "view.h"

#define POD_VIEW_FOV		90
#define POD_VIEW_YAW_MIN	-60
#define POD_VIEW_YAW_MAX	60
#define POD_VIEW_PITCH_MIN	-90
#define POD_VIEW_PITCH_MAX	38		// Don't let players look down and see that the pod is empty


//-----------------------------------------------------------------------------
// Purpose:
//-----------------------------------------------------------------------------
class C_PropVehiclePrisonerPod : public C_PhysicsProp, public IClientVehicle
{
	DECLARE_CLASS( C_PropVehiclePrisonerPod, C_PhysicsProp );

public:

	DECLARE_CLIENTCLASS();
	C_PropVehiclePrisonerPod() : m_bBlending( false ) {}
	void OnEnteredVehicle( C_BasePlayer * ) {}
	void GetVehicleViewPosition( int nRole, Vector *pOrigin, QAngle *pAngles );
	void GetVehicleFOV( float &fov ) { fov = POD_VIEW_FOV; }
	void DrawHudElements() {}
	bool IsPassengerUsingStandardWeapons( int nRole = VEHICLE_DRIVER ) { return false; }
	void UpdateViewAngles( C_BasePlayer *player, CUserCmd *cmd );
	C_BasePlayer *GetPassenger( int role ) { return role == VEHICLE_DRIVER ? m_hPlayer.Get() : NULL; }
	int GetPassengerRole( C_BasePlayer *player ) { return player == m_hPlayer.Get() ? VEHICLE_DRIVER : -1; }
	void GetVehicleClipPlanes( float &, float & ) const {}
virtual IClientVehicle*	GetClientVehicle() { return this; }
	virtual C_BaseEntity	*GetVehicleEnt() { return this; }
	virtual void SetupMove( C_BasePlayer *player, CUserCmd *ucmd, IMoveHelper *pHelper, CMoveData *move ) {}
	virtual void ProcessMovement( C_BasePlayer *pPlayer, CMoveData *pMoveData ) {}
	virtual void FinishMove( C_BasePlayer *player, CUserCmd *ucmd, CMoveData *move ) {}
	virtual bool IsPredicted() const { return false; }
	virtual void ItemPostFrame( C_BasePlayer *pPlayer ) {}
	virtual bool IsSelfAnimating() { return false; };

private:

	CHandle<C_BasePlayer>	m_hPlayer;
	bool m_bEnterAnimOn;
	bool m_bExitAnimOn;
	Vector m_vecEyeExitEndpoint;
	bool m_bBlending;
	Vector m_vecStart;
	QAngle m_angStart;
};

IMPLEMENT_CLIENTCLASS_DT(C_PropVehiclePrisonerPod, DT_PropVehiclePrisonerPod, CPropVehiclePrisonerPod)
	RecvPropEHandle( RECVINFO(m_hPlayer) ),
	RecvPropBool( RECVINFO( m_bEnterAnimOn ) ),
	RecvPropBool( RECVINFO( m_bExitAnimOn ) ),
	RecvPropVector( RECVINFO( m_vecEyeExitEndpoint ) ),
END_RECV_TABLE()

void C_PropVehiclePrisonerPod::GetVehicleViewPosition( int nRole, Vector *origin, QAngle *angles )
{
	int attachment = LookupAttachment( "vehicle_driver_eyes" );
	QAngle eyes;
	if ( !m_hPlayer || !GetAttachment( attachment, *origin, eyes ) )
	{
		*origin = GetAbsOrigin();
		*angles = GetAbsAngles();
		return;
	}

	// Follow the replicated animation cycle, including on a mid-ride reload.
	if ( m_bEnterAnimOn || m_bExitAnimOn )
	{
		if ( !m_bBlending )
		{
			m_vecStart = MainViewOrigin();
			m_angStart = MainViewAngles();
			m_bBlending = true;
		}
		float t = SimpleSpline( clamp( m_flCycle, 0.0f, 1.0f ) );
		if ( m_bExitAnimOn )
			*origin += (m_vecEyeExitEndpoint - *origin) * t;
		else
			*origin = m_vecStart + (*origin - m_vecStart) * t;
		for ( int i = 0; i < 3; ++i )
			(*angles)[i] = m_angStart[i] + AngleDiff( eyes[i], m_angStart[i] ) * t;
	}
	else if ( m_bBlending )
	{
		m_bBlending = false;
		Vector localOrigin;
		QAngle localAngles;
		if ( GetAttachmentLocal( attachment, localOrigin, localAngles ) )
			engine->SetViewAngles( localAngles );
		*angles = eyes;
	}
	else
	{
		*angles = m_hPlayer->EyeAngles();
	}
	PodViewAngles( eyes, *angles );
}

void C_PropVehiclePrisonerPod::UpdateViewAngles( C_BasePlayer *pLocalPlayer, CUserCmd *pCmd )
{
	int eyeAttachmentIndex = LookupAttachment( "vehicle_driver_eyes" );
	Vector vehicleEyeOrigin;
	QAngle vehicleEyeAngles;
	if ( !GetAttachmentLocal( eyeAttachmentIndex, vehicleEyeOrigin, vehicleEyeAngles ) )
		return;

	// Limit the yaw.
	float flAngleDiff = AngleDiff( pCmd->viewangles.y, vehicleEyeAngles.y );
	flAngleDiff = clamp( flAngleDiff, POD_VIEW_YAW_MIN, POD_VIEW_YAW_MAX );
	pCmd->viewangles.y = vehicleEyeAngles.y + flAngleDiff;

	// Limit the pitch -- don't let them look down into the empty pod!
	flAngleDiff = AngleDiff( pCmd->viewangles.x, vehicleEyeAngles.x );
	flAngleDiff = clamp( flAngleDiff, POD_VIEW_PITCH_MIN, POD_VIEW_PITCH_MAX );
	pCmd->viewangles.x = vehicleEyeAngles.x + flAngleDiff;
}
