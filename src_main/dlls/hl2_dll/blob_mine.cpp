#include "cbase.h"
#include "npc_blob.h"
#include "player.h"
#include "physics.h"
#include "physics_saverestore.h"
#include "vphysics/constraints.h"
#include "props.h"
#include "tier0/memdbgon.h"

static ConVar sk_dmg_blob_mine("sk_dmg_blob_mine","20");
static ConVar sk_blob_mine_health("sk_blob_mine_health","5");
static ConVar sk_blob_mine_detonation_time("sk_blob_mine_detonation_time","2");

class CBlobMine : public CNPC_Blob
{
    DECLARE_CLASS(CBlobMine,CNPC_Blob);
    DECLARE_DATADESC();
public:
    CBlobMine() : m_joint(NULL),m_radius(4),m_factor(1) {}
    void Spawn();
    void Tick();
    void Attach(CBaseEntity *other);
    void Detach();
    void Pop(bool burst);
    void AcidTouch(CBaseEntity *other);
    void VPhysicsCollision(int index,gamevcollisionevent_t *event);
    void OnPhysGunPickup(CBasePlayer *user);
    void OnPhysGunDrop(CBasePlayer *user,bool launched);
    void UpdateOnRemove();
    int OnTakeDamage(const CTakeDamageInfo &info);
    IPhysicsConstraint *m_joint;
    float m_radius, m_factor, m_deadline;
    EHANDLE m_holder, m_contact;
    bool m_launched;
    COutputEvent m_onPickup, m_onDrop;
};
LINK_ENTITY_TO_CLASS(blob_mine,CBlobMine);
BEGIN_DATADESC(CBlobMine)
    DEFINE_PHYSPTR(CBlobMine,m_joint),
    DEFINE_KEYFIELD(CBlobMine,m_radius,FIELD_FLOAT,"radius"),
    DEFINE_KEYFIELD(CBlobMine,m_factor,FIELD_FLOAT,"damagefactor"),
    DEFINE_FIELD(CBlobMine,m_deadline,FIELD_TIME),
    DEFINE_FIELD(CBlobMine,m_holder,FIELD_EHANDLE),
    DEFINE_FIELD(CBlobMine,m_contact,FIELD_EHANDLE),
    DEFINE_FIELD(CBlobMine,m_launched,FIELD_BOOLEAN),
    DEFINE_FUNCTION(CBlobMine,Tick),
    DEFINE_FUNCTION(CBlobMine,AcidTouch),
    DEFINE_OUTPUT(CBlobMine,m_onPickup,"OnPhysGunPickup"),
    DEFINE_OUTPUT(CBlobMine,m_onDrop,"OnPhysGunDrop"),
END_DATADESC()

