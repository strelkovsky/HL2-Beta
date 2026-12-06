// Client-side ground IK for native studio models.
#ifndef MDL44_IK_CLIENT_H
#define MDL44_IK_CLIENT_H
#include "c_ai_basenpc.h"
#include "imdl44modelinfo.h"
#include "../engine/mdl44_ik_ground.h"
#include "../engine/mdl44_ik_contact.h"
extern ConVar r_mdl44_ik_recovery;
extern ConVar r_mdl44_ik_recovery_debug;

struct Mdl44IKContactDecay
{
    Vector deltaPosition; Quaternion deltaRotation; float influence;
    Mdl44IKContactDecay() { Reset(); }
    void Reset() { deltaPosition.Init(); deltaRotation.Init(0,0,0,1); influence=0; }
};
struct Mdl44IKClientState
{
    Mdl44IK::ContactLatch contacts[16];
    Mdl44IK::ContactRelease release[16];
    Mdl44IKContactDecay decay[16];
    int chains[16][3];
    int64_t owners[16];
    Mdl44IKClientState() { for (int i=0;i<16;++i) { owners[i]=-2; for (int j=0;j<3;++j) chains[i][j]=-1; } }
    void SetChain(int slot,const int bones[3])
    {
        if (chains[slot][0]!=bones[0] || chains[slot][1]!=bones[1] || chains[slot][2]!=bones[2])
        {
            contacts[slot].Reset(); release[slot].Reset(); decay[slot].Reset(); owners[slot]=-2;
            for (int i=0;i<3;++i) chains[slot][i]=bones[i];
        }
    }
};

class CMdl44IKTraceFilter : public CTraceFilterSimple
{
public:
    CMdl44IKTraceFilter(const IHandleEntity *entity,int group) : CTraceFilterSimple(entity,group) {}
    virtual bool ShouldHitEntity(IHandleEntity *handle,int contents)
    {
        if (!CTraceFilterSimple::ShouldHitEntity(handle,contents)) return false;
        C_BaseEntity *entity=EntityFromEntityHandle(handle);
        return !entity || (!entity->IsPlayer() && !dynamic_cast<C_AI_BaseNPC *>(entity));
    }
};

