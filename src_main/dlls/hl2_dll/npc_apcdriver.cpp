#include "cbase.h"
#include "ai_basenpc.h"
#include "vehicle_base.h"
#include "npc_vehicledriver.h"
#include "tier0/memdbgon.h"

static ConVar apc_debug("apc_debug","0",FCVAR_CHEAT);

// Orange Box APCs share the vehicle driver's inputs. Drive the named path
// corners directly: the chassis follows the road, not the NPC node graph.
class CNPC_APCDriver : public CNPC_VehicleDriver
{
    DECLARE_CLASS(CNPC_APCDriver,CNPC_VehicleDriver);
    DECLARE_DATADESC();
public:
    DEFINE_CUSTOM_AI;
    Class_T Classify() { return CLASS_COMBINE; }
    void Spawn();
    void Activate();
    void OnRestore();
    void DriveThink();
    void FollowRoad(CBaseEntity *vehicle);
    void InputDriveTo(inputdata_t &data);
    void InputEnableFiring(inputdata_t &) { m_disabled = false; }
    void InputDisableFiring(inputdata_t &) { m_disabled = true; }
    EHANDLE m_corner;
    bool m_disabled;
    float m_report;
};
LINK_ENTITY_TO_CLASS(npc_apcdriver,CNPC_APCDriver);
BEGIN_DATADESC(CNPC_APCDriver)
    DEFINE_FIELD(CNPC_APCDriver,m_corner,FIELD_EHANDLE),
    DEFINE_FIELD(CNPC_APCDriver,m_disabled,FIELD_BOOLEAN),
    DEFINE_FIELD(CNPC_APCDriver,m_report,FIELD_TIME),
    DEFINE_THINKFUNC(CNPC_APCDriver,DriveThink),
    DEFINE_INPUTFUNC(CNPC_APCDriver,FIELD_STRING,"GotoPathCorner",InputDriveTo),
    DEFINE_INPUTFUNC(CNPC_APCDriver,FIELD_VOID,"EnableFiring",InputEnableFiring),
    DEFINE_INPUTFUNC(CNPC_APCDriver,FIELD_VOID,"DisableFiring",InputDisableFiring),
END_DATADESC()

void CNPC_APCDriver::Spawn()
{
    BaseClass::Spawn();
    CapabilitiesClear();
    CapabilitiesAdd(bits_CAP_INNATE_RANGE_ATTACK1 | bits_CAP_INNATE_RANGE_ATTACK2);
    SetThink(&CNPC_APCDriver::DriveThink);
    SetNextThink(gpGlobals->curtime+.1f);
}

void CNPC_APCDriver::Activate()
{
    BaseClass::Activate();
	// Restored handles can be live before the driver's OnRestore callback.
	if ( m_hVehicleEntity ) m_pVehicleInterface = m_hVehicleEntity->GetServerVehicle();
    CBaseEntity *vehicle = m_hVehicleEntity;
    if ( IsMarkedForDeletion() ) return;
    if ( !vehicle || !vehicle->ClassMatches("prop_vehicle_apc") || !m_pVehicleInterface )
    {
        Warning("APC driver %s needs a prop_vehicle_apc\n",GetDebugName());
        UTIL_Remove(this);
        return;
    }
    SetParent(vehicle);
    SetAbsOrigin(vehicle->WorldSpaceCenter());
    SetLocalAngles(vec3_angle);
    if ( apc_debug.GetBool() ) Msg("APC driver %s mounted %s max=%.0f\n",GetDebugName(),vehicle->GetDebugName(),m_flMaxSpeed);
}

void CNPC_APCDriver::OnRestore()
{
    BaseClass::OnRestore();
    SetThink(&CNPC_APCDriver::DriveThink);
    SetNextThink(gpGlobals->curtime+.1f);
}

void CNPC_APCDriver::InputDriveTo(inputdata_t &data)
{
    CBaseEntity *point = gEntList.FindEntityByName(NULL,data.value.String(),data.pActivator);
    if ( !point || !m_hVehicleEntity || !m_pVehicleInterface ) return;
    m_corner = point;
    InputStartForward(data);
    variant_t empty;
    m_hVehicleEntity->AcceptInput("HandBrakeOff",this,this,empty,0);
    if ( apc_debug.GetBool() ) Msg("APC %s drive to %s\n",GetDebugName(),point->GetDebugName());
}

void CNPC_APCDriver::FollowRoad(CBaseEntity *vehicle)
{
    Vector pos = vehicle->GetAbsOrigin();
    if ( apc_debug.GetBool() && gpGlobals->curtime>=m_report )
    {
        Vector speed;
		vehicle->VPhysicsGetObject()->GetVelocity(&speed,NULL);
		Msg("APC %s at %.0f %.0f %.0f yaw=%.1f speed=%.0f goal=%s\n",GetDebugName(),pos.x,pos.y,pos.z,
            vehicle->GetAbsAngles().y,speed.Length2D(),m_corner ? m_corner->GetDebugName() : "-");
        m_report = gpGlobals->curtime+.5f;
    }
    if ( !m_corner || m_flMaxSpeed<=0 )
    {
        m_pVehicleInterface->NPC_Brake();
        m_pVehicleInterface->NPC_TurnCenter();
        return;
    }
    Vector delta = m_corner->GetAbsOrigin()-pos;
    delta.z = 0;
    float distance = VectorNormalize(delta);
    if ( distance < 60 )
    {
        CBaseEntity *point = m_corner;
        m_corner = point->GetNextTarget();
        if ( apc_debug.GetBool() ) Msg("APC %s passed %s\n",GetDebugName(),point->GetDebugName());
        variant_t empty;
        point->AcceptInput("InPass",this,point,empty,0);
        if ( !m_corner ) m_pVehicleInterface->NPC_Brake();
        return;
    }
    m_vecDesiredPosition = m_corner->GetAbsOrigin();
    m_vecDesiredVelocity = delta*m_flMaxSpeed;
    BaseClass::DriveVehicle();
}

void CNPC_APCDriver::DriveThink()
{
    CBaseEntity *vehicle = m_hVehicleEntity;
    if ( !vehicle || vehicle->IsMarkedForDeletion() || !m_pVehicleInterface || !vehicle->VPhysicsGetObject() )
    {
        UTIL_Remove(this);
        return;
    }
    SetNextThink(gpGlobals->curtime+.05f);
    if ( vehicle->GetParent() ) return;
    FollowRoad(vehicle);
}

AI_BEGIN_CUSTOM_NPC(npc_apcdriver,CNPC_APCDriver)
AI_END_CUSTOM_NPC()
