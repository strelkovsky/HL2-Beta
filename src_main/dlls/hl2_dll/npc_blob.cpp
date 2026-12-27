#include "cbase.h"
#include "player.h"
#include "ai_basenpc.h"
#include "npc_blob.h"
#include "soundent.h"
#include "hl2_shareddefs.h"
#include "movevars_shared.h"
#include "tier0/memdbgon.h"

// EP3 blob. Compact particle groups for the original Source network protocol.
static ConVar blob_spawner_health("blob_spawner_health","200");
static ConVar blob_leaper_health("blob_leaper_health","200");
static ConVar blob_leap_damage("blob_leap_damage","16");
static ConVar blob_leap_velocity("blob_leap_velocity","350");
static ConVar blob_health("blob_health","300");
static ConVar blob_brain_health("blob_brain_health","100");
static ConVar blob_regeneration_time("blob_regeneration_time","15",FCVAR_CHEAT);
static ConVar blob_touch_damage("blob_touch_damage","4");
static ConVar blob_touch_damage_frequency("blob_touch_damage_frequency","0.25");
static ConVar blob_tentacle_length("blob_tentacle_length","230");
ConVar blob_debug("blob_debug","0",FCVAR_CHEAT);
static const unsigned int blobMask = MASK_SOLID_BRUSHONLY & ~CONTENTS_GRATE;

// No EP3 skill.cfg ships with the prototype. Keep tuning local to the Blob.
static ConVar sk_blob_spit_speed("sk_blob_spit_speed","600");
extern ConVar sk_dmg_spit_grenade;
static const float blobGravity = 450.f;
static const float blobRange = 150*12.f;
static const char *spitModels[] = {
    "models/spitball_small.mdl", "models/spitball_medium.mdl", "models/spitball_large.mdl"
};

// The legacy bullsquid grenade does blast damage. EP3 uses direct acid hits,
// with the poison component of the Orange Box worker projectile disabled.
class CBlobSpit : public CBaseAnimating
{
    DECLARE_CLASS(CBlobSpit,CBaseAnimating);
    DECLARE_DATADESC();
public:
    float m_damage;
    void Spawn()
    {
        SetModel(spitModels[2]);
        SetMoveType(MOVETYPE_FLYGRAVITY,MOVECOLLIDE_FLY_CUSTOM);
        SetSolid(SOLID_BBOX);
        SetCollisionGroup(HL2COLLISION_GROUP_SPIT);
        UTIL_SetSize(this,vec3_origin,vec3_origin);
        SetGravity(blobGravity / max(1.f,sv_gravity.GetFloat()));
        SetTouch(&CBlobSpit::Impact);
        SetThink(&CBaseEntity::SUB_Remove);
        SetNextThink(gpGlobals->curtime+6);
    }
    void Impact(CBaseEntity *other)
    {
        if ( other==GetOwnerEntity() || other->GetCollisionGroup()==HL2COLLISION_GROUP_SPIT ||
            other->IsSolidFlagSet(FSOLID_VOLUME_CONTENTS|FSOLID_TRIGGER) ) return;
        SetTouch(NULL);
        trace_t tr = GetTouchTrace();
        if ( !(tr.surface.flags & SURF_SKY) )
        {
            if ( blob_debug.GetBool() ) Msg("Blob spit impact %s damage=%.2f\n",other->GetClassname(),
                other->m_takedamage == DAMAGE_NO ? 0.f : m_damage);
            if ( other->m_takedamage != DAMAGE_NO )
            {
                CBaseEntity *attacker = GetOwnerEntity();
                other->TakeDamage(CTakeDamageInfo(this,attacker ? attacker : this,m_damage,DMG_ACID));
            }
            else UTIL_DecalTrace(&tr,"BeerSplash");
            UTIL_BloodDrips(tr.endpos,tr.plane.normal,BLOOD_COLOR_YELLOW,5);
            if ( m_damage >= sk_dmg_spit_grenade.GetFloat()*.5f )
                EmitSound("Blob.SpitHit");
        }
        UTIL_Remove(this);
    }
};
LINK_ENTITY_TO_CLASS(blob_spit,CBlobSpit);
BEGIN_DATADESC(CBlobSpit)
    DEFINE_FIELD(CBlobSpit,m_damage,FIELD_FLOAT),
    DEFINE_FUNCTION(CBlobSpit,Impact),
END_DATADESC()

LINK_ENTITY_TO_CLASS(npc_blob,CNPC_Blob);
LINK_ENTITY_TO_CLASS(npc_blob_small,CNPC_Blob);
LINK_ENTITY_TO_CLASS(npc_blob_medium,CNPC_Blob);
LINK_ENTITY_TO_CLASS(npc_blob_large,CNPC_Blob);

IMPLEMENT_SERVERCLASS_ST(CNPC_Blob,DT_EP3Blob)
    SendPropArray(SendPropVector(SENDINFO_ARRAY(m_points),-1,SPROP_COORD),m_points),
    SendPropInt(SENDINFO(m_count),5,SPROP_UNSIGNED),
    SendPropFloat(SENDINFO(m_frost),8,0,0.f,1.f),
    SendPropFloat(SENDINFO(m_mineRadius),10,0,0.f,32.f),
END_SEND_TABLE()

