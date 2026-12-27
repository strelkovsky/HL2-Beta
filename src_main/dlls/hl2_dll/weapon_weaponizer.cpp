#include "cbase.h"
#include "basehlcombatweapon.h"
#include "player.h"
#include "baseviewmodel.h"
#include "in_buttons.h"
#include "ammodef.h"
#include "beam_shared.h"
#include "physics.h"
#include "decals.h"
#include "vstdlib/random.h"
#include "ep3_stream.h"
#include "tier0/memdbgon.h"

static ConVar wzDebug("weaponizer_debug","0");
enum WZMaterial { WZ_NONE, WZ_FIRE, WZ_POWER, WZ_CONCRETE, WZ_METAL, WZ_FUEL, WZ_WATER };
struct WZSupply { const char *label; int capacity, amount; };
static const WZSupply supply[] = {
    {"-",0,0},{"Fire",40,5},{"Electricity",40,10},{"Concrete",30,8},
    {"Metal",30,8},{"Fuel",300,60},{"Water",300,60}
};

class CWeaponWeaponizer : public CBaseHLCombatWeapon
{
    DECLARE_CLASS(CWeaponWeaponizer,CBaseHLCombatWeapon);
    DECLARE_SERVERCLASS();
    DECLARE_DATADESC();
public:
    void Precache()
    {
        BaseClass::Precache();
        PrecacheEP3Streams(this);
        PrecacheModel("sprites/physbeam.vmt");
        PrecacheScriptSound("Weapon_AR2.Single");
        PrecacheScriptSound("Weapon_PhysCannon.Pickup");
    }
    bool HasAmmo() { return true; }
    bool HasAnyAmmo() { return true; }
    void ItemPostFrame();
    void Scan(CBasePlayer *p);
    void Fire(CBasePlayer *p, bool secondary);
    void Ray(const Vector &start,const Vector &end,bool electric);
    int Material(const trace_t &tr);
    int m_solid, m_liquid, m_units, m_drops;
    float m_nextScan;
};
LINK_ENTITY_TO_CLASS(weapon_weaponizer,CWeaponWeaponizer);
PRECACHE_WEAPON_REGISTER(weapon_weaponizer);
IMPLEMENT_SERVERCLASS_ST(CWeaponWeaponizer,DT_WeaponWeaponizer)
END_SEND_TABLE()
BEGIN_DATADESC(CWeaponWeaponizer)
    DEFINE_FIELD(CWeaponWeaponizer,m_solid,FIELD_INTEGER),
    DEFINE_FIELD(CWeaponWeaponizer,m_liquid,FIELD_INTEGER),
    DEFINE_FIELD(CWeaponWeaponizer,m_units,FIELD_INTEGER),
    DEFINE_FIELD(CWeaponWeaponizer,m_drops,FIELD_INTEGER),
    DEFINE_FIELD(CWeaponWeaponizer,m_nextScan,FIELD_TIME),
END_DATADESC()

void CWeaponWeaponizer::Ray(const Vector &start,const Vector &end,bool electric)
{
    CBeam *beam = CBeam::BeamCreate("sprites/physbeam.vmt",electric ? 5 : 2);
    if ( !beam ) return;
    CBasePlayer *p = ToBasePlayer(GetOwner());
    if ( p && p->GetViewModel() )
    {
        beam->PointEntInit(end,p->GetViewModel());
        beam->SetEndAttachment(1);
    }
    else beam->PointsInit(start,end);
    beam->SetColor(electric ? 164 : 70,electric ? 95 : 252,255);
    beam->SetNoise(electric ? 12 : 1);
    beam->SetBrightness(240);
    beam->LiveForTime(0.14f);
}

int CWeaponWeaponizer::Material(const trace_t &tr)
{
    if ( tr.fraction == 1 || tr.startsolid || (tr.surface.flags&SURF_SKY) ) return WZ_NONE;
    if ( tr.contents & MASK_WATER ) return WZ_WATER;
    CBaseEntity *e = NULL;
    while ( (e = gEntList.FindEntityInSphere(e,tr.endpos,42)) != NULL )
    {
        if ( e->NameMatches("ep3_src_fire") || e->ClassMatches("env_fire") ) return WZ_FIRE;
        if ( e->NameMatches("ep3_src_power") || e->ClassMatches("func_electricity") ) return WZ_POWER;
        if ( e->NameMatches("ep3_src_fuel") || e->NameMatches("ep3_liquid_fuel") ) return WZ_FUEL;
        if ( e->NameMatches("ep3_src_water") ) return WZ_WATER;
    }
    if ( tr.m_pEnt && tr.m_pEnt->ClassMatches("prop_physics") &&
        Q_stristr(STRING(tr.m_pEnt->GetModelName()),"explosive") ) return WZ_FUEL;
    surfacedata_t *surface = physprops->GetSurfaceData(tr.surface.surfaceProps);
    if ( surface )
    {
        switch (surface->gameMaterial)
        {
        case CHAR_TEX_CONCRETE: return WZ_CONCRETE;
        case CHAR_TEX_METAL:
        case CHAR_TEX_GRATE:
        case CHAR_TEX_VENT: return WZ_METAL;
        }
    }
    return WZ_NONE;
}

