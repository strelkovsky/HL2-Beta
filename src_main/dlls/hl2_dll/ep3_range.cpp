#include "cbase.h"
#include "player.h"
#include "baseviewmodel.h"
#include "sprite.h"
#include "basecombatweapon.h"
#include "ai_basenpc.h"
#include "npc_blob.h"
#include "tier0/memdbgon.h"

// The loadout and test commands are scoped to this map entity.
static const char *s_equipment[] =
{
    "weapon_icegun", "weapon_teleport", "weapon_proto1", "weapon_flechettegun",
    "weapon_egon", "weapon_ep3_gauss", "weapon_pipebomblauncher", "weapon_flamethrower", "weapon_weaponizer"
};

class CEP3Range : public CBaseEntity
{
    DECLARE_CLASS(CEP3Range,CBaseEntity);
    DECLARE_DATADESC();
public:
    bool Field() { return NameMatches("ep3_field_kit"); }
    void Precache()
    {
        for ( int i=0; i<ARRAYSIZE(s_equipment); ++i ) UTIL_PrecacheOther(s_equipment[i]);
        UTIL_PrecacheOther("npc_blob");
        UTIL_PrecacheOther("npc_zombie");
        if ( !Field() ) UTIL_PrecacheOther("npc_combine_s");
    }
    void Spawn()
    {
        Precache();
        SetThink(&CEP3Range::Start);
        SetNextThink(gpGlobals->curtime+0.25f);
    }
    void Start()
    {
        CBasePlayer *p = UTIL_PlayerByIndex(1);
        if ( !p || !p->IsAlive() )
        {
            SetNextThink(gpGlobals->curtime+0.2f);
            return;
        }
        if ( Field() )
        {
            Equip(p,true);
            SetThink(NULL);
            return;
        }
        // Four scan points on the two supply benches. Their positions match make_ep3_range.py.
        Source("ep3_src_fire", -608, 250,255,60,8);
        Source("ep3_src_fuel", -752, 250,255,200,40);
        Source("ep3_src_power",-608,-250,185,76,255);
        Source("ep3_src_water",-752,-250,30,185,255);
        Equip(p,true);
        Targets();
        SetThink(NULL);
    }
    void Source(const char *name,int x,int y,int r,int g,int b)
    {
        CSprite *s = CSprite::SpriteCreate("sprites/glow01.vmt",Vector(x,y,62),false);
        if ( !s ) return;
        s->SetName(AllocPooledString(name));
        s->SetTransparency(kRenderTransAdd,r,g,b,255,kRenderFxNone);
        s->SetScale(1.0f);
    }
    void Equip(CBasePlayer *p,bool initial)
    {
        if ( !p || !p->IsAlive() ) return;
        p->EquipSuit();
        p->SetHealth(100);
        p->SetArmorValue(100);
        for ( int i=0; i<ARRAYSIZE(s_equipment); ++i )
        {
            if ( !p->Weapon_OwnsThisType(s_equipment[i]) ) p->GiveNamedItem(s_equipment[i]);
            Msg("Range %s %s\n",s_equipment[i],p->Weapon_OwnsThisType(s_equipment[i]) ? "ready" : "missing");
        }
        p->GiveAmmo(100,"Extinguisher");
        p->GiveAmmo(150,"GaussEnergy");
        p->GiveAmmo(3,"AR2_Grenade");
        p->GiveAmmo(3,"ammo_proto1");
        if ( initial )
        {
            CBaseCombatWeapon *w = p->Weapon_OwnsThisType("weapon_icegun");
            if ( w ) p->Weapon_Switch(w);
        }
    }
    void Targets()
    {
        if ( Field() )
        {
            // Reserve F8 for an optional live target. Never alter the original NPCs.
            CBasePlayer *p = UTIL_PlayerByIndex(1);
            if ( !p || !p->IsAlive() || (m_targets[0] && m_targets[0]->IsAlive()) ) return;
            Vector start = p->Weapon_ShootPosition();
            Vector dir;
            p->EyeVectors(&dir);
            trace_t tr;
            UTIL_TraceLine(start,start+dir*900,MASK_NPCSOLID,p,COLLISION_GROUP_NONE,&tr);
            if ( tr.fraction >= 1 || tr.plane.normal.z < .7f || (tr.endpos-start).Length() < 96 )
            {
                ClientPrint(p,HUD_PRINTCENTER,"Aim at clear ground a few steps away");
                return;
            }
            Vector pos = tr.endpos+Vector(0,0,2);
            UTIL_TraceHull(pos,pos,Vector(-18,-18,0),Vector(18,18,76),MASK_NPCSOLID,NULL,COLLISION_GROUP_NONE,&tr);
            if ( tr.startsolid ) return;
            CBaseEntity *npc = CreateEntityByName("npc_zombie");
            if ( !npc ) return;
            UTIL_SetOrigin(npc,pos);
            npc->SetAbsAngles(QAngle(0,p->EyeAngles().y+180,0));
            if ( DispatchSpawn(npc) < 0 ) return;
            npc->Activate();
            m_targets[0] = npc;
            Msg("Range field target ready\n");
            return;
        }
        for ( int i=0; i<ARRAYSIZE(m_targets); ++i )
        {
            if ( m_targets[i] && m_targets[i]->IsAlive() ) continue;
            const Vector spawn[] = { Vector(104,535,8),Vector(675,526,8),Vector(580,-340,8) };
            trace_t tr;
            UTIL_TraceHull(spawn[i],spawn[i],Vector(-18,-18,0),Vector(18,18,76),MASK_NPCSOLID,NULL,COLLISION_GROUP_NONE,&tr);
            if ( tr.startsolid ) continue;
            CBaseEntity *npc = CreateEntityByName("npc_combine_s");
            if ( !npc ) continue;
            npc->AddSpawnFlags(SF_NPC_WAIT_FOR_SCRIPT);
            UTIL_SetOrigin(npc,spawn[i]);
            npc->SetAbsAngles(QAngle(0,180,0));
            if ( DispatchSpawn(npc) < 0 ) continue;
            npc->Activate();
            m_targets[i] = npc;
            Msg("Range target %d ready\n",i+1);
        }
    }
    EHANDLE m_targets[3];
};