BEGIN_DATADESC(CNPC_Blob)
    DEFINE_FIELD(CNPC_Blob,m_orderPoint,FIELD_POSITION_VECTOR),
    DEFINE_FIELD(CNPC_Blob,m_orderTarget,FIELD_EHANDLE),
    DEFINE_FIELD(CNPC_Blob,m_orderUntil,FIELD_TIME),
    DEFINE_FIELD(CNPC_Blob,m_orderAttack,FIELD_BOOLEAN),
    DEFINE_INPUTFUNC(CNPC_Blob,FIELD_STRING,"MoveToPosition",InputMoveToPosition),
    DEFINE_INPUTFUNC(CNPC_Blob,FIELD_STRING,"TentacleAttackEntity",InputTentacleAttackEntity),
    DEFINE_KEYFIELD(CNPC_Blob,m_startBrain,FIELD_BOOLEAN,"startAsBrain"),
    DEFINE_KEYFIELD(CNPC_Blob,m_brainPoints,FIELD_INTEGER,"brainParticleCount"),
    DEFINE_KEYFIELD(CNPC_Blob,m_canMerge,FIELD_BOOLEAN,"canMerge"),
    DEFINE_FIELD(CNPC_Blob,m_canRegenerate,FIELD_BOOLEAN),
    DEFINE_FIELD(CNPC_Blob,m_canLeap,FIELD_BOOLEAN),
    DEFINE_FIELD(CNPC_Blob,m_canTentacle,FIELD_BOOLEAN),
    DEFINE_INPUTFUNC(CNPC_Blob,FIELD_BOOLEAN,"EnableAutoRegeneration",InputEnableAutoRegeneration),
    DEFINE_INPUTFUNC(CNPC_Blob,FIELD_BOOLEAN,"EnableTentacleAttack",InputEnableTentacle),
    DEFINE_INPUTFUNC(CNPC_Blob,FIELD_BOOLEAN,"EnableLeap",InputEnableLeap),
    DEFINE_OUTPUT(CNPC_Blob,m_onSplit,"BlobSplit"),
    DEFINE_OUTPUT(CNPC_Blob,m_onExposed,"OnBrainExposed"),
    DEFINE_OUTPUT(CNPC_Blob,m_onHidden,"OnBrainHidden"),
    DEFINE_OUTPUT(CNPC_Blob,m_onThreeQuarters,"OnThreeQuartersArmor"),
    DEFINE_FIELD(CNPC_Blob,m_growNests,FIELD_BOOLEAN),
    DEFINE_FIELD(CNPC_Blob,m_nextNest,FIELD_TIME),
    DEFINE_INPUTFUNC(CNPC_Blob,FIELD_BOOLEAN,"EnableSpawnRegenerators",InputEnableSpawnRegenerators),
    DEFINE_FIELD(CNPC_Blob,m_frost,FIELD_FLOAT),
    DEFINE_FIELD(CNPC_Blob,m_lastChill,FIELD_TIME),
    DEFINE_FIELD(CNPC_Blob,m_thaw,FIELD_TIME),
    DEFINE_OUTPUT(CNPC_Blob,m_onFrozen,"BlobFrozen"),
    DEFINE_OUTPUT(CNPC_Blob,m_onUnfrozen,"BlobUnfrozen"),
    DEFINE_AUTO_ARRAY(CNPC_Blob,m_points,FIELD_VECTOR),
    DEFINE_FIELD(CNPC_Blob,m_count,FIELD_INTEGER),
    DEFINE_FIELD(CNPC_Blob,m_brainMax,FIELD_INTEGER),
    DEFINE_KEYFIELD(CNPC_Blob,m_blobType,FIELD_INTEGER,"blobType"),
    DEFINE_FIELD(CNPC_Blob,m_windup,FIELD_TIME),
    DEFINE_FIELD(CNPC_Blob,m_airborne,FIELD_TIME),
    DEFINE_FIELD(CNPC_Blob,m_cooldown,FIELD_TIME),
    DEFINE_FIELD(CNPC_Blob,m_collect,FIELD_TIME),
    DEFINE_FIELD(CNPC_Blob,m_jumpTarget,FIELD_POSITION_VECTOR),
    DEFINE_INPUTFUNC(CNPC_Blob,FIELD_STRING,"ForceThroughPipe",InputForceThroughPipe),
    DEFINE_FIELD(CNPC_Blob,m_pipeIn,FIELD_EHANDLE),
    DEFINE_FIELD(CNPC_Blob,m_pipeOut,FIELD_EHANDLE),
    DEFINE_FIELD(CNPC_Blob,m_tail,FIELD_EHANDLE),
    DEFINE_FIELD(CNPC_Blob,m_pipeMass,FIELD_INTEGER),
    DEFINE_FIELD(CNPC_Blob,m_pipeStart,FIELD_TIME),
    DEFINE_FIELD(CNPC_Blob,m_pipeDelay,FIELD_FLOAT),
    DEFINE_FIELD(CNPC_Blob,m_pipeInterval,FIELD_FLOAT),
    DEFINE_FIELD(CNPC_Blob,m_outInterval,FIELD_FLOAT),
    DEFINE_FIELD(CNPC_Blob,m_pipeScan,FIELD_TIME),
    DEFINE_FIELD(CNPC_Blob,m_approachUntil,FIELD_TIME),
    DEFINE_FIELD(CNPC_Blob,m_entry,FIELD_POSITION_VECTOR),
    DEFINE_FIELD(CNPC_Blob,m_outlet,FIELD_POSITION_VECTOR),
    DEFINE_FIELD(CNPC_Blob,m_shakeCount,FIELD_INTEGER),
    DEFINE_FIELD(CNPC_Blob,m_shakeAt,FIELD_TIME),
    DEFINE_KEYFIELD(CNPC_Blob,m_fast,FIELD_BOOLEAN,"shakeFastBlobs"),
    DEFINE_FIELD(CNPC_Blob,m_canShake,FIELD_BOOLEAN),
    DEFINE_INPUTFUNC(CNPC_Blob,FIELD_BOOLEAN,"EnableShakeBlobs",InputEnableShake),
    DEFINE_OUTPUT(CNPC_Blob,m_onShaken,"OnBlobsShakenOff"),
    DEFINE_FIELD(CNPC_Blob,m_limit,FIELD_INTEGER),
    DEFINE_FIELD(CNPC_Blob,m_armorMax,FIELD_INTEGER),
    DEFINE_FIELD(CNPC_Blob,m_prey,FIELD_EHANDLE),
    DEFINE_FIELD(CNPC_Blob,m_parent,FIELD_EHANDLE),
    DEFINE_FIELD(CNPC_Blob,m_speed,FIELD_VECTOR),
    DEFINE_FIELD(CNPC_Blob,m_wallNormal,FIELD_VECTOR),
    DEFINE_FIELD(CNPC_Blob,m_ledge,FIELD_POSITION_VECTOR),
    DEFINE_FIELD(CNPC_Blob,m_seenPos,FIELD_POSITION_VECTOR),
    DEFINE_FIELD(CNPC_Blob,m_seenUntil,FIELD_TIME),
    DEFINE_FIELD(CNPC_Blob,m_arm,FIELD_VECTOR),
    DEFINE_FIELD(CNPC_Blob,m_last,FIELD_TIME),
    DEFINE_FIELD(CNPC_Blob,m_scan,FIELD_TIME),
    DEFINE_FIELD(CNPC_Blob,m_attack,FIELD_TIME),
    DEFINE_FIELD(CNPC_Blob,m_cling,FIELD_TIME),
    DEFINE_FIELD(CNPC_Blob,m_regen,FIELD_TIME),
    DEFINE_FIELD(CNPC_Blob,m_merge,FIELD_TIME),
    DEFINE_FIELD(CNPC_Blob,m_die,FIELD_TIME),
    DEFINE_FIELD(CNPC_Blob,m_stun,FIELD_TIME),
    DEFINE_INPUTFUNC(CNPC_Blob,FIELD_BOOLEAN,"EnableSpit",InputEnableSpit),
    DEFINE_FIELD(CNPC_Blob,m_canSpit,FIELD_BOOLEAN),
    DEFINE_FIELD(CNPC_Blob,m_nextSpit,FIELD_TIME),
    DEFINE_FIELD(CNPC_Blob,m_sieve,FIELD_BOOLEAN),
    DEFINE_FUNCTION(CNPC_Blob,Simulate),
    DEFINE_INPUTFUNC(CNPC_Blob,FIELD_STRING,"TestSplit",InputTestSplit),
    DEFINE_INPUTFUNC(CNPC_Blob,FIELD_FLOAT,"RegenerateParticles",InputRegenerate),