void CWeaponWeaponizer::Scan(CBasePlayer *p)
{
    trace_t tr;
    Vector start = p->Weapon_ShootPosition();
    UTIL_TraceLine(start,start+512*p->GetAutoaimVector(0),MASK_SHOT|MASK_WATER|CONTENTS_GRATE,p,COLLISION_GROUP_NONE,&tr);
    int type = Material(tr);
    m_nextScan = gpGlobals->curtime+0.5f;
    if ( !type )
    {
        WeaponSound(EMPTY);
        if ( wzDebug.GetBool() ) Msg("Weaponizer empty scan %.1f %.1f %.1f\n",tr.endpos.x,tr.endpos.y,tr.endpos.z);
        return;
    }
    int &slot = type >= WZ_FUEL ? m_liquid : m_solid;
    int &amount = type >= WZ_FUEL ? m_drops : m_units;
    if ( slot != type ) amount = 0;
    slot = type;
    amount = clamp(amount+supply[type].amount,0,supply[type].capacity);
    Ray(start+Vector(0,0,-8),tr.endpos,false);
    EmitSound("Weapon_PhysCannon.Pickup");
    SendWeaponAnim(ACT_VM_FIDGET);
    if ( wzDebug.GetBool() ) Msg("Weaponizer scan %s %d\n",supply[type].label,amount);
}

void CWeaponWeaponizer::Fire(CBasePlayer *p,bool secondary)
{
    const int type = secondary ? m_liquid : m_solid;
    int &amount = secondary ? m_drops : m_units;
    int cost = type == WZ_POWER ? 2 : 1;
    float next = secondary ? (float)m_flNextSecondaryAttack : (float)m_flNextPrimaryAttack;
    if ( gpGlobals->curtime < next ) return;
    if ( !type || amount < cost )
    {
        WeaponSound(EMPTY);
        m_flNextSecondaryAttack = m_flNextPrimaryAttack = gpGlobals->curtime+0.4f;
        return;
    }
    Vector start = p->Weapon_ShootPosition(), dir = p->GetAutoaimVector(0);
    float interval = 0.1f;
    switch ( type )
    {
    case WZ_FIRE: FireEP3Stream(p,this,STREAM_FIRE); break;
    case WZ_FUEL:
    case WZ_WATER:
        interval = 0.01f;
        FireEP3Stream(p,this,type == WZ_FUEL ? STREAM_FUEL : STREAM_WATER);
        break;
    case WZ_POWER:
        {
            trace_t tr;
            UTIL_TraceLine(start,start+512*dir,MASK_SHOT,p,COLLISION_GROUP_NONE,&tr);
            Ray(start+Vector(0,0,-8),tr.endpos,true);
            if ( tr.m_pEnt && tr.m_pEnt->m_takedamage != DAMAGE_NO )
            {
                CTakeDamageInfo shock(this,p,25,DMG_SHOCK);
                shock.SetDamagePosition(tr.endpos);
                tr.m_pEnt->TakeDamage(shock);
            }
            EmitSound("Weapon_AR2.Single");
            interval = 0.5f;
        }
        break;
    case WZ_CONCRETE:
    case WZ_METAL:
        p->FireBullets(random->RandomInt(8,12),start,dir,VECTOR_CONE_10DEGREES,
            2048,GetAmmoDef()->Index("Buckshot"),2,entindex(),0,6,p);
        WeaponSound(SINGLE);
        p->ViewPunch(QAngle(-0.5f,random->RandomFloat(-0.6f,0.6f),0));
        interval = 0.45f;
        break;
    }
    // A continuous stream spans several server pulses per animation.
    Activity shot = secondary ? ACT_VM_SECONDARYATTACK : ACT_VM_PRIMARYATTACK;
    if ( interval >= 0.4f || GetActivity() != shot || HasWeaponIdleTimeElapsed() )
        SendWeaponAnim(shot);
    amount -= cost;
    if ( secondary ) m_flNextSecondaryAttack = gpGlobals->curtime+interval;
    else m_flNextPrimaryAttack = gpGlobals->curtime+interval;
    if ( wzDebug.GetBool() ) Msg("Weaponizer fire %s %d\n",supply[type].label,amount);
}

void CWeaponWeaponizer::ItemPostFrame()
{
    CBasePlayer *p = ToBasePlayer(GetOwner());
    if ( !p ) return;
    int buttons = p->m_nButtons;
    // R is an additional scan key for pre-EP3 keyboard layouts without +alt1.
    if ( buttons & (IN_ALT1|IN_RELOAD) )
    {
        if ( gpGlobals->curtime >= m_nextScan ) Scan(p);
    }
    else if ( buttons & IN_ATTACK2 ) Fire(p,true);
    else if ( buttons & IN_ATTACK ) Fire(p,false);
    else WeaponIdle();
    if ( buttons & (IN_ATTACK|IN_ATTACK2|IN_ALT1|IN_RELOAD) )
    {
        char status[96];
        Q_snprintf(status,sizeof(status),"%s %d    /    %s %d",supply[m_solid].label,m_units,supply[m_liquid].label,m_drops);
        ClientPrint(p,HUD_PRINTCENTER,status);
    }
}
