// Persistent IK contact in world or moving-owner space.
#ifndef ENGINE_MDL44_IK_CONTACT_H
#define ENGINE_MDL44_IK_CONTACT_H
#include "mdl44_ik_solver.h"
#include "../game_shared/studio_bone_contact.h"

namespace Mdl44IK
{
    inline bool ValidRigidContactMatrix(const Mdl44Binding::Matrix &m)
    {
        for(int i=0;i<3;++i) for(int j=0;j<4;++j) if(!std::isfinite(m.m[i][j])) return false;
        for(int i=0;i<3;++i)
        {
            Point a=Column(m,i);
            if (std::fabs(Dot(a,a)-1.0f)>0.01f) return false;
            for(int j=0;j<i;++j) if(std::fabs(Dot(a,Column(m,j)))>0.01f) return false;
        }
        return Dot(Cross(Column(m,0),Column(m,1)),Column(m,2))>0.99f;
    }
    inline Mdl44Binding::Matrix InverseRigidContact(const Mdl44Binding::Matrix &m)
    {
        Mdl44Binding::Matrix result; StudioBoneMatrix::InverseRigid(m.m,result.m);
        return result;
    }

    struct ContactMatrixTraits
    {
        static bool Valid(const Mdl44Binding::Matrix &m) { return ValidRigidContactMatrix(m); }
        static Mdl44Binding::Matrix Inverse(const Mdl44Binding::Matrix &m) { return InverseRigidContact(m); }
        static Mdl44Binding::Matrix Multiply(const Mdl44Binding::Matrix &a,const Mdl44Binding::Matrix &b)
        { return Mdl44Binding::Multiply(a,b); }
    };
    typedef StudioBoneContact::ContactRelease ContactRelease;
    typedef StudioBoneContact::ContactLatch<Mdl44Binding::Matrix,ContactMatrixTraits> ContactLatch;

}
#endif