END_DATADESC()

void CNPC_Blob::Event(const char *event)
{
    if ( blob_debug.GetBool() )
        Msg("Blob %d %s hp=%d points=%d pos=%.0f %.0f %.0f t=%.2f\n",entindex(),event,GetHealth(),
            (int)m_count,GetAbsOrigin().x,GetAbsOrigin().y,GetAbsOrigin().z,gpGlobals->curtime);
}

void CNPC_Blob::Precache()
{
    PrecacheModel("models/crossbow_bolt.mdl");
    UTIL_PrecacheOther("blob_regenerator");
    for ( int i=0; i<ARRAYSIZE(spitModels); ++i ) PrecacheModel(spitModels[i]);
    PrecacheScriptSound("Weapon_IceGun.SculpturePreShatter");
    PrecacheScriptSound("Blob.Spit");
    PrecacheScriptSound("Blob.SpitHit");
}

void CNPC_Blob::Spawn()
{
    Precache();
    SetModel("models/crossbow_bolt.mdl");
    SetMoveType(MOVETYPE_NONE);
    SetSolid(SOLID_CUSTOM);
    m_takedamage = DAMAGE_YES;
    m_limit = ClassMatches("npc_blob_small") ? 14 : ClassMatches("npc_blob_medium") ? 22 : BLOB_POINTS;
    if ( m_blobType<BLOB_TYPE_GENERIC || m_blobType>BLOB_TYPE_SPAWNER ) m_blobType = BLOB_TYPE_GENERIC;
    bool leaper = m_blobType==BLOB_TYPE_LEAPER;
    bool spawner = m_blobType==BLOB_TYPE_SPAWNER;
    int armor = spawner ? blob_spawner_health.GetInt() : leaper ? blob_leaper_health.GetInt() : blob_health.GetInt();
    m_armorMax = max(1,armor*m_limit/BLOB_POINTS);
    m_canShake = spawner;
    m_canLeap = leaper;
    m_canTentacle = m_blobType==BLOB_TYPE_GENERIC;
    m_canRegenerate = m_blobType==BLOB_TYPE_GENERIC;
    m_brainPoints = clamp(m_brainPoints,1,m_limit-1);
    if ( spawner ) SetRenderColor(153,255,153);
    m_jumpTarget.Init();
    if ( leaper ) SetRenderColor(255,208,208);
    if ( m_blobType==BLOB_TYPE_SPITTER ) SetRenderColor(135,180,255);
    m_brainMax = max(1,blob_brain_health.GetInt());
    SetHealth(m_brainMax + m_armorMax);
    m_count = m_limit;
    if ( m_startBrain )
    {
        SetHealth(m_brainMax);
        m_count = m_brainPoints;
        m_regen = gpGlobals->curtime+max(.1f,blob_regeneration_time.GetFloat());
    }
    m_speed.Init();
    m_wallNormal.Init();
    m_ledge.Init();
    m_orderPoint.Init();
    m_seenPos.Init();
    m_arm.Init();
    m_last = gpGlobals->curtime;
    m_attack = m_last + .5f;
    m_canSpit = !leaper && !spawner;
    m_nextSpit = m_last+.85f;
    for ( int i=0; i<BLOB_POINTS; ++i ) m_points.GetForModify(i).Init();
    Shape(.2f,vec3_origin);
    SetThink(&CNPC_Blob::Simulate);
    SetNextThink(m_last+.05f);
    Event("spawn");
    if ( m_startBrain ) CheckArmor(m_brainMax+1);
}

void CNPC_Blob::InputEnableAutoRegeneration(inputdata_t &data)
{
    if ( m_blobType!=BLOB_TYPE_GENERIC || m_limit<=1 ) return;
    m_canRegenerate = data.value.Bool();
    Event(m_canRegenerate ? "auto regen enabled" : "auto regen disabled");
}

void CNPC_Blob::InputEnableTentacle(inputdata_t &data)
{
    if ( m_blobType!=BLOB_TYPE_GENERIC || m_limit<=1 ) return;
    m_canTentacle = data.value.Bool();
    if ( !m_canTentacle ) m_cling = 0;
    Event(m_canTentacle ? "tentacle enabled" : "tentacle disabled");
}

void CNPC_Blob::InputEnableLeap(inputdata_t &data)
{
    if ( m_blobType!=BLOB_TYPE_GENERIC || m_limit<=1 ) return;
    m_canLeap = data.value.Bool();
    if ( !m_canLeap && m_windup ) EndLeap();
    Event(m_canLeap ? "leap enabled" : "leap disabled");
}

void CNPC_Blob::CheckArmor(int previousHP)
{
    float threshold = m_armorMax*.75f;
    if ( previousHP-m_brainMax>=threshold && GetHealth()-m_brainMax<threshold )
    {
        Event("armor below 75 percent");
        m_onThreeQuarters.FireOutput(this,this);
    }
    if ( GetHealth()<=0 ) return;
    if ( previousHP>m_brainMax && GetHealth()<=m_brainMax )
    {
        Event("brain exposed");
        m_onExposed.FireOutput(this,this);
    }
    else if ( previousHP<=m_brainMax && GetHealth()>m_brainMax )
    {
        Event("brain hidden");
        m_onHidden.FireOutput(this,this);
    }
}

void CNPC_Blob::Regenerate(float fraction)
{
    if ( m_pipeMass || m_die || m_limit<=1 || fraction <= 0 ) return;
    int previousHP = GetHealth();
    int brain = m_brainMax;
    SetHealth(min(brain+m_armorMax,GetHealth()+int(m_armorMax*min(1.f,fraction)+.5f)));
    m_count = min(m_limit,(int)m_count+(int)((m_limit-m_brainPoints)*min(1.f,fraction)+.5f));
    if ( GetHealth()>brain ) m_count = max((int)m_count,m_brainPoints+1);
    CheckArmor(previousHP);
    Event("regenerated");
}

