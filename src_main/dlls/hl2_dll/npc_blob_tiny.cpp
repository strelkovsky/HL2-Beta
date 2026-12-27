#include "cbase.h"
#include "ai_basenpc.h"
#include "npc_blob.h"
#include "tier0/memdbgon.h"

static ConVar sk_blob_tiny_health("sk_blob_tiny_health","1");
static ConVar sk_dmg_blob_tiny("sk_dmg_blob_tiny","1");
static ConVar bt_jump_delay("bt_jump_delay","0.6");
static ConVar bt_jump_delay_fast("bt_jump_delay_fast","0.2");

// Reuse the gel renderer and collision protocol with a single particle.
// Only original offspring can split. Their children cannot breed recursively.
class CNPC_BlobTiny : public CNPC_Blob
{
    DECLARE_CLASS(CNPC_BlobTiny,CNPC_Blob);
    DECLARE_DATADESC();
public:
    void Spawn();
    void Hop();
    void InputSplitOnce(inputdata_t &data);
    int OnTakeDamage(const CTakeDamageInfo &info);
    void Pop();
    int m_splits;
    float m_splitAt, m_ignoreUntil;
};
LINK_ENTITY_TO_CLASS(npc_blob_tiny,CNPC_BlobTiny);
BEGIN_DATADESC(CNPC_BlobTiny)
    DEFINE_FUNCTION(CNPC_BlobTiny,Hop),
    DEFINE_FIELD(CNPC_BlobTiny,m_splits,FIELD_INTEGER),
    DEFINE_FIELD(CNPC_BlobTiny,m_splitAt,FIELD_TIME),
    DEFINE_FIELD(CNPC_BlobTiny,m_ignoreUntil,FIELD_TIME),
    DEFINE_INPUTFUNC(CNPC_BlobTiny,FIELD_FLOAT,"SplitOnce",InputSplitOnce),
END_DATADESC()

static int TinyCount(CBaseEntity *owner)
{
    CBaseEntity *p = NULL;
    int count = 0;
    while ( (p=gEntList.FindEntityByClassname(p,"npc_blob_tiny")) != NULL )
        if ( p->GetOwnerEntity()==owner && !p->IsMarkedForDeletion() ) ++count;
    return count;
}

static CNPC_BlobTiny *MakeTiny(CBaseEntity *owner, CNPC_Blob *source,Vector vel,bool splitter)
{
    if ( TinyCount(owner)>=20 ) return NULL;
    CNPC_BlobTiny *p = static_cast<CNPC_BlobTiny *>(CreateEntityByName("npc_blob_tiny"));
    if ( !p ) return NULL;
    p->SetOwnerEntity(owner);
    if ( source->NameMatches("ep3_blob_test") ) p->SetName(source->GetEntityName());
    UTIL_SetOrigin(p,source->GetAbsOrigin());
    p->m_fast = source->m_fast;
    if ( DispatchSpawn(p)<0 ) return NULL;
    p->m_speed = vel;
    p->m_splits = splitter ? 3 : 0;
    p->m_splitAt = gpGlobals->curtime+random->RandomFloat(2,3);
    p->Activate();
    return p;
}

void CNPC_Blob::Shake()
{
    float now = gpGlobals->curtime;
    if ( now<m_shakeAt ) return;
    if ( !m_shakeCount )
    {
        m_shakeCount = min(20-TinyCount(this),random->RandomInt(3,8));
        if ( m_shakeCount<=0 ) { m_shakeCount=0; m_shakeAt=now+.5f; return; }
        m_shakeAt = now+random->RandomFloat(1,1.5f);
        SetRenderColor(80,255,80);
        Event("shake windup");
        return;
    }
    Vector dir = m_prey ? m_prey->GetAbsOrigin()-GetAbsOrigin() : vec3_origin;
    VectorNormalize(dir);
    Vector launch = m_speed+dir*random->RandomFloat(75,100);
    // The full particle simulation shakes the launch point sideways.
    // Approximate that momentum for this compact group.
    launch += Vector(-dir.y,dir.x,0)*random->RandomFloat(-76,76);
    launch.z = random->RandomFloat(180,240)+random->RandomFloat(30,60);
    MakeTiny(this,this,launch,random->RandomInt(0,100)<=5);
    m_shakeAt = max(m_shakeAt+.1f,now+.05f);
    if ( --m_shakeCount==0 )
    {
        m_shakeAt = now+random->RandomFloat(5,7);
        SetRenderColor(m_blobType==BLOB_TYPE_SPAWNER ? 153 : 255,255,m_blobType==BLOB_TYPE_SPAWNER ? 153 : 255);
        Event("shake done");
        m_onShaken.FireOutput(this,this);
    }
}

