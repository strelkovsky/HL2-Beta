#include "cbase.h"
#include "npc_blob.h"
#include "tier0/memdbgon.h"

extern ConVar blob_debug;
static ConVar sk_blob_regenerator_health("sk_blob_regenerator_health","100");
static const float nestGrowth = 5.f;
static const Vector nestMin(-30,-30,0), nestMax(30,30,58);

class CBlobRegenerator : public CBaseAnimating
{
    DECLARE_CLASS(CBlobRegenerator,CBaseAnimating);
    DECLARE_DATADESC();
public:
    float m_ready;
    Vector m_ground;
    int m_grown;
    void Precache()
    {
        PrecacheModel("models/props_hive/nest_sm_flat.mdl");
        PrecacheScriptSound("Blob.SpitHit");
    }
    void Spawn()
    {
        Precache();
        SetModel("models/props_hive/nest_sm_flat.mdl");
        SetMoveType(MOVETYPE_NONE);
        SetSolid(SOLID_BBOX);
        UTIL_SetSize(this,nestMin,nestMax);
        m_takedamage = DAMAGE_YES;
        m_ground = GetAbsOrigin();
        m_grown = max(1,sk_blob_regenerator_health.GetInt());
        SetHealth(m_grown);
        SetRenderColor(128,255,128);
    }
    void Grow()
    {
        m_ready = gpGlobals->curtime+nestGrowth;
        m_grown = min(25,m_grown);
        SetHealth(m_grown);
        SetThink(&CBlobRegenerator::Growth);
        Growth();
    }
    void Growth()
    {
        float left = clamp((m_ready-gpGlobals->curtime)/nestGrowth,0.f,1.f);
        UTIL_SetOrigin(this,m_ground-Vector(0,0,(nestMax.z+5)*left));
        int hp = max(1,sk_blob_regenerator_health.GetInt());
        int grown = hp-int((hp-min(hp,25))*left+.5f);
        SetHealth(GetHealth()+grown-m_grown);
        m_grown = grown;
        if ( left>0 ) SetNextThink(gpGlobals->curtime+.1f);
        else Ready();
    }
    void Ready()
    {
        SetThink(NULL);
        m_ready = 0;
        SetRenderColor(128,255,128);
        if ( blob_debug.GetBool() ) Msg("Blob nest ready hp=%d t=%.2f\n",GetHealth(),gpGlobals->curtime);
    }
    void Recharge()
    {
        m_ready = gpGlobals->curtime+2;
        SetRenderColor(120,105,95);
        EmitSound("Blob.SpitHit");
        SetThink(&CBlobRegenerator::Ready);
        SetNextThink(m_ready);
    }
    int OnTakeDamage(const CTakeDamageInfo &info)
    {
        if ( dynamic_cast<CNPC_Blob *>(info.GetAttacker()) || !GetHealth() ) return 0;
        SetHealth(max(0,GetHealth()-max(0,int(info.GetDamage()+.5f))));
        if ( !GetHealth() )
        {
            EmitSound("Blob.SpitHit");
            UTIL_BloodDrips(WorldSpaceCenter(),Vector(0,0,1),BLOOD_COLOR_YELLOW,20);
            if ( blob_debug.GetBool() ) Msg("Blob nest destroyed\n");
            UTIL_Remove(this);
        }
        return 1;
    }
};
LINK_ENTITY_TO_CLASS(blob_regenerator,CBlobRegenerator);
BEGIN_DATADESC(CBlobRegenerator)
    DEFINE_FIELD(CBlobRegenerator,m_ready,FIELD_TIME),
    DEFINE_FIELD(CBlobRegenerator,m_ground,FIELD_POSITION_VECTOR),
    DEFINE_FIELD(CBlobRegenerator,m_grown,FIELD_INTEGER),
    DEFINE_FUNCTION(CBlobRegenerator,Growth),
    DEFINE_FUNCTION(CBlobRegenerator,Ready),
END_DATADESC()

bool CNPC_Blob::GrowNest()
{
    Vector pos = GetAbsOrigin();
    trace_t tr;
    UTIL_TraceLine(pos,pos-Vector(0,0,128),MASK_SOLID_BRUSHONLY,this,COLLISION_GROUP_NONE,&tr);
    if ( tr.startsolid || tr.fraction==1 || tr.plane.normal.z<.7f ) return false;
    pos = tr.endpos+Vector(0,0,1);
    UTIL_TraceHull(pos,pos,nestMin,nestMax,MASK_NPCSOLID,this,COLLISION_GROUP_NONE,&tr);
    if ( tr.startsolid ) return false;
    CBlobRegenerator *nest = static_cast<CBlobRegenerator *>(CreateEntityByName("blob_regenerator"));
    if ( !nest ) return false;
    UTIL_SetOrigin(nest,pos);
    if ( NameMatches("ep3_blob_test") ) nest->SetName(GetEntityName());
    if ( DispatchSpawn(nest)<0 ) return false;
    nest->Activate();
    nest->Grow();
    EmitSound("Blob.Spit");
    Event("nest growing");
    return true;
}

bool CNPC_Blob::SeekNest(float dt)
{
    CBlobRegenerator *best = NULL;
    float distance = FLT_MAX;
    CBaseEntity *e = NULL;
    while ( (e=gEntList.FindEntityByClassname(e,"blob_regenerator"))!=NULL )
    {
        CBlobRegenerator *nest = static_cast<CBlobRegenerator *>(e);
        if ( nest->m_ready || nest->IsMarkedForDeletion() ) continue;
        Vector goal = e->GetAbsOrigin()+Vector(0,0,18);
        float d = (goal-GetAbsOrigin()).Length();
        if ( d>=distance || !ClearPath(goal) ) continue;
        best = nest;
        distance = d;
    }
    if ( !best ) return false;
    if ( distance<=40 )
    {
        Regenerate(1.f);
        best->Recharge();
        Event("nest healed");
    }
    else Flow(dt,best->GetAbsOrigin(),true);
    Shape(dt,vec3_origin);
    return true;
}