inline bool Mdl44ApplyGroundIK(C_BaseAnimating *entity,IMdl44ModelInfo *info,Mdl44IKClientState &state,
                               const Studio44GroundIKTarget *targets,int targetCount,matrix3x4_t *bones,int boneCount)
{
    if (!entity || !info || !targets || !bones || targetCount<0 || boneCount<=0 || boneCount>MAXSTUDIOBONES) return false;
    matrix3x4_t transform; AngleMatrix(entity->GetRenderAngles(),entity->GetRenderOrigin(),transform);
    Mdl44Binding::Matrix root; std::memcpy(root.m,&transform[0][0],sizeof(root.m));
    bool changed=false;
    for (int i=0;i<targetCount;++i)
    {
        const Studio44GroundIKTarget &input=targets[i];
        if (input.slot<0 || input.slot>=16 || input.bones[0]<0 || input.bones[1]<0 || input.bones[2]<0 ||
            input.bones[0]>=boneCount || input.bones[1]>=boneCount || input.bones[2]>=boneCount || input.weight<=0) continue;
        state.SetChain(input.slot,input.bones);
        Mdl44IK::Target target={}; target.type=Mdl44IK::Ground; target.height=input.height; target.radius=input.radius; target.floor=input.floor;
        std::memcpy(target.error.position,input.errorPosition,sizeof(input.errorPosition));
        std::memcpy(target.error.rotation,input.errorRotation,sizeof(input.errorRotation));
        Mdl44Binding::Matrix foot; std::memcpy(foot.m,&bones[input.bones[2]][0][0],sizeof(foot.m));
        Mdl44IK::GroundProbe probe;
        // Measure the foot offset in render space, then anchor the trace at
        // the entity's absolute origin, as in SE2007 CalculateIKLocks.
        const Vector absOrigin=entity->GetAbsOrigin();
        const Mdl44IK::Point groundOrigin={absOrigin.x,absOrigin.y,absOrigin.z};
        if (!Mdl44IK::BuildGroundProbe(root,foot,target,probe,&groundOrigin)) { state.contacts[input.slot].Reset(); continue; }
        const Vector start(probe.start.x,probe.start.y,probe.start.z),end(probe.end.x,probe.end.y,probe.end.z);
        CMdl44IKTraceFilter filter(entity,entity->GetCollisionGroup()); trace_t trace;
        if (r_mdl44_ik_recovery_debug.GetInt()>1)
        {
            static float nextProbeReport=0;
            if (gpGlobals->curtime>=nextProbeReport)
            {
                Msg("MDL 44 IK probe: entity %d slot %d start %.1f %.1f %.1f end %.1f %.1f %.1f radius %.1f\n",
                    entity->entindex(),input.slot,start.x,start.y,start.z,end.x,end.y,end.z,probe.radius);
                nextProbeReport=gpGlobals->curtime+1.0f;
            }
        }
        // SetupBones can run while client spatial lists are suppressed during view setup.
        SpatialPartitionListMask_t suppressed = partition->GetSuppressedLists();
        partition->SuppressLists(PARTITION_ALL_CLIENT_EDICTS, false);
        UTIL_TraceHull(start,end,Vector(-probe.radius,-probe.radius,0),Vector(probe.radius,probe.radius,probe.radius*2),
                       entity->PhysicsSolidMaskForEntity(),&filter,&trace);
        bool recoveredTrace=false;
        if (trace.startsolid)
        {
            const Vector initialStart=start;
            C_BaseEntity *initialHit=r_mdl44_ik_recovery_debug.GetInt()>1 ? trace.m_pEnt : NULL;
            // Match SE2007: back out towards the chain's closest reachable
            // point, then trace down with a thin hull and MASK_SOLID.
            const Mdl44IK::Point hip={bones[input.bones[0]][0][3],bones[input.bones[0]][1][3],bones[input.bones[0]][2][3]};
            const Mdl44IK::Point knee={bones[input.bones[1]][0][3],bones[input.bones[1]][1][3],bones[input.bones[1]][2][3]};
            const Mdl44IK::Point ankle={bones[input.bones[2]][0][3],bones[input.bones[2]][1][3],bones[input.bones[2]][2][3]};
            Mdl44IK::Point recovery={};
            int retryStage=0; bool retryBackSolid=true; float retryBackFraction=-1;
            if (r_mdl44_ik_recovery.GetBool() && Mdl44IK::GroundRecoveryStart(probe,hip,knee,ankle,recovery))
            {
                const Vector back(recovery.x,recovery.y,recovery.z), ground(probe.ground.x,probe.ground.y,probe.ground.z);
                const Vector mins(-probe.radius,-probe.radius,0), maxs(probe.radius,probe.radius,1);
                UTIL_TraceHull(back,ground,mins,maxs,MASK_SOLID,&filter,&trace);
                retryStage=1; retryBackSolid=trace.startsolid; retryBackFraction=trace.fraction;
                if (!trace.startsolid)
                {
                    const Vector retryStart=trace.endpos;
                    const Vector down=retryStart-Vector(probe.up.x,probe.up.y,probe.up.z)*probe.height;
                    UTIL_TraceHull(retryStart,down,mins,maxs,MASK_SOLID,&filter,&trace);
                    retryStage=2;
                }
            }
            recoveredTrace=!trace.startsolid && trace.fraction<1.0f;
            if (r_mdl44_ik_recovery_debug.GetBool())
            {
                static float nextReport=0;
                if (gpGlobals->curtime>=nextReport)
                {
                    Msg("MDL 44 IK solid-start: entity %d slot %d start %.1f %.1f %.1f retry %s stage %d back %.1f %.1f %.1f solid %d fraction %.3f final solid %d fraction %.3f\n",
                        entity->entindex(),input.slot,initialStart.x,initialStart.y,initialStart.z,
                        !trace.startsolid && trace.fraction<1.0f ? "hit" : "miss",retryStage,recovery.x,recovery.y,recovery.z,
                        retryBackSolid,retryBackFraction,trace.startsolid,trace.fraction);
                    if (r_mdl44_ik_recovery_debug.GetInt()>1)
                    {
                        const Vector hitOrigin=initialHit ? initialHit->GetAbsOrigin() : vec3_origin;
                        const QAngle hitAngles=initialHit ? initialHit->GetAbsAngles() : vec3_angle;
                        Msg("MDL 44 IK obstacle: %s origin %.1f %.1f %.1f angles %.1f %.1f %.1f\n",
                            initialHit ? initialHit->GetClassname() : "world",hitOrigin.x,hitOrigin.y,hitOrigin.z,hitAngles.x,hitAngles.y,hitAngles.z);
                    }
                    nextReport=gpGlobals->curtime+0.5f;
                }
            }
        }
        partition->SuppressLists(suppressed, true);
        if (trace.startsolid || trace.fraction>=1.0f) { state.contacts[input.slot].Reset(); continue; }
        const bool world=trace.DidHitWorld();
        C_BaseEntity *hitEntity=world ? NULL : trace.m_pEnt;
        if (!world && !hitEntity) { state.contacts[input.slot].Reset(); continue; }
        // Static non-world solids are valid ground too; only a push mover
        // supplies a local reference frame for a persistent contact.
        C_BaseEntity *owner=hitEntity && hitEntity->GetMoveType()==MOVETYPE_PUSH ? hitEntity : NULL;
        Mdl44IK::Point hit={trace.endpos.x,trace.endpos.y,trace.endpos.z},normal={trace.plane.normal.x,trace.plane.normal.y,trace.plane.normal.z};
        Mdl44Binding::Matrix goal;
        if (!Mdl44IK::GroundFootTarget(probe,hit,normal,world,goal)) { state.contacts[input.slot].Reset(); continue; }
        Mdl44Binding::Matrix ownerTransform; Mdl44Binding::Matrix *ownerPtr=NULL;
        if (owner)
        {
            matrix3x4_t tmp; AngleMatrix(owner->GetAbsAngles(),owner->GetAbsOrigin(),tmp);
            std::memcpy(ownerTransform.m,&tmp[0][0],sizeof(ownerTransform.m)); ownerPtr=&ownerTransform;
        }
        // Keep the contact point, not the animated ankle offset, attached to
        // its owner; the latter can change during the sequence.
        Mdl44Binding::Matrix footpad=Mdl44Binding::Multiply(goal,Mdl44IK::InverseRigidContact(probe.error));
        Mdl44Binding::Matrix held;
        float latch=clamp(input.latched,0.0f,1.0f);
        const int64_t ownerKey=owner ? static_cast<uint32_t>(owner->GetRefEHandle().ToInt()) : -1;
        if (state.owners[input.slot]!=ownerKey)
        { state.contacts[input.slot].Reset(); state.release[input.slot].Reset(); state.decay[input.slot].Reset(); state.owners[input.slot]=ownerKey; }
        if (!state.contacts[input.slot].Update(gpGlobals->framecount,ownerKey,ownerPtr,footpad,
                latch>=0.999f || (latch>0.001f && state.contacts[input.slot].IsActive()),held)) { state.contacts[input.slot].Reset(); continue; }
        // Release a planted foot smoothly when the latched position cannot be
        // reached by the chain, instead of keeping a stretched limb attached.
        const Mdl44Binding::Matrix heldGoal=Mdl44Binding::Multiply(held,probe.error);
        const Vector hip(bones[input.bones[0]][0][3],bones[input.bones[0]][1][3],bones[input.bones[0]][2][3]);
        const Vector knee(bones[input.bones[1]][0][3],bones[input.bones[1]][1][3],bones[input.bones[1]][2][3]);
        const Vector ankle(bones[input.bones[2]][0][3],bones[input.bones[2]][1][3],bones[input.bones[2]][2][3]);
        const Vector heldPos(heldGoal.m[0][3],heldGoal.m[1][3],heldGoal.m[2][3]);
        const float d1=(knee-hip).Length(),d2=(ankle-knee).Length(),d=(heldPos-hip).Length();
        matrix3x4_t currentPad,heldPad;
        std::memcpy(&currentPad[0][0],footpad.m,sizeof(footpad.m));
        std::memcpy(&heldPad[0][0],held.m,sizeof(held.m));
        Vector unused; Quaternion currentRot,heldRot;
        MatrixAngles(currentPad,currentRot,unused); MatrixAngles(heldPad,heldRot,unused);
        const float dot=fabs(currentRot.x*heldRot.x+currentRot.y*heldRot.y+currentRot.z*heldRot.z+currentRot.w*heldRot.w);
        const bool overstretched=latch>0.2f && state.contacts[input.slot].IsActive() &&
            (d<fabs(d1-d2) || d*0.95f>d1+d2 || 2*dot-1<0.707f);
        const float release=state.release[input.slot].Update(gpGlobals->curtime,overstretched);
        latch=(std::min)(latch,1.0f-release);
        if (release>=0.999f) state.contacts[input.slot].Reset();
        Mdl44IKContactDecay &decay=state.decay[input.slot];
        if (latch>0.001f && state.contacts[input.slot].IsActive())
        {
            matrix3x4_t a,b; std::memcpy(&a[0][0],footpad.m,sizeof(footpad.m)); std::memcpy(&b[0][0],held.m,sizeof(held.m));
            Vector ideal,planted; Quaternion idealQ,plantedQ,resultQ;
            MatrixAngles(a,idealQ,ideal); MatrixAngles(b,plantedQ,planted);
            if (latch>=0.999f)
            {
                decay.deltaPosition=planted-ideal;
                Quaternion inverse; inverse.Init(-idealQ.x,-idealQ.y,-idealQ.z,idealQ.w);
                QuaternionMult(inverse,plantedQ,decay.deltaRotation);
            }
            else
            {
                if (latch<decay.influence && decay.influence>0)
                {
                    float ratio=latch/decay.influence;
                    decay.deltaPosition*=ratio; Quaternion scaled;
                    QuaternionScale(decay.deltaRotation,ratio,scaled); decay.deltaRotation=scaled;
                }
                planted=ideal+decay.deltaPosition;
                QuaternionMult(idealQ,decay.deltaRotation,resultQ); plantedQ=resultQ;
            }
            decay.influence=latch;
            QuaternionMatrix(plantedQ,planted,a); std::memcpy(footpad.m,&a[0][0],sizeof(footpad.m));
            state.contacts[input.slot].Reanchor(ownerKey,ownerPtr,footpad);
            goal=Mdl44Binding::Multiply(footpad,probe.error);
        }
        else decay.Reset();
        const float weight=clamp(input.weight*(1.0f-release),0.0f,1.0f);
        matrix3x4_t oldFoot,newFoot; std::memcpy(&oldFoot[0][0],foot.m,sizeof(foot.m)); std::memcpy(&newFoot[0][0],goal.m,sizeof(goal.m));
        Vector oldPos,newPos; Quaternion oldQ,newQ,blendedQ;
        MatrixAngles(oldFoot,oldQ,oldPos); MatrixAngles(newFoot,newQ,newPos);
        QuaternionSlerp(oldQ,newQ,weight,blendedQ); const Vector goalPos=oldPos*(1-weight)+newPos*weight;
        std::vector<Mdl44Binding::Matrix> solved(boneCount),local(boneCount);
        for(int b=0;b<boneCount;++b) std::memcpy(solved[b].m,&bones[b][0][0],sizeof(solved[b].m));
        for(int b=0;b<boneCount;++b)
        {
            int parent=-1; if (!info->BoneParent(entity->GetModel(),b,parent) || parent>=boneCount) return changed;
            local[b]=parent<0 ? solved[b] : Mdl44Binding::Multiply(Mdl44IK::InverseRigidContact(solved[parent]),solved[b]);
        }
        const Mdl44IK::Point desired={goalPos.x,goalPos.y,goalPos.z};
        float localKnee[3]={};
        Mdl44IK::Point preferred, kneePos=Mdl44IK::Column(solved[input.bones[1]],3);
        const bool hasKnee=info->ChainKneeDirection(entity->GetModel(),input.bones,localKnee) &&
            (localKnee[0]*localKnee[0]+localKnee[1]*localKnee[1]+localKnee[2]*localKnee[2])>1e-12f;
        if (hasKnee) preferred=Mdl44IK::RotateDirection(solved[input.bones[0]],localKnee);
        if (!Mdl44IK::SolveTwoBone(input.bones[0],input.bones[1],input.bones[2],desired,solved,
                hasKnee ? &kneePos : NULL,hasKnee ? &preferred : NULL)) { state.contacts[input.slot].Reset(); continue; }
        matrix3x4_t orient; const Mdl44IK::Point solvedPos=Mdl44IK::Column(solved[input.bones[2]],3);
        QuaternionMatrix(blendedQ,Vector(solvedPos.x,solvedPos.y,solvedPos.z),orient);
        std::memcpy(solved[input.bones[2]].m,&orient[0][0],sizeof(solved[input.bones[2]].m));
        bool ready[MAXSTUDIOBONES]={}; ready[input.bones[0]]=ready[input.bones[1]]=ready[input.bones[2]]=true;
        for(int b=0;b<boneCount;++b)
        {
            int path[MAXSTUDIOBONES],length=0,current=b;
            while(current>=0)
            {
                if (current>=boneCount || length>=boneCount) return changed;
                if (ready[current]) break;
                path[length++]=current; int parent=-1;
                if (!info->BoneParent(entity->GetModel(),current,parent)) return changed;
                current=parent;
            }
            while(length)
            {
                const int item=path[--length]; int parent=-1; info->BoneParent(entity->GetModel(),item,parent);
                solved[item]=parent<0 ? local[item] : Mdl44Binding::Multiply(solved[parent],local[item]); ready[item]=true;
            }
        }
        for(int b=0;b<boneCount;++b) std::memcpy(&bones[b][0][0],solved[b].m,sizeof(solved[b].m));
        changed=true;
        if (recoveredTrace && r_mdl44_ik_recovery_debug.GetBool())
        {
            static float nextSolvedReport=0;
            if (gpGlobals->curtime>=nextSolvedReport)
            {
                const Vector delta=Vector(solvedPos.x,solvedPos.y,solvedPos.z)-ankle;
                Msg("MDL 44 IK recovered: entity %d slot %d solved foot %.1f %.1f %.1f delta %.3f %.3f %.3f length %.3f weight %.3f\n",
                    entity->entindex(),input.slot,solvedPos.x,solvedPos.y,solvedPos.z,delta.x,delta.y,delta.z,delta.Length(),weight);
                nextSolvedReport=gpGlobals->curtime+0.5f;
            }
        }
    }
    return changed;
}
#endif
