#include "cbase.h"
#include "ai_basenpc.h"
#include "vehicle_base.h"
#include "npc_vehicledriver.h"
#include "tier0/memdbgon.h"

ConVar apc_debug("apc_debug","0",FCVAR_CHEAT);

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
    void EngagePlayer(CBaseEntity *vehicle);
    void InputDriveTo(inputdata_t &data);
    void InputEnableFiring(inputdata_t &) { m_disabled = false; }
    void InputDisableFiring(inputdata_t &) { m_disabled = true; }
    EHANDLE m_corner;
    bool m_disabled;
    float m_report;
    float m_stalledSince, m_reverseUntil;
    float m_reverseSteer;
};
LINK_ENTITY_TO_CLASS(npc_apcdriver,CNPC_APCDriver);
BEGIN_DATADESC(CNPC_APCDriver)
    DEFINE_FIELD(CNPC_APCDriver,m_corner,FIELD_EHANDLE),
    DEFINE_FIELD(CNPC_APCDriver,m_disabled,FIELD_BOOLEAN),
    DEFINE_FIELD(CNPC_APCDriver,m_report,FIELD_TIME),
    DEFINE_FIELD(CNPC_APCDriver,m_stalledSince,FIELD_TIME),
    DEFINE_FIELD(CNPC_APCDriver,m_reverseUntil,FIELD_TIME),
    DEFINE_FIELD(CNPC_APCDriver,m_reverseSteer,FIELD_FLOAT),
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
    m_reverseUntil = m_stalledSince = gpGlobals->curtime;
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
    CBaseEntity *next = m_corner->GetNextTarget();
    if ( distance < (next ? 95 : 68) )
    {
        CBaseEntity *point = m_corner;
        m_corner = next;
        m_stalledSince = m_reverseUntil = gpGlobals->curtime;
        if ( apc_debug.GetBool() ) Msg("APC %s passed %s\n",GetDebugName(),point->GetDebugName());
        variant_t empty;
        point->AcceptInput("InPass",this,point,empty,0);
        if ( !m_corner ) m_pVehicleInterface->NPC_Brake();
        return;
    }
    m_vecDesiredPosition = m_corner->GetAbsOrigin();
    // Aim ahead on the outgoing segment so the rear axle clears sharp bends.
    if ( next && distance < 235 )
    {
        Vector outgoing = next->GetAbsOrigin()-m_vecDesiredPosition;
        outgoing.z = 0;
        float length = VectorNormalize(outgoing);
        delta *= distance;
        float lookAhead = (235-distance)*.75f;
        delta += outgoing * min(length,lookAhead);
        // Closely spaced corners need more than one segment of visibility.
        if ( length<lookAhead && next->GetNextTarget() )
        {
            Vector tail = next->GetNextTarget()->GetAbsOrigin()-next->GetAbsOrigin();
            tail.z = 0;
            float tailLength = VectorNormalize(tail);
            delta += tail * min(tailLength, lookAhead-length);
        }
        VectorNormalize(delta);
    }
    m_vecDesiredVelocity = delta*m_flMaxSpeed;
    Vector forward, right, speed;
    vehicle->GetVectors(&forward,&right,NULL);
    IPhysicsObject *body = vehicle->VPhysicsGetObject();
    body->GetVelocity(&speed,NULL);

    // Back out of a blocked turn before trying to take it again.
    float now = gpGlobals->curtime;
    if ( speed.Length2D()>12 || fabs(speed.z)>15 )
        m_stalledSince = now;
    if ( now-m_stalledSince>1 && now>=m_reverseUntil )
    {
        m_reverseUntil = now+.75f;
        m_reverseSteer = DotProduct(delta,right);
        if ( apc_debug.GetBool() ) Msg("APC %s reversing at %s\n",GetDebugName(),m_corner->GetDebugName());
    }
    if ( now<m_reverseUntil )
    {
        m_stalledSince = now;
        m_pVehicleInterface->NPC_ThrottleReverse();
        if ( m_reverseSteer<0 ) m_pVehicleInterface->NPC_TurnRight(.8f);
        else m_pVehicleInterface->NPC_TurnLeft(.8f);
        return;
    }
    BaseClass::DriveVehicle();

    // Compensate for gravity along steep grades when the driven front
    // wheels lose traction. Never snap to a waypoint or change the height.
    if ( forward.z>.13f && DotProduct(forward,delta)>.8f && speed.Length2D()<m_flMaxSpeed )
    {
        forward.z = 0;
        body->ApplyForceCenter(forward * (body->GetMass()*8.0f));
    }
}

void CNPC_APCDriver::EngagePlayer(CBaseEntity *vehicle)
{
    CBasePlayer *player = UTIL_PlayerByIndex(1);
    if ( !player || !player->IsAlive() || (player->GetFlags() & FL_NOTARGET) || IRelationType(player)!=D_HT ) return;
    Vector velocity;
    vehicle->VPhysicsGetObject()->GetVelocity(&velocity,NULL);
    if ( fabs(velocity.z)>=15 ) return;

    Vector target = player->WorldSpaceCenter();
    Vector source;
    VectorTransform(Vector(0,42,84),vehicle->EntityToWorldTransform(),source);
    float range = (target-source).Length();
    if ( range>5500 || range<64 ) return;
    bool rocket = range>1250;
    if ( HasSpawnFlags(rocket ? 0x10000 : 0x20000) ) return;
    trace_t trace;
    UTIL_TraceLine(source,target,MASK_SHOT,vehicle,COLLISION_GROUP_NONE,&trace);
    if ( trace.fraction<1 && trace.m_pEnt!=player ) return;

    if ( rocket )
    {
        m_pVehicleInterface->NPC_AimSecondaryWeapon(target);
        m_pVehicleInterface->NPC_SecondaryFire();
    }
    else
    {
        m_pVehicleInterface->NPC_AimPrimaryWeapon(target);
        m_pVehicleInterface->NPC_PrimaryFire();
    }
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
    if ( !m_disabled ) EngagePlayer(vehicle);
}

AI_BEGIN_CUSTOM_NPC(npc_apcdriver,CNPC_APCDriver)
AI_END_CUSTOM_NPC()