void CNPC_BlobTiny::Spawn()
{
    Precache();
    SetModel("models/crossbow_bolt.mdl");
    SetMoveType(MOVETYPE_NONE);
    SetSolid(SOLID_CUSTOM);
    SetHealth(max(1,sk_blob_tiny_health.GetInt()));
    m_takedamage = DAMAGE_YES;
    m_limit = 1;
    m_count = 1;
    m_speed.Init();
    m_last = gpGlobals->curtime;
    for ( int i=0; i<BLOB_POINTS; ++i ) m_points.GetForModify(i).Init();
    Vector pad(12,12,12);
    UTIL_SetSize(this,-pad,pad);
    SetRenderColor(166,255,95);
    SetThink(&CNPC_BlobTiny::Hop);
    SetNextThink(m_last+.04f);
    Event("tiny spawn");
}

void CNPC_BlobTiny::InputSplitOnce(inputdata_t &data)
{
    if ( gpGlobals->curtime<m_ignoreUntil ) return;
    m_splits = 1;
    m_splitAt = gpGlobals->curtime+max(0.f,data.value.Float());
    m_ignoreUntil = gpGlobals->curtime+5;
}

void CNPC_BlobTiny::Pop()
{
    if ( IsMarkedForDeletion() ) return;
    Event("tiny pop");
    UTIL_BloodDrips(GetAbsOrigin(),Vector(0,0,1),BLOOD_COLOR_YELLOW,12);
    SetSolid(SOLID_NONE);
    m_takedamage = DAMAGE_NO;
    UTIL_Remove(this);
}

int CNPC_BlobTiny::OnTakeDamage(const CTakeDamageInfo &info)
{
    if ( info.GetDamage()<=0 ) return 0;
    SetHealth(max(0,GetHealth()-max(1,int(info.GetDamage()))));
    if ( !GetHealth() ) Pop();
    return 1;
}

void CNPC_BlobTiny::Hop()
{
    float now = gpGlobals->curtime;
    float dt = clamp(now-m_last,.001f,.12f);
    m_last = now;
    SetNextThink(now+.04f);
    Vector pos = GetAbsOrigin();
    if ( m_splits && now>=m_splitAt )
    {
        --m_splits;
        m_splitAt = now+random->RandomFloat(3,5);
        Vector kick(0,82,60);
        CNPC_BlobTiny *other = MakeTiny(GetOwnerEntity(),this,m_speed+kick,false);
        if ( other )
        {
            other->m_ignoreUntil = now+5;
            m_speed -= Vector(0,82,0);
            Event("tiny split");
        }
    }
    if ( now>=m_scan )
    {
        m_scan = now+.3f;
        m_prey = NULL;
        CBaseEntity *p = NULL;
        float best = 2048;
        while ( (p=gEntList.FindEntityInSphere(p,pos,best)) != NULL )
        {
            if ( (!p->IsPlayer() && !p->MyNPCPointer()) || !p->IsAlive() ||
                 p->IsMarkedForDeletion() || (p->GetFlags() & FL_NOTARGET) || p->m_takedamage==DAMAGE_NO ) continue;
            float dist = (p->WorldSpaceCenter()-pos).Length();
            if ( dist<best && ClearPath(p->WorldSpaceCenter()) )
            {
                m_prey = p;
                best = dist;
            }
        }
    }
    Vector pad(10,10,10);
    trace_t tr;
    UTIL_TraceHull(pos,pos-Vector(0,0,2),-pad,pad,MASK_SOLID_BRUSHONLY,this,COLLISION_GROUP_NONE,&tr);
    if ( tr.fraction<1 && m_speed.z<=0 && tr.plane.normal.z>.65f )
    {
        m_speed.Init();
        if ( m_prey && now>=m_attack )
        {
            Vector dir = m_prey->WorldSpaceCenter()-pos;
            dir.z = 0;
            float range = VectorNormalize(dir);
            m_speed = dir*min(250.f,range*3.f);
            m_speed.z = m_fast ? 135 : 185;
            float delay = m_fast ? bt_jump_delay_fast.GetFloat() : bt_jump_delay.GetFloat();
            m_attack = now + delay*random->RandomFloat(.5f,2.f);
            Event("tiny hop");
        }
        else return;
    }
    Vector end = pos+m_speed*dt-Vector(0,0,300*dt*dt);
    m_speed.z -= 600*dt;
    UTIL_TraceHull(pos,end,-pad,pad,MASK_NPCSOLID,this,COLLISION_GROUP_NONE,&tr);
    CBaseEntity *hit = tr.m_pEnt;
    if ( !tr.startsolid ) UTIL_SetOrigin(this,tr.endpos);
    if ( tr.fraction==1 && !tr.startsolid ) return;
    if ( hit && (hit->IsPlayer() || hit->MyNPCPointer()) && hit->IsAlive() && !(hit->GetFlags() & FL_NOTARGET) )
    {
        hit->TakeDamage(CTakeDamageInfo(this,this,max(0.f,sk_dmg_blob_tiny.GetFloat()),DMG_ACID));
        Event("tiny acid");
        Pop();
        return;
    }
    if ( tr.startsolid ) { Pop(); return; }
    float approach = DotProduct(m_speed,tr.plane.normal);
    if ( approach<0 ) m_speed -= tr.plane.normal*(1.3f*approach);
    if ( tr.plane.normal.z>.65f ) m_speed.Init();
}
