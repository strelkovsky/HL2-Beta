#pragma once
#include "blob_shared.h"

enum { BLOB_TYPE_GENERIC, BLOB_TYPE_LEAPER, BLOB_TYPE_SPITTER, BLOB_TYPE_SPAWNER };

class CNPC_Blob : public CBaseEntity
{
    DECLARE_CLASS(CNPC_Blob,CBaseEntity);
    DECLARE_SERVERCLASS();
    DECLARE_DATADESC();
public:
    CNPC_Blob() : m_brainPoints(BLOB_BRAIN), m_canMerge(true) {}
    void Precache();
    int m_brainPoints;
    bool m_startBrain, m_canMerge, m_canRegenerate, m_canLeap, m_canTentacle;
    COutputEvent m_onSplit, m_onExposed, m_onHidden, m_onThreeQuarters;
    void InputEnableAutoRegeneration(inputdata_t &data);
    void InputEnableTentacle(inputdata_t &data);
    void InputEnableLeap(inputdata_t &data);
    void CheckArmor(int previousHP);
    bool GrowNest();
    bool SeekNest(float dt);
    void InputEnableSpawnRegenerators(inputdata_t &data) { if ( m_blobType==BLOB_TYPE_GENERIC ) m_growNests = data.value.Bool(); }
    bool m_growNests;
    float m_nextNest;
    bool Chill(float amount);
    CNetworkVar(float,m_frost);
    CNetworkVar(float,m_mineRadius);
    float m_thaw, m_lastChill;
    COutputEvent m_onFrozen, m_onUnfrozen;
    void Shake();
    void InputForceThroughPipe(inputdata_t &data);
    void FindPipe(Vector target);
    bool PipeThink(float dt);
    void EndPipe(bool success);
    void UpdateOnRemove();
    EHANDLE m_pipeIn, m_pipeOut, m_tail;
    int m_pipeMass;
    float m_pipeStart, m_pipeDelay, m_pipeInterval, m_outInterval, m_pipeScan, m_approachUntil;
    Vector m_entry, m_outlet;
    void InputEnableShake(inputdata_t &data) { if ( m_blobType==BLOB_TYPE_GENERIC ) m_canShake = data.value.Bool(); }
    int m_shakeCount;
    float m_shakeAt;
    bool m_fast, m_canShake;
    COutputEvent m_onShaken;
    void Spit(Vector start,Vector target);
    void InputEnableSpit(inputdata_t &data) { if ( m_blobType==BLOB_TYPE_GENERIC ) m_canSpit = data.value.Bool(); }
    bool m_canSpit;
    float m_nextSpit;
    void Spawn();
    void Simulate();
    void Flow(float dt, Vector goal, bool moving);
    bool StartCrawl(const trace_t &wall,Vector goal);
    void Crawl(float dt);
    Vector m_wallNormal, m_ledge, m_seenPos;
    float m_seenUntil;
    void Shape(float dt, Vector reach);
    void Hunt(float dt);
    void InputMoveToPosition(inputdata_t &data);
    void InputTentacleAttackEntity(inputdata_t &data);
    bool Order(Vector point,CBaseEntity *victim);
    bool FollowOrder(float dt);
    bool Strike(CBaseEntity *target,Vector goal,Vector &arm);
    Vector m_orderPoint;
    EHANDLE m_orderTarget;
    float m_orderUntil;
    bool m_orderAttack;
    void Leap(float dt);
    void EndLeap();
    int m_blobType;
    float m_windup, m_airborne, m_cooldown, m_collect;
    Vector m_jumpTarget;
    void Event(const char *event);
    bool ClearPath(Vector end);
    int OnTakeDamage(const CTakeDamageInfo &info);
    void Split(const char *name);
    void InputTestSplit(inputdata_t &data) { Split(data.value.String()); }
    void InputRegenerate(inputdata_t &data) { Regenerate(data.value.Float()); }
    void Regenerate(float fraction);
    bool TestCollision(const Ray_t &ray,unsigned int mask,trace_t &tr)
    {
        return TraceBlob(ray,mask,tr,GetAbsOrigin(),m_points.Base(),m_count);
    }

    CNetworkArray(Vector,m_points,BLOB_POINTS);
    CNetworkVar(int,m_count);
    int m_limit, m_armorMax, m_brainMax;
    EHANDLE m_prey, m_parent;
    Vector m_speed, m_arm;
    float m_last, m_scan, m_attack, m_cling, m_regen, m_merge, m_die, m_stun;
    bool m_sieve;
};

void BlobAcidBurst(CBaseEntity *mine, float factor);