int CNPC_Blob::OnTakeDamage(const CTakeDamageInfo &info)
{
    int type = info.GetDamageType();
    if ( m_die || type == DMG_CRUSH || type == DMG_ACID || info.GetDamage() <= 0 ) return 0;
    int brain = m_brainMax;
    int previousHP = GetHealth();
    float damage = info.GetDamage();
    if ( type & DMG_BLAST ) damage = max(damage,float(GetHealth()-brain));
    if ( type & DMG_BUCKSHOT ) damage *= GetHealth() > brain ? .25f : .5f;
    SetHealth(max(0,GetHealth()-max(1,int(damage+.5f))));
    if ( GetHealth() <= m_brainMax ) m_cling = 0;
    m_regen = gpGlobals->curtime + max(.1f,blob_regeneration_time.GetFloat());
    m_count = m_brainPoints+(m_limit-m_brainPoints)*clamp(GetHealth()-brain,0,m_armorMax)/max(1,m_armorMax);
    if ( GetHealth()>brain ) m_count = max((int)m_count,m_brainPoints+1);
    CheckArmor(previousHP);
    if ( !GetHealth() )
    {
        m_takedamage = DAMAGE_NO;
        SetSolid(SOLID_NONE);
        m_die = gpGlobals->curtime+1.5f;
        m_prey = NULL;
        Event("dying");
    }
    else
    {
        if ( type & (DMG_BLAST|DMG_BURN) ) m_stun = gpGlobals->curtime+.7f;
        Event(GetHealth() <= brain ? "exposed" : "hit");
    }
    return 1;
}

// A split shares the existing health and particle budget. Only the smaller
// group follows its sibling, and only after EP3's two second separation.
void CNPC_Blob::Split(const char *name)
{
    if ( m_thaw || m_pipeMass || m_pipeIn || m_die || m_parent || gpGlobals->curtime < m_merge || m_brainMax<2 || m_armorMax<2 || m_count < 2*m_brainPoints+2 || GetHealth()<2 ) return;
    CNPC_Blob *other = static_cast<CNPC_Blob *>(CreateEntityByName("npc_blob"));
    if ( !other ) return;
    other->m_blobType = m_blobType;
    UTIL_SetOrigin(other,GetAbsOrigin());
    if ( DispatchSpawn(other)<0 ) return;
    other->Activate();
    other->SetName(name && *name ? AllocPooledString(name) : GetEntityName());
    other->m_canMerge = m_canMerge;
    if ( m_canMerge ) other->m_parent = this;
    other->m_canRegenerate = m_canRegenerate;
    other->m_canLeap = m_canLeap;
    other->m_canTentacle = m_canTentacle;
    other->m_brainPoints = m_brainPoints;
    other->m_growNests = m_growNests;
    other->m_nextNest = m_nextNest;
    other->m_canSpit = m_canSpit;
    other->m_canShake = m_canShake;
    other->m_fast = m_fast;
    other->m_shakeAt = m_shakeAt;
    other->m_merge = m_merge = gpGlobals->curtime+2;
    other->m_stun = m_stun = gpGlobals->curtime+.7f;
    other->m_count = (m_count-1)/2;
    m_count = m_count-other->m_count;
    other->m_limit = other->m_count;
    other->m_brainMax = m_brainMax/2;
    m_brainMax -= other->m_brainMax;
    other->m_armorMax = m_armorMax/2;
    m_armorMax -= other->m_armorMax;
    m_limit -= other->m_limit;
    other->SetHealth(GetHealth()/2);
    SetHealth(GetHealth()-other->GetHealth());
    other->m_speed.Init(0,210,90);
    m_speed.Init(0,-210,90);
    m_cling = 0;
    Event("split");
    m_onSplit.FireOutput(this,other);
}

bool CNPC_Blob::ClearPath(Vector end)
{
    trace_t tr;
    UTIL_TraceLine(GetAbsOrigin(),end,blobMask,this,COLLISION_GROUP_NONE,&tr);
    return tr.fraction == 1 && !tr.startsolid;
}

// With no NAV_CRAWL links in retail maps, build a short climb only when
// the last visible goal lies above a reachable lip. Sweep the entire hull
// up the near side and across the top before committing to either move.
static const Vector blobMins(-9,-9,-18), blobMaxs(9,9,9);

bool CNPC_Blob::StartCrawl(const trace_t &wall,Vector goal)
{
    Vector pos = GetAbsOrigin();
    if ( wall.startsolid || fabsf(wall.plane.normal.z)>.1f || goal.z<pos.z+30 ||
         DotProduct(goal-pos,wall.plane.normal)>-10 || m_sieve ) return false;
    Vector normal = wall.plane.normal;
    normal.z = 0;
    VectorNormalize(normal);
    Vector above = pos;
    above.z = goal.z+6;
    trace_t tr;
    UTIL_TraceHull(pos,above,blobMins,blobMaxs,blobMask,this,COLLISION_GROUP_NONE,&tr);
    if ( tr.startsolid || tr.fraction<1 ) return false;
    Vector over = above-normal*32;
    UTIL_TraceHull(above,over,blobMins,blobMaxs,blobMask,this,COLLISION_GROUP_NONE,&tr);
    if ( tr.startsolid || tr.fraction<1 ) return false;
    Vector below = over;
    below.z = pos.z;
    UTIL_TraceHull(over,below,blobMins,blobMaxs,blobMask,this,COLLISION_GROUP_NONE,&tr);
    if ( tr.startsolid || tr.fraction==1 || tr.plane.normal.z<.7f || tr.endpos.z<=pos.z+18 ) return false;
    // A clear landing is not sufficient if there is an overhang at the rim.
    Vector landing = tr.endpos+Vector(0,0,2);
    Vector lip = pos;
    lip.z = landing.z;
    UTIL_TraceHull(lip,landing,blobMins,blobMaxs,blobMask,this,COLLISION_GROUP_NONE,&tr);
    if ( tr.startsolid || tr.fraction<1 ) return false;
    m_ledge = landing;
    m_wallNormal = normal;
    m_speed.Init();
    m_arm.Init();
    m_cling = 0;
    Event("wall start");
    return true;
}