LINK_ENTITY_TO_CLASS(ep3_range,CEP3Range);
BEGIN_DATADESC(CEP3Range)
    DEFINE_AUTO_ARRAY(CEP3Range,m_targets,FIELD_EHANDLE),
    DEFINE_FUNCTION(CEP3Range,Start),
END_DATADESC()

static CEP3Range *GetRange()
{
    if ( !gpGlobals || !gpGlobals->mapname ) return NULL;
    return static_cast<CEP3Range *>(gEntList.FindEntityByClassname(NULL,"ep3_range"));
}
static void RefillRange()
{
    CEP3Range *range = GetRange();
    if ( range ) range->Equip(UTIL_PlayerByIndex(1),false);
}
static void ResetTargets()
{
    CEP3Range *range = GetRange();
    if ( range ) range->Targets();
}
static ConCommand refillRange("ep3_refill",RefillRange,"Resupply the EP3 range player.");
static ConCommand resetTargets("ep3_targets",ResetTargets,"Replace destroyed EP3 range targets.");

static void RangeStatus()
{
    if ( !GetRange() ) return;
    CBasePlayer *p = UTIL_PlayerByIndex(1);
    CBaseCombatWeapon *w = p ? p->GetActiveWeapon() : NULL;
    Msg("Range active %s\n",w ? w->GetClassname() : "none");
    CBaseViewModel *view = p ? p->GetViewModel() : NULL;
    if ( w && view && view->GetModelName() != NULL_STRING )
        Msg("Range model %s sequence %d\n",STRING(view->GetModelName()),view->GetSequence());
}
static ConCommand rangeStatus("ep3_status",RangeStatus,"Show the selected EP3 range weapon.");

