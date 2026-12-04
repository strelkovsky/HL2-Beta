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

    // Error-triggered release envelope used by SE2007 AutoIKRelease.
    class ContactRelease
    {
    public:
        ContactRelease() { Reset(); }
        void Reset() { m_errorTime=-1000; m_lastTime=-1000; m_ramp=0; }
        float Update(float time,bool error)
        {
            if (!std::isfinite(time)) { Reset(); return 0; }
            if (time<m_lastTime) Reset();
            if (error) m_errorTime=time;
            float dt=time-m_errorTime;
            if (m_lastTime<0 || time-m_lastTime>1) m_lastTime=time;
            float step=(time-m_lastTime)*4; m_lastTime=time;
            if (dt<0.25f) m_ramp=(std::min)(1.0f,m_ramp+step);
            else m_ramp=(std::max)(0.0f,m_ramp-step);
            return m_ramp*m_ramp*(3-2*m_ramp);
        }
    private:
        float m_errorTime,m_lastTime,m_ramp;
    };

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
        bool Reanchor(int64_t owner,const Mdl44Binding::Matrix *ownerToWorld,const Mdl44Binding::Matrix &contact)
        {
            if (!m_active || owner!=m_owner || !ValidRigidContactMatrix(contact) ||
                (owner>=0 && (!ownerToWorld || !ValidRigidContactMatrix(*ownerToWorld)))) return false;
            m_local=owner>=0 ? Mdl44Binding::Multiply(InverseRigidContact(*ownerToWorld),contact) : contact;
            return true;
        }
    private:
        bool m_active;
        int64_t m_owner;
        int m_frame;
        Mdl44Binding::Matrix m_local;
    };
}
#endif