void CNPC_Blob::Crawl(float dt)
{
    Vector pos = GetAbsOrigin();
    bool vertical = pos.z<m_ledge.z-.1f;
    Vector delta = vertical ? Vector(0,0,m_ledge.z-pos.z) : m_ledge-pos;
    float left = VectorNormalize(delta);
    float advance = min(104.f*dt,left);
    trace_t tr;
    if ( vertical && left>20 )
    {
        // Detach if the supporting brush moved away under us.
        UTIL_TraceHull(pos,pos-m_wallNormal*18,blobMins,blobMaxs,blobMask,this,COLLISION_GROUP_NONE,&tr);
        if ( tr.fraction==1 || tr.startsolid )
        {
            m_wallNormal.Init();
            m_speed.Init();
            Event("wall detached");
            return;
        }
    }
    UTIL_TraceHull(pos,pos+delta*advance,blobMins,blobMaxs,blobMask,this,COLLISION_GROUP_NONE,&tr);
    if ( tr.startsolid || tr.fraction<1 )
    {
        m_wallNormal.Init();
        m_speed.Init();
        Event("wall blocked");
        return;
    }
    m_speed = delta*(advance/dt);
    UTIL_SetOrigin(this,tr.endpos);
    if ( !vertical && advance>=left )
    {
        m_wallNormal.Init();
        m_speed.Init();
        m_scan = gpGlobals->curtime;
        Event("wall landed");
    }
}

void CNPC_Blob::Flow(float dt,Vector goal,bool moving)
{
    Vector pos = GetAbsOrigin(), dir = goal-pos;
    dir.z = 0;
    float dist = VectorNormalize(dir);
    float speed = moving ? min(104.f,dist*4.f) : 0;
    float rate = min(1.f,dt*(gpGlobals->curtime < m_stun ? 2.f : 7.f));
    m_speed.x += (dir.x*speed-m_speed.x)*rate;
    m_speed.y += (dir.y*speed-m_speed.y)*rate;
    m_speed.z = max(-460.f,m_speed.z-dt*600);
    Vector delta = m_speed*dt;
    const Vector &lo = blobMins, &hi = blobMaxs;
    trace_t tr;
    // Step up for stairs, then settle to the floor. Never bypass solid walls.
    Vector step(0,0,18);
    UTIL_TraceHull(pos,pos+step,lo,hi,blobMask,this,COLLISION_GROUP_NONE,&tr);
    Vector start = tr.endpos;
    UTIL_TraceHull(start,start+Vector(delta.x,delta.y,0),lo,hi,blobMask,this,COLLISION_GROUP_NONE,&tr);
    if ( moving && tr.fraction<1 && StartCrawl(tr,goal) ) return;
    Vector to = tr.endpos;
    UTIL_TraceHull(to,Vector(to.x,to.y,pos.z+delta.z),lo,hi,blobMask,this,COLLISION_GROUP_NONE,&tr);
    if ( tr.fraction < 1 ) m_speed.z = 0;
    if ( !tr.startsolid ) UTIL_SetOrigin(this,tr.endpos);
    Vector pad(24,24,16);
    UTIL_TraceHull(GetAbsOrigin(),GetAbsOrigin(),-pad,pad,CONTENTS_GRATE,this,COLLISION_GROUP_NONE,&tr);
    if ( (tr.startsolid != 0) != m_sieve )
    {
        m_sieve = tr.startsolid;
        Event(m_sieve ? "sieve enter" : "sieve exit");
    }
}

void BlobAcidBurst(CBaseEntity *mine,float factor)
{
    Vector origin = mine->GetAbsOrigin();
    int count = random->RandomInt(10,14);
    int fired = 0;
    for ( int i=0; i<count; ++i )
    {
        CBlobSpit *drop = static_cast<CBlobSpit *>(CBaseEntity::CreateNoSpawn("blob_spit",origin,vec3_angle,mine->GetOwnerEntity()));
        if ( !drop || DispatchSpawn(drop)<0 ) break;
        if ( mine->NameMatches("ep3_blob_test") ) drop->SetName(mine->GetEntityName());
        int size = random->RandomInt(0,2);
        drop->SetModel(spitModels[size]);
        drop->m_damage = factor*sk_dmg_spit_grenade.GetFloat()*(size==2 ? .5f : size==1 ? .25f : .125f);
        drop->SetGravity(300.f/max(1.f,sv_gravity.GetFloat()));
        Vector dir = RandomVector(-1.f,1.f);
        float z = fabsf(dir.z);
        dir.z = 0;
        VectorNormalize(dir);
        dir.z = .3f+.7f*z;
        drop->SetAbsVelocity(dir*300);
        drop->SetLocalAngularVelocity(QAngle(random->RandomFloat(-500,-250),
            random->RandomFloat(-500,-250),random->RandomFloat(-500,-250)));
        ++fired;
    }
    if ( blob_debug.GetBool() ) Msg("Blob mine burst drops=%d t=%.2f\n",fired,gpGlobals->curtime);
}

void CNPC_Blob::Spit(Vector start,Vector target)
{
    float now = gpGlobals->curtime;
    m_nextSpit = now+.25f;
    if ( sk_blob_spit_speed.GetFloat()<=0 || sv_gravity.GetFloat()<=0 ) return;
    if ( m_prey->IsPlayer() && (target-start).Length()>480 )
    {
        Vector facing;
        static_cast<CBasePlayer *>(m_prey.Get())->EyeVectors(&facing);
        if ( DotProduct(facing,start-target)>0 )
            target = m_prey->EyePosition()+m_prey->GetAbsVelocity()*.5f;
    }
    target.z += random->RandomFloat(0,32);
    // EP3 GetSpitVector: raise the apex under gravity, then try a faster,
    // flatter arc if the first trajectory would hit the ceiling.
    for ( int attempt=0; attempt<2; ++attempt )
    {
        float speed = max(1.f,sk_blob_spit_speed.GetFloat())*(attempt ? 1.5f : 1.f);
        float flight = (target-start).Length()/speed;
        if ( flight<.01f || flight>5.9f ) continue;
        Vector toss = (target-start)/flight;
        toss.z += blobGravity*flight*.5f;
        Vector from = start;
        int j;
        for ( j=1; j<=8; ++j )
        {
            float t = flight*j/8.f;
            Vector to = start+toss*t-Vector(0,0,.5f*blobGravity*t*t);
            trace_t tr;
            UTIL_TraceLine(from,to,MASK_SOLID_BRUSHONLY,this,COLLISION_GROUP_NONE,&tr);
            if ( tr.startsolid || tr.fraction<1 ) break;
            from = to;
        }
        if ( j<=8 ) continue;
        CSoundEnt::InsertSound(SOUND_DANGER,target,180,flight,this);
        float velocity = VectorNormalize(toss);
        int fired = 0;
        for ( int i=0; i<6; ++i )
        {
            CBlobSpit *drop = static_cast<CBlobSpit *>(CreateNoSpawn("blob_spit",start,vec3_angle,this));
            if ( !drop || DispatchSpawn(drop)<0 ) break;
            int size = i ? random->RandomInt(0,1) : 2;
            if ( i ) drop->SetModel(spitModels[size]);
            drop->m_damage = sk_dmg_spit_grenade.GetFloat()*(size==2 ? .5f : size==1 ? .25f : .125f);
            Vector aim = toss;
            if ( i ) aim += RandomVector(-.035f,.035f);
            drop->SetAbsVelocity(aim*velocity);
            drop->SetLocalAngularVelocity(QAngle(random->RandomFloat(-500,-250),
                random->RandomFloat(-500,-250),random->RandomFloat(-500,-250)));
            ++fired;
        }
        if ( !fired ) return;
        EmitSound("Blob.Spit");
        UTIL_BloodDrips(start,toss,BLOOD_COLOR_YELLOW,8);
        if ( blob_debug.GetBool() ) Msg("Blob spit launched=%d flight=%.2f\n",fired,flight);
        m_nextSpit = now+(m_count<=m_brainPoints ? random->RandomFloat(.4f,.7f) : random->RandomFloat(.5f,1.f));
        return;
    }
}

