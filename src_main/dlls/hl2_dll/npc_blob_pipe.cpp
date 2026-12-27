#include "cbase.h"
#include "npc_blob.h"
#include "tier0/memdbgon.h"

// The portal itself is a point at the pipe mouth. Geometry belongs to the map.
class CBlobPipe : public CBaseEntity
{
    DECLARE_CLASS(CBlobPipe,CBaseEntity);
    DECLARE_DATADESC();
public:
    bool m_disabled;
    float m_rate;
    EHANDLE m_user;
    COutputEvent m_onEnter, m_onExit;
    void Enable(inputdata_t &) { m_disabled=false; }
    void Disable(inputdata_t &) { m_disabled=true; }
    bool Available() { return !m_disabled && !m_user && !IsMarkedForDeletion(); }
    void Spawn()
    {
        if ( m_rate<=0 ) m_rate=15;
        SetSolid(SOLID_NONE);
        SetMoveType(MOVETYPE_NONE);
    }
    static CBlobPipe *Named(const char *name)
    {
        if ( !name || !*name ) return NULL;
        CBaseEntity *p = gEntList.FindEntityByName(NULL,name,NULL);
        return p && p->ClassMatches("func_pipe_entrance") ? static_cast<CBlobPipe *>(p) : NULL;
    }
    CBlobPipe *Destination() { return m_target==NULL_STRING ? NULL : Named(STRING(m_target)); }
};
LINK_ENTITY_TO_CLASS(func_pipe_entrance,CBlobPipe);
BEGIN_DATADESC(CBlobPipe)
    DEFINE_KEYFIELD(CBlobPipe,m_disabled,FIELD_BOOLEAN,"StartDisabled"),
    DEFINE_KEYFIELD(CBlobPipe,m_rate,FIELD_FLOAT,"flowrate"),
    DEFINE_FIELD(CBlobPipe,m_user,FIELD_EHANDLE),
    DEFINE_INPUTFUNC(CBlobPipe,FIELD_VOID,"Enable",Enable),
    DEFINE_INPUTFUNC(CBlobPipe,FIELD_VOID,"Disable",Disable),
    DEFINE_OUTPUT(CBlobPipe,m_onEnter,"OnBlobEnter"),
    DEFINE_OUTPUT(CBlobPipe,m_onExit,"OnBlobExit"),
END_DATADESC()

// A second render group at the entrance avoids interpolating a single mesh
// across an entire map. The original, named entity is always the outlet.
class CBlobTail : public CNPC_Blob
{
public:
    void Spawn()
    {
        SetModel("models/crossbow_bolt.mdl");
        SetMoveType(MOVETYPE_NONE);
        SetSolid(SOLID_NONE);
        m_takedamage = DAMAGE_NO;
        m_speed.Init();
        m_arm.Init();
        for ( int i=0; i<BLOB_POINTS; ++i ) m_points.GetForModify(i).Init();
    }
};
LINK_ENTITY_TO_CLASS(blob_pipe_tail,CBlobTail);

void CNPC_Blob::InputForceThroughPipe(inputdata_t &data)
{
    if ( m_pipeIn || m_pipeMass || m_die || m_limit<=1 || m_windup || m_airborne ) return;
    char names[256];
    Q_strncpy(names,data.value.String(),sizeof(names));
    char *second = strchr(names,' ');
    if ( !second ) return;
    *second++ = 0;
    while ( *second==' ' ) ++second;
    CBlobPipe *entry = CBlobPipe::Named(names);
    CBlobPipe *outlet = CBlobPipe::Named(second);
    if ( !entry || !outlet || entry==outlet || !entry->Available() || !outlet->Available() ) return;
    m_pipeIn = entry;
    m_pipeOut = outlet;
    m_approachUntil = gpGlobals->curtime+max(3.f,(GetAbsOrigin()-entry->GetAbsOrigin()).Length()/70.f);
    Event("pipe forced");
}

void CNPC_Blob::FindPipe(Vector target)
{
    m_pipeScan = gpGlobals->curtime+.5f;
    // As in EP3, the two walking legs must cost less than 60% of the route.
    float best = .6f*(target-GetAbsOrigin()).Length();
    CBaseEntity *p = NULL;
    while ( (p=gEntList.FindEntityByClassname(p,"func_pipe_entrance")) != NULL )
    {
        CBlobPipe *in = static_cast<CBlobPipe *>(p);
        if ( !in->Available() ) continue;
        CBlobPipe *out = in->Destination();
        if ( !out || out==in || !out->Available() ) continue;
        float cost = (in->GetAbsOrigin()-GetAbsOrigin()).Length()+(out->GetAbsOrigin()-target).Length();
        if ( cost>=best || !ClearPath(in->GetAbsOrigin()) ) continue;
        trace_t tr;
        UTIL_TraceLine(out->GetAbsOrigin(),target,MASK_SOLID_BRUSHONLY,this,COLLISION_GROUP_NONE,&tr);
        if ( tr.startsolid || tr.fraction<1 ) continue;
        m_pipeIn = in;
        m_pipeOut = out;
        m_approachUntil = gpGlobals->curtime+max(3.f,cost/70.f);
        best = cost;
    }
    if ( m_pipeIn ) Event("pipe shortcut");
}