void CBlobMine::Spawn()
{
    Precache();
    SetModel("models/crossbow_bolt.mdl");
    SetSolid(SOLID_BBOX);
    AddSolidFlags(FSOLID_NOT_STANDABLE);
    m_radius = clamp(m_radius,1.f,32.f);
    m_mineRadius = m_radius;
    Vector pad(m_radius,m_radius,m_radius);
    UTIL_SetSize(this,-pad,pad);
    objectparams_t params = g_PhysDefaultObjectParams;
    params.pGameData = this;
    IPhysicsObject *body = physenv->CreateSphereObject(m_radius,0,GetAbsOrigin(),GetAbsAngles(),&params,false);
    if ( !body ) { UTIL_Remove(this); return; }
    VPhysicsSetObject(body);
    SetMoveType(MOVETYPE_VPHYSICS);
    body->SetMass(50);
    body->EnableDrag(false);
    Vector velocity = GetAbsVelocity();
    body->SetVelocity(&velocity,NULL);
    body->Wake();
    m_takedamage = DAMAGE_YES;
    SetHealth(max(1,sk_blob_mine_health.GetInt()));
    m_count = 1;
    m_limit = 1;
    for ( int i=0; i<BLOB_POINTS; ++i ) m_points.GetForModify(i).Init();
    SetRenderColor(170,255,90);
    SetTouch(&CBlobMine::AcidTouch);
    SetThink(&CBlobMine::Tick);
    SetNextThink(gpGlobals->curtime+.04f);
    Event("mine spawn");
}
void CBlobMine::Detach()
{
    m_contact = NULL;
    if ( m_joint ) physenv->DestroyConstraint(m_joint);
    m_joint = NULL;
}
void CBlobMine::UpdateOnRemove()
{
    Detach();
    BaseClass::UpdateOnRemove();
}
void CBlobMine::OnPhysGunPickup(CBasePlayer *user)
{
    Detach();
    m_holder = user;
    m_launched = false;
    m_onPickup.FireOutput(user,this);
    Event("mine held");
}
void CBlobMine::OnPhysGunDrop(CBasePlayer *user,bool launched)
{
    m_holder = NULL;
    m_launched = launched;
    m_onDrop.FireOutput(user,this);
    Event(launched ? "mine launched" : "mine dropped");
}
void CBlobMine::VPhysicsCollision(int index,gamevcollisionevent_t *event)
{
    if ( m_holder || m_joint || m_contact ) return;
    CBaseEntity *other = event->pEntities[!index];
    if ( !other || other==this || other==GetOwnerEntity() ) return;
    if ( !m_launched && !other->MyCombatCharacterPointer() &&
        (event->preVelocity[!index].LengthSqr()>=200*200 ||
         physprops->GetSurfaceData(event->surfaceProps[!index])->gameMaterial=='X') ) return;
    // Touch/damage and constraint changes must run outside the physics callback.
    m_contact = other;
}
void CBlobMine::Attach(CBaseEntity *other)
{
    IPhysicsObject *body = VPhysicsGetObject();
    IPhysicsObject *target = other->VPhysicsGetObject();
    if ( !target ) target = g_PhysWorldObject;
    if ( !body || !target || target==body ) return;
    body->SetVelocity(&vec3_origin,NULL);
    constraint_fixedparams_t fixed;
    fixed.Defaults();
    fixed.InitWithCurrentObjectState(target,body);
    fixed.constraint.forceLimit = ImpulseScale(body->GetMass(),200);
    fixed.constraint.torqueLimit = ImpulseScale(body->GetMass(),800);
    m_joint = physenv->CreateFixedConstraint(target,body,NULL,fixed);
    if ( !m_joint ) return;
    m_joint->SetGameData(this);
    CBreakableProp *prop = dynamic_cast<CBreakableProp *>(other);
    if ( prop && prop->m_explodeDamage>0 )
    {
        variant_t value;
        prop->AcceptInput("Ignite",this,this,value,0);
    }
    if ( !m_deadline ) m_deadline = gpGlobals->curtime+max(.01f,sk_blob_mine_detonation_time.GetFloat());
    EmitSound("Blob.Spit");
    Event("mine armed");
}
void CBlobMine::AcidTouch(CBaseEntity *other)
{
    if ( m_holder || IsMarkedForDeletion() || other==GetOwnerEntity() || !other->MyCombatCharacterPointer() ||
        other->IsSolidFlagSet(FSOLID_VOLUME_CONTENTS|FSOLID_TRIGGER) ) return;
    CBaseEntity *owner = GetOwnerEntity();
    CBaseCombatCharacter *npc = owner ? owner->MyCombatCharacterPointer() : NULL;
    if ( npc && npc->IRelationType(other)!=D_HT && npc->IRelationType(other)!=D_FR ) return;
    other->TakeDamage(CTakeDamageInfo(this,this,max(0.f,sk_dmg_blob_mine.GetFloat()*m_factor),DMG_ACID));
    Event("mine acid");
    Pop(false);
}
int CBlobMine::OnTakeDamage(const CTakeDamageInfo &info)
{
    if ( info.GetDamage()<=0 || IsMarkedForDeletion() ) return 0;
    SetHealth(max(0,GetHealth()-max(1,int(info.GetDamage()))));
    if ( !GetHealth() ) Pop(false);
    return 1;
}
void CBlobMine::Pop(bool burst)
{
    if ( IsMarkedForDeletion() ) return;
    m_takedamage = DAMAGE_NO;
    SetTouch(NULL);
    SetSolid(SOLID_NONE);
    Detach();
    if ( burst ) BlobAcidBurst(this,max(0.f,m_factor));
    EmitSound("Blob.SpitHit");
    UTIL_BloodDrips(GetAbsOrigin(),Vector(0,0,1),BLOOD_COLOR_YELLOW,12);
    Event("mine pop");
    UTIL_Remove(this);
}
void CBlobMine::Tick()
{
    SetNextThink(gpGlobals->curtime+.04f);
    CBaseEntity *other = m_contact;
    m_contact = NULL;
    if ( other && !m_holder && !other->IsMarkedForDeletion() )
    {
        if ( other->MyCombatCharacterPointer() ) AcidTouch(other);
        else if ( m_launched ) Pop(false);
        else if ( !m_joint ) Attach(other);
    }
    if ( IsMarkedForDeletion() || !m_deadline ) return;
    if ( gpGlobals->curtime>=m_deadline ) { Pop(true); return; }
    SetRenderColor(255,195+60*sinf(gpGlobals->curtime*23),95);
}