// SCHED_BLOB_LEAP: contract for 1.7 seconds, one damaging flight, then
// collect the dispersed group for two seconds before resuming pursuit.
void CNPC_Blob::EndLeap()
{
    m_airborne = m_windup = 0;
    m_cooldown = gpGlobals->curtime+random->RandomFloat(5,7);
    m_collect = gpGlobals->curtime+2;
    m_attack = m_collect;
    m_speed.Init();
    int cool = m_blobType==BLOB_TYPE_LEAPER ? 208 : 255;
    SetRenderColor(255,cool,cool);
    Event("leap end");
}

void CNPC_Blob::Leap(float dt)
{
    float now = gpGlobals->curtime;
    Vector pos = GetAbsOrigin();
    if ( now<m_stun )
    {
        EndLeap();
        return;
    }
    if ( m_windup )
    {
        if ( !m_prey || !m_prey->IsAlive() || m_prey->IsMarkedForDeletion() || (m_prey->GetFlags() & FL_NOTARGET) )
        {
            EndLeap();
            return;
        }
        Vector target = m_prey->WorldSpaceCenter();
        if ( ClearPath(target) ) m_jumpTarget = target;
        float charge = clamp(1.f-(m_windup-now)/1.7f,0.f,1.f);
        SetRenderColor(255,208-66*charge,208-66*charge);
        if ( now<m_windup ) return;
        m_windup = 0;
        m_airborne = now+.5f;
        Vector delta = m_jumpTarget-pos;
        float travel = clamp(delta.Length2D()/max(1.f,blob_leap_velocity.GetFloat()),.23f,.5f);
        m_speed = delta/travel;
        if ( m_speed.Length()>blob_leap_velocity.GetFloat() )
        {
            VectorNormalize(m_speed);
            m_speed *= max(1.f,blob_leap_velocity.GetFloat());
        }
        m_speed.z += 300.f*travel;
        Event("leap launch");
    }
    // Integrate only the airborne portion of the last tick, including after load.
    dt = min(dt,max(.001f,m_airborne-now+dt));
    Vector end = pos+m_speed*dt-Vector(0,0,300.f*dt*dt);
    m_speed.z -= 600.f*dt;
    trace_t tr;
    Vector extent(13,13,18);
    UTIL_TraceHull(pos,end,-extent,extent,MASK_NPCSOLID & ~CONTENTS_GRATE,this,COLLISION_GROUP_NONE,&tr);
    if ( !tr.startsolid ) UTIL_SetOrigin(this,tr.endpos);
    if ( tr.fraction<1 || tr.startsolid || now>=m_airborne )
    {
        CBaseEntity *hit = tr.m_pEnt;
        if ( hit && (hit->IsPlayer() || hit->MyNPCPointer()) && hit->IsAlive() && m_count>m_brainPoints )
        {
            CTakeDamageInfo damage(this,this,max(0.f,blob_leap_damage.GetFloat()),DMG_ACID);
            CalculateMeleeDamageForce(&damage,m_speed,hit->WorldSpaceCenter());
            hit->TakeDamage(damage);
            Event("leap hit");
        }
        EndLeap();
    }
}

void CNPC_Blob::InputMoveToPosition(inputdata_t &data)
{
    CBaseEntity *point = gEntList.FindEntityByName(NULL,data.value.String(),data.pActivator);
    if ( point ) Order(point->GetAbsOrigin(),NULL);
}

void CNPC_Blob::InputTentacleAttackEntity(inputdata_t &data)
{
    CBaseEntity *victim = gEntList.FindEntityByName(NULL,data.value.String(),data.pActivator);
    if ( victim ) Order(victim->WorldSpaceCenter(),victim);
}

bool CNPC_Blob::Order(Vector point,CBaseEntity *victim)
{
    if ( m_die || m_limit<=1 || m_pipeMass || m_pipeIn || m_parent || m_airborne || m_shakeCount ) return false;
    if ( victim && (!m_canTentacle || m_count<16 || victim==this || victim->IsMarkedForDeletion() ||
        !victim->IsAlive() || victim->m_takedamage!=DAMAGE_YES) ) return false;
    if ( m_windup ) EndLeap();
    m_prey = NULL;
    m_cling = 0;
    m_orderPoint = point;
    m_orderAttack = victim!=NULL;
    m_orderTarget = victim;
    m_orderUntil = gpGlobals->curtime+max(6.f,(point-GetAbsOrigin()).Length()/70.f+3.f);
    Event(victim ? "order attack" : "order move");
    return true;
}

bool CNPC_Blob::Strike(CBaseEntity *target,Vector goal,Vector &arm)
{
    Vector dir = goal-GetAbsOrigin();
    float f = clamp((gpGlobals->curtime-m_attack)*2.6f,0.f,1.f);
    arm = dir*f + Vector(0,0,22*sinf(f*3.14159f));
    if ( f<1 || (m_arm-dir).Length()>=22 ) return false;
    m_attack = gpGlobals->curtime+1.5f;
    CTakeDamageInfo hit(this,this,15,DMG_SLASH);
    CalculateMeleeDamageForce(&hit,dir,goal,.2f);
    target->TakeDamage(hit);
    Event("tentacle");
    return true;
}

