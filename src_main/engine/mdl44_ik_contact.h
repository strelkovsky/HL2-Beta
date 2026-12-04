// Persistent IK contact in world or moving-owner space.
#ifndef ENGINE_MDL44_IK_CONTACT_H
#define ENGINE_MDL44_IK_CONTACT_H
#include "mdl44_ik_solver.h"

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
        Mdl44Binding::Matrix result={};
        for(int i=0;i<3;++i)
        {
            for(int j=0;j<3;++j) result.m[i][j]=m.m[j][i];
            result.m[i][3]=-(result.m[i][0]*m.m[0][3]+result.m[i][1]*m.m[1][3]+result.m[i][2]*m.m[2][3]);
        }
        return result;
    }

    // The owner transform must identify the hit entity, not its model. When
    // owner is negative, the contact belongs to the world and ownerToWorld is
    // ignored. A failed trace, missing owner or skipped frame must call Reset.
    class ContactLatch
    {
    public:
        ContactLatch() : m_active(false),m_owner(-1),m_frame(-1) {}
        void Reset() { m_active=false; m_owner=-1; m_frame=-1; }
        bool IsActive() const { return m_active; }

        bool Update(int frame,int64_t owner,const Mdl44Binding::Matrix *ownerToWorld,
                    const Mdl44Binding::Matrix &contact,bool latch,Mdl44Binding::Matrix &out)
        {
            if (frame<0 || !ValidRigidContactMatrix(contact) ||
                (owner>=0 && (!ownerToWorld || !ValidRigidContactMatrix(*ownerToWorld)))) return false;
            if (m_active && (frame<m_frame || frame-m_frame>1 || owner!=m_owner)) Reset();
            if (!latch) { Reset(); out=contact; return true; }
            if (!m_active)
            {
                m_local=owner>=0 ? Mdl44Binding::Multiply(InverseRigidContact(*ownerToWorld),contact) : contact;
                m_owner=owner; m_active=true;
            }
            const Mdl44Binding::Matrix resolved=owner>=0 ? Mdl44Binding::Multiply(*ownerToWorld,m_local) : m_local;
            if (!ValidRigidContactMatrix(resolved)) { Reset(); return false; }
            m_frame=frame; out=resolved; return true;
        }
    private:
        bool m_active;
        int64_t m_owner;
        int m_frame;
        Mdl44Binding::Matrix m_local;
    };
}
#endif