enum BlobEncounter { StandardBlob, TinyBlob, NestBlob, MineBlob, BrainBlob };
static void PlaceBlob(bool atCrosshair,const char *type="0",BlobEncounter encounter=StandardBlob,CBaseEntity *port=NULL)
{
    CEP3Range *range = GetRange();
    CBasePlayer *p = UTIL_PlayerByIndex(1);
    if ( !range || !p || !p->IsAlive() ) return;
    atCrosshair = atCrosshair || range->Field();
    Vector pos(155,0,-122);
    trace_t tr;
    if ( port ) pos = port->GetAbsOrigin()+Vector(0,125,-25);
    else if ( atCrosshair )
    {
        Vector dir, start = p->Weapon_ShootPosition();
        p->EyeVectors(&dir);
        UTIL_TraceLine(start,start+dir*900,MASK_NPCSOLID,p,COLLISION_GROUP_NONE,&tr);
        if ( tr.fraction >= 1 || tr.plane.normal.z < .7f || (tr.endpos-start).Length() < 96 )
        {
            ClientPrint(p,HUD_PRINTCENTER,"Aim at clear ground a few steps away");
            return;
        }
        pos = tr.endpos+Vector(0,0,20);
    }
    // Reset only the test subjects, never a map-authored NPC.
    CBaseEntity *old = NULL;
    while ( (old=gEntList.FindEntityByName(old,"ep3_blob_test",NULL)) != NULL )
    {
        old->SetSolid(SOLID_NONE);
        UTIL_Remove(old);
    }
    UTIL_TraceHull(pos,pos,Vector(-18,-18,-17),Vector(18,18,24),MASK_NPCSOLID,NULL,COLLISION_GROUP_NONE,&tr);
    if ( tr.startsolid ) return;
    CBaseEntity *blob = CreateEntityByName(encounter==MineBlob ? "blob_mine" : encounter==TinyBlob ? "npc_blob_tiny" : "npc_blob");
    if ( !blob ) return;
    UTIL_SetOrigin(blob,pos);
    blob->KeyValue("blobType",type);
    if ( encounter==BrainBlob )
    {
        blob->KeyValue("startAsBrain","1");
        blob->KeyValue("brainParticleCount","6");
    }
    if ( DispatchSpawn(blob)<0 ) return;
    blob->Activate();
    blob->SetName(AllocPooledString("ep3_blob_test"));
    Msg("Range Blob ready\n");
    if ( port )
    {
        variant_t pair;
        pair.SetString(AllocPooledString("ep3_pipe_in ep3_pipe_out"));
        blob->AcceptInput("ForceThroughPipe",p,port,pair,0);
        return;
    }
    if ( encounter==NestBlob )
    {
        CNPC_Blob *patient = static_cast<CNPC_Blob *>(blob);
        if ( !patient->GrowNest() )
        {
            ClientPrint(p,HUD_PRINTCENTER,"Aim at a wider patch of level ground");
            UTIL_Remove(patient);
            return;
        }
        patient->TakeDamage(CTakeDamageInfo(p,p,patient->m_armorMax,DMG_GENERIC));
    }
    if ( atCrosshair ) return;
    Vector target(-52,0,-141);
    UTIL_TraceHull(target,target,Vector(-18,-18,0),Vector(18,18,76),MASK_NPCSOLID,NULL,COLLISION_GROUP_NONE,&tr);
    if ( tr.startsolid ) return;
    CBaseEntity *npc = CreateEntityByName("npc_zombie");
    if ( !npc ) return;
    npc->SetName(AllocPooledString("ep3_blob_test"));
    npc->AddSpawnFlags(SF_NPC_WAIT_FOR_SCRIPT);
    UTIL_SetOrigin(npc,target);
    if ( DispatchSpawn(npc)>=0 ) npc->Activate();
}