bool CNPC_Blob::FollowOrder(float dt)
{
    float now = gpGlobals->curtime;
    if ( !m_orderUntil ) return false;
    CBaseEntity *victim = m_orderTarget;
    if ( now>=m_orderUntil || (m_orderAttack && (!victim || !victim->IsAlive() ||
        victim->IsMarkedForDeletion() || victim->m_takedamage!=DAMAGE_YES || !m_canTentacle || m_count<16)) )
    {
        m_orderUntil = 0;
        m_orderTarget = NULL;
        Event("order cancelled");
        return false;
    }
    Vector goal = victim ? victim->WorldSpaceCenter() : m_orderPoint;
    Vector offset = goal-GetAbsOrigin();
    bool close = victim ? offset.Length()<min(184.f,.8f*blob_tentacle_length.GetFloat()) && ClearPath(goal)
                        : offset.Length2D()<16 && fabsf(offset.z)<30;
    Vector arm = vec3_origin;
    if ( close && now>=m_stun && !m_sieve &&
        (!victim || (now>=m_attack && Strike(victim,goal,arm))) )
    {
        m_orderUntil = 0;
        m_orderTarget = NULL;
        Event(victim ? "order hit" : "order arrived");
    }
    Flow(dt,goal,!close && now>=m_stun);
    Shape(dt,arm);
    return true;
}

void CNPC_Blob::Hunt(float dt)
{
    float now = gpGlobals->curtime;
    Vector pos = GetAbsOrigin();
    if ( m_wallNormal != vec3_origin )
    {
        if ( now>=m_stun )
        {
            Crawl(dt);
            Shape(dt,vec3_origin);
            return;
        }
        m_wallNormal.Init();
    }
    if ( FollowOrder(dt) ) return;
    if ( m_prey && (!m_prey->IsAlive() || m_prey->IsMarkedForDeletion() || (m_prey->GetFlags() & FL_NOTARGET)) )
        m_prey = NULL;
    if ( m_prey && !ClearPath(m_prey->WorldSpaceCenter()) )
    {
        if ( now<m_seenUntil && m_seenPos.z>pos.z+30 )
        {
            // Chase a remembered waypoint, never aim attacks through cover.
            m_cling = 0;
            Flow(dt,m_seenPos,now>=m_stun);
            Shape(dt,vec3_origin);
            return;
        }
        m_prey = NULL;
    }
    if ( !m_prey ) m_cling = 0;
    if ( !m_prey && now >= m_scan )
    {
        m_scan = now+.3f;
        CBaseEntity *p = NULL;
        float best = FLT_MAX;
        while ( (p=gEntList.FindEntityInSphere(p,pos,m_canSpit ? blobRange : 850.f)) != NULL )
        {
            if ( (!p->IsPlayer() && !p->MyNPCPointer()) || !p->IsAlive() || p->IsMarkedForDeletion() ||
                p->GetFlags() & FL_NOTARGET || p->m_takedamage == DAMAGE_NO ) continue;
            float score = (p->WorldSpaceCenter()-pos).Length()+(p->IsPlayer() ? 128.f : 0.f);
            if ( score < best && ClearPath(p->WorldSpaceCenter()) )
            {
                m_prey = p;
                best = score;
            }
        }
        if ( m_prey ) Event(m_prey->GetClassname());
    }
    if ( m_prey )
    {
        m_seenPos = m_prey->WorldSpaceCenter();
        m_seenUntil = now+3.f;
    }
    CNPC_Blob *parent = static_cast<CNPC_Blob *>(m_parent.Get());
    bool join = parent && !parent->m_thaw && !parent->m_pipeMass && !parent->m_die && now >= m_merge && ClearPath(parent->GetAbsOrigin());
    if ( join && (parent->GetAbsOrigin()-pos).Length() < 36 )
    {
        bool exposed = parent->GetHealth()<=parent->m_brainMax;
        parent->m_limit = min(BLOB_POINTS,parent->m_limit+m_limit);
        parent->m_armorMax += m_armorMax;
        parent->m_brainMax += m_brainMax;
        parent->m_count = min(parent->m_limit,parent->m_count+m_count);
        parent->SetHealth(parent->GetHealth()+GetHealth());
        if ( exposed ) parent->CheckArmor(parent->m_brainMax);
        parent->Event("merged");
        UTIL_Remove(this);
        return;
    }
    Vector goal = join ? parent->GetAbsOrigin() : m_prey ? m_prey->WorldSpaceCenter() : pos;
    Vector dir = goal-pos;
    float dist = dir.Length();
    if ( !join && !m_parent && m_prey && now>=m_pipeScan && now>=m_merge && !m_shakeCount )
    {
        FindPipe(goal);
        if ( m_pipeIn ) return;
    }
    if ( m_canShake && !join && !m_sieve && now>=m_stun && now>=m_merge &&
        ((m_prey && now>=m_shakeAt) || m_shakeCount>0) )
    {
        Shake();
        if ( m_shakeCount>0 )
        {
            Flow(dt,pos,false);
            Shape(dt,vec3_origin);
            return;
        }
    }
    if ( m_canLeap && (m_count>m_brainPoints || m_blobType==BLOB_TYPE_LEAPER) && !join && m_prey && !m_sieve &&
        now>=m_stun && now>=m_merge && now>=m_cooldown && m_speed.z==0 &&
        dist>53 && dist<=200 && blob_leap_velocity.GetFloat()>0 )
    {
        m_speed.Init();
        m_jumpTarget = goal;
        m_windup = now+1.7f;
        Event("leap windup");
        Shape(dt,vec3_origin);
        return;
    }
    bool attack = !join && m_prey && now >= m_stun && !m_sieve && dist < min(184.f,.8f*blob_tentacle_length.GetFloat());
    Vector arm = vec3_origin;
    // Give the tentacle priority up close and leave a brief windup.
    if ( !join && m_prey && !m_sieve && m_canSpit && sk_blob_spit_speed.GetFloat()>0 && now>=m_stun && now>=m_merge &&
        dist<=blobRange && dist>(m_count<=m_brainPoints ? 60.f : m_blobType==BLOB_TYPE_SPITTER ? 120.f : max(120.f,.8f*blob_tentacle_length.GetFloat())) )
    {
        if ( m_count>m_brainPoints && now>=m_nextSpit-.35f && ClearPath(pos+Vector(0,0,60)) )
            arm.z = 60*clamp((now-m_nextSpit+.35f)/.3f,0.f,1.f);
        if ( now>=m_nextSpit ) Spit(pos+arm,goal);
    }
    if ( attack && m_count>m_brainPoints && dist <= 53 && m_prey->IsPlayer() && now >= m_attack )
    {
        m_attack = now + max(.05f,blob_touch_damage_frequency.GetFloat());
        m_prey->TakeDamage(CTakeDamageInfo(this,this,max(0.f,blob_touch_damage.GetFloat()),DMG_ACID));
        Event("contact");
    }
    if ( attack && m_canTentacle && dist > 53 && m_count >= 16 && now >= m_attack )
        Strike(m_prey,goal,arm);
    if ( attack && m_canTentacle && m_count > m_brainPoints && dist < 53 && m_prey && !m_prey->IsPlayer() && m_prey->IsAlive() )
    {
        arm = dir;
        if ( !m_cling ) { m_cling = now+1.75f; Event("cling"); }
        if ( now >= m_cling )
        {
            CBaseEntity *victim = m_prey;
            m_prey = NULL;
            m_cling = 0;
            victim->TakeDamage(CTakeDamageInfo(this,this,max(100,victim->GetHealth()*2),DMG_PHYSGUN|DMG_REMOVENORAGDOLL));
            if ( !victim->IsAlive() || victim->IsMarkedForDeletion() )
            {
                Regenerate(.35f);
                Event("consumed");
            }
        }
    }
    else m_cling = 0;
    bool pursue = m_prey && (!m_prey->IsPlayer() || dist>42);
    if ( m_blobType==BLOB_TYPE_SPAWNER && dist<350 ) pursue = false;
    if ( m_blobType==BLOB_TYPE_SPITTER && m_canSpit && sk_blob_spit_speed.GetFloat()>0 && dist<=360 ) pursue = false;
    Flow(dt,goal,now>=m_stun && (join || pursue));
    Shape(dt,arm);
}