void CNPC_Blob::UpdateOnRemove()
{
    if ( m_tail ) UTIL_Remove(m_tail);
    BaseClass::UpdateOnRemove();
}

void CNPC_Blob::EndPipe(bool success)
{
    CBlobPipe *in = static_cast<CBlobPipe *>(m_pipeIn.Get());
    CBlobPipe *out = static_cast<CBlobPipe *>(m_pipeOut.Get());
    if ( in && in->m_user.Get()==this ) in->m_user = NULL;
    if ( out && out->m_user.Get()==this ) out->m_user = NULL;
    m_pipeIn = m_pipeOut = NULL;
    if ( m_tail ) UTIL_Remove(m_tail);
    m_tail = NULL;
    if ( m_pipeMass )
    {
        UTIL_SetOrigin(this,success ? m_outlet : m_entry);
        m_count = m_pipeMass;
        m_pipeMass = 0;
        SetSolid(SOLID_CUSTOM);
        m_takedamage = DAMAGE_YES;
        m_speed.Init();
        Shape(.2f,vec3_origin);
    }
    m_pipeScan = gpGlobals->curtime+3;
    m_scan = gpGlobals->curtime;
    m_attack = m_nextSpit = gpGlobals->curtime+.5f;
    Event(success ? "pipe complete" : "pipe cancelled");
    if ( success && out ) out->m_onExit.FireOutput(this,out);
}

// Pull the narrowing end back into the opening as its volume decreases.
static void AtMouth(CNPC_Blob *group,CBlobPipe *port,int mass,float dt)
{
    Vector forward;
    AngleVectors(port->GetAbsAngles(),&forward);
    float sink = 14.f*(1.f-float(group->m_count)/mass);
    UTIL_SetOrigin(group,port->GetAbsOrigin()-forward*sink);
    group->Shape(dt,vec3_origin);
}

bool CNPC_Blob::PipeThink(float dt)
{
    float now = gpGlobals->curtime;
    CBlobPipe *in = static_cast<CBlobPipe *>(m_pipeIn.Get());
    CBlobPipe *out = static_cast<CBlobPipe *>(m_pipeOut.Get());
    if ( !in || !out || in->m_disabled || out->m_disabled )
    {
        EndPipe(false);
        return true;
    }
    if ( !m_pipeMass )
    {
        if ( now>m_approachUntil || !in->Available() || !out->Available() )
        {
            EndPipe(false);
            return true;
        }
        m_entry = in->GetAbsOrigin();
        m_outlet = out->GetAbsOrigin();
        Vector delta = m_entry-GetAbsOrigin();
        if ( delta.Length2D()>14 || fabsf(delta.z)>34 )
        {
            Flow(dt,m_entry,now>=m_stun);
            Shape(dt,vec3_origin);
            return true;
        }
        Vector pad(10,10,10);
        trace_t tr;
        UTIL_TraceHull(m_outlet,m_outlet,-pad,pad,MASK_SOLID_BRUSHONLY,this,COLLISION_GROUP_NONE,&tr);
        if ( tr.startsolid || !ClearPath(m_entry) ) { EndPipe(false); return true; }
        CBlobTail *tail = static_cast<CBlobTail *>(CreateEntityByName("blob_pipe_tail"));
        if ( !tail ) { EndPipe(false); return true; }
        UTIL_SetOrigin(tail,m_entry);
        if ( DispatchSpawn(tail)<0 ) { EndPipe(false); return true; }
        tail->SetRenderColor(GetRenderColor().r,GetRenderColor().g,GetRenderColor().b);
        tail->m_count = m_count;
        tail->Shape(.2f,vec3_origin);
        m_tail = tail;
        in->m_user = this;
        out->m_user = this;
        m_pipeStart = now;
        m_pipeDelay = (m_outlet-m_entry).Length()/500.f;
        m_pipeInterval = 1.f/max(1.f,in->m_rate);
        m_outInterval = max(m_pipeInterval,1.f/max(1.f,out->m_rate));
        m_pipeMass = m_count;
        m_count = 0;
        m_arm.Init();
        m_speed.Init();
        m_wallNormal.Init();
        m_cling = 0;
        m_takedamage = DAMAGE_NO;
        SetSolid(SOLID_NONE);
        UTIL_SetOrigin(this,m_outlet);
        Event("pipe enter");
        in->m_onEnter.FireOutput(this,in);
        return true;
    }
    // Equally spaced departures give the same queue as storing each arrival
    // individually. A single FIELD_TIME also survives save/restore mid-flow.
    float elapsed = now-m_pipeStart;
    int sent = clamp(int(elapsed/m_pipeInterval),0,m_pipeMass);
    int arrived = clamp(int((elapsed-m_pipeDelay)/m_outInterval),0,sent);
    if ( m_tail )
    {
        CBlobTail *tail = static_cast<CBlobTail *>(m_tail.Get());
        tail->m_count = m_pipeMass-sent;
        if ( sent<m_pipeMass ) AtMouth(tail,in,m_pipeMass,dt);
        else { UTIL_Remove(tail); m_tail = NULL; Event("pipe drained"); }
    }
    bool first = !m_count && arrived;
    m_count = arrived;
    if ( first ) Event("pipe first arrival");
    if ( arrived==m_pipeMass ) EndPipe(true);
    else if ( arrived ) AtMouth(this,out,m_pipeMass,dt);
    return true;
}