static void SpawnBlob() { PlaceBlob(false); }
static void SpawnBlobHere() { PlaceBlob(true); }
static void SpawnPipeBlob()
{
    CEP3Range *range = GetRange();
    if ( !range || range->Field() ) return;
    CBaseEntity *port = gEntList.FindEntityByName(NULL,"ep3_pipe_in",NULL);
    if ( port ) PlaceBlob(false,"0",StandardBlob,port);
}
static void SpawnBrain() { PlaceBlob(true,"0",BrainBlob); }
static ConCommand blobBrain("ep3_blob_brain",SpawnBrain,"Place the exposed core of a Blob without its shell.");
static void SpawnMine() { PlaceBlob(true,"0",MineBlob); }
static ConCommand blobMine("ep3_blob_mine",SpawnMine,"Drop a sticky acid mine on the ground under the crosshair.");
static void SpawnRegenerator() { PlaceBlob(true,"0",NestBlob); }
static ConCommand blobNest("ep3_blob_regenerator",SpawnRegenerator,"Grow a nest and expose the test Blob brain.");
static ConCommand blobPipe("ep3_blob_pipe",SpawnPipeBlob,"Send a Blob through the pipe by the range wall.");
static void SpawnSpawner() { PlaceBlob(true,"3"); }
static void SpawnTiny() { PlaceBlob(true,"0",TinyBlob); }
static ConCommand blobSpawner("ep3_blob_spawner",SpawnSpawner,"Place a Blob that shakes off hopping offspring.");
static ConCommand blobTiny("ep3_blob_tiny",SpawnTiny,"Place one hopping Blob.");
static void SpawnLeaper() { PlaceBlob(true,"1"); }
static void SpawnSpitter() { PlaceBlob(true,"2"); }
static ConCommand blobLeaper("ep3_blob_leaper",SpawnLeaper,"Place a jumping Blob on the ground.");
static ConCommand blobSpitter("ep3_blob_spitter",SpawnSpitter,"Place a ranged Blob on the ground.");
static ConCommand blobHere("ep3_blob_here",SpawnBlobHere,"Place a Blob on open ground under the crosshair.");

static void OrderBlob()
{
    if ( !GetRange() ) return;
    CBasePlayer *player = UTIL_PlayerByIndex(1);
    if ( !player || !player->IsAlive() ) return;
    Vector start = player->Weapon_ShootPosition(), dir;
    player->EyeVectors(&dir);
    trace_t tr;
    UTIL_TraceLine(start,start+dir*1800,MASK_SHOT,player,COLLISION_GROUP_NONE,&tr);
    CBaseEntity *victim = tr.m_pEnt && tr.m_pEnt->MyNPCPointer() ? tr.m_pEnt : NULL;
    if ( tr.fraction<1 && !tr.startsolid && (victim || tr.plane.normal.z>=.7f) )
    {
        CBaseEntity *p = NULL;
        while ( (p=gEntList.FindEntityByName(p,"ep3_blob_test",NULL))!=NULL )
        {
            if ( !p->ClassMatches("npc_blob") || p->IsMarkedForDeletion() ) continue;
            CNPC_Blob *blob = static_cast<CNPC_Blob *>(p);
            if ( blob->Order(tr.endpos+Vector(0,0,18),victim) ) return;
        }
    }
    ClientPrint(player,HUD_PRINTCENTER,"Aim at ground or a living NPC");
}
static ConCommand blobOrder("ep3_blob_order",OrderBlob,"Send a test Blob to the crosshair or order one tentacle strike on an NPC.");

static void SplitBlob()
{
    if ( !GetRange() ) return;
    CBaseEntity *p = NULL;
    while ( (p=gEntList.FindEntityByName(p,"ep3_blob_test",NULL)) != NULL )
    {
        if ( p->ClassMatches("npc_blob_tiny") && !p->GetOwnerEntity() )
        {
            variant_t delay;
            delay.SetFloat(.1f);
            p->AcceptInput("SplitOnce",NULL,NULL,delay,0);
            break;
        }
        if ( !p->ClassMatches("npc_blob") ) continue;
        variant_t value;
        value.SetString(AllocPooledString("ep3_blob_test"));
        p->AcceptInput("TestSplit",NULL,NULL,value,0);
        break;
    }
}
static ConCommand spawnBlob("ep3_blob",SpawnBlob,"Start the grate encounter or place a blob on the ground.");
static ConCommand splitBlob("ep3_blob_split",SplitBlob,"Split the test blob.");