void CNPC_Blob::Shape(float dt,Vector reach)
{
    float now = gpGlobals->curtime;
    m_arm += (reach-m_arm)*min(1.f,dt*13);
    int fingers = min(m_count/2,(int)ceilf(m_arm.Length()/13.f));
    int body = m_count-fingers;
    float r = sqrtf((float)m_count)*4.7f;
    if ( m_windup ) r *= .52f+.48f*clamp((m_windup-now)/1.7f,0.f,1.f);
    if ( m_collect>now ) r *= 1.f+.42f*clamp((m_collect-now)*.5f,0.f,1.f);
    Vector lo(0,0,0), hi(0,0,0);
    for ( int i=0; i<m_count; ++i )
    {
        float a = i*2.399963f+now*.85f;
        Vector target;
        if ( i >= body )
        {
            float t = float(i-body+1)/fingers;
            target = m_arm*t + Vector(0,0,11*sinf(t*3.14159f));
        }
        else
        {
            float z = 2.f*(i+.5f)/body-1;
            float span = r*sqrtf(1-z*z)*(1+.12f*sinf(now*4+i));
            target.Init(span*cosf(a),span*sinf(a),z*r*.74f+3*sinf(now*5+i));
            target -= m_speed*((m_airborne ? .026f : .06f)*(1-z));
            if ( m_windup ) target.z -= 5;
            if ( m_collect>now ) target.z *= .55f;
            if ( m_shakeCount ) target += Vector(6*sinf(now*23+i),4*cosf(now*25+i),7*sinf(now*29+i));
            if ( m_cling ) target.z += (z+1)*14;
            if ( m_sieve )
            {
                Vector axis(m_speed.x,m_speed.y,0);
                VectorNormalize(axis);
                target = axis*DotProduct(target,axis)*1.75f+.45f*target;
                target.z += (i%3-1)*11;
            }
            if ( m_die ) { target.z = -16; target *= 1.35f; }
            if ( m_wallNormal!=vec3_origin && !m_die && m_ledge.z-GetAbsOrigin().z>2 )
            {
                // Flatten the gel against its contact plane and stretch it
                // along the direction of travel instead of clipping the wall.
                float depth = DotProduct(target,m_wallNormal);
                target += m_wallNormal*(max(1.f,9.f+depth*.42f)-depth);
                target.z *= 1.55f;
            }
            else target.z = max(-11.f,target.z);
        }
        Vector &v = m_points.GetForModify(i);
        v += (target-v)*min(1.f,dt*(i>=body ? 16.f : 8.f));
        VectorMin(lo,v,lo);
        VectorMax(hi,v,hi);
    }
    Vector pad(18,18,18);
    UTIL_SetSize(this,lo-pad,hi+pad);
}

// Ice coating on a fluid must preserve the particles and the original brain.
bool CNPC_Blob::Chill(float amount)
{
    if ( m_die || m_pipeMass || m_limit<=1 || m_thaw || amount<=0 ) return false;
    m_lastChill = gpGlobals->curtime;
    m_frost = min(1.f,m_frost+amount);
    if ( m_frost < 1.f ) return true;
    m_thaw = m_lastChill+5.f;
    m_cling = 0;
    EmitSound("Weapon_IceGun.SculpturePreShatter");
    Event("frozen");
    m_onFrozen.FireOutput(this,this);
    return false;
}
void CNPC_Blob::Simulate()
{
    float now = gpGlobals->curtime;
    float dt = clamp(now-m_last,.001f,.12f);
    m_last = now;
    SetNextThink(now+.05f);
    if ( m_die )
    {
        if ( now>=m_die ) { Event("removed"); UTIL_Remove(this); return; }
        m_count = max(1,(int)ceilf((m_die-now)*m_brainPoints/1.5f));
        Shape(dt,vec3_origin);
        return;
    }
    if ( m_thaw )
    {
        if ( now<m_thaw ) return;
        m_thaw = 0;
        m_frost = 0;
        Event("thawed");
        m_onUnfrozen.FireOutput(this,this);
    }
    else if ( m_frost>0 && now>=m_lastChill+.5f )
        m_frost = max(0.f,m_frost-dt*.1f);
    if ( (m_pipeMass || m_pipeIn || m_pipeOut) && PipeThink(dt) ) return;
    if ( m_canRegenerate && m_regen && now>=m_regen && m_count <= m_brainPoints )
    {
        m_regen = 0;
        Regenerate(1);
    }
    if ( m_windup || m_airborne || m_collect>now )
    {
        if ( m_windup || m_airborne ) Leap(dt);
        else Flow(dt,GetAbsOrigin(),false);
        Shape(dt,vec3_origin);
        return;
    }
    if ( !m_orderUntil && !m_parent && !m_sieve && m_wallNormal==vec3_origin && now>=m_stun )
    {
        if ( m_count<=m_brainPoints )
        {
            if ( SeekNest(dt) ) return;
        }
        else if ( m_growNests && now>=m_nextNest )
        {
            m_nextNest = now+random->RandomFloat(10,15);
            GrowNest();
        }
    }
    Hunt(dt);
}
