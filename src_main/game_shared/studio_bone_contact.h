// Contact lifetime and moving-reference support for studio IK.
#ifndef GAME_SHARED_STUDIO_BONE_CONTACT_H
#define GAME_SHARED_STUDIO_BONE_CONTACT_H
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace StudioBoneContact
{
    inline bool ReuseTimed(bool latched,float savedTime,float previousTime,float currentTime,double maxGap)
    { return latched && savedTime>=previousTime && previousTime>=currentTime-maxGap; }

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
            const float dt=time-m_errorTime;
            if (m_lastTime<0 || time-m_lastTime>1) m_lastTime=time;
            const float step=(time-m_lastTime)*4; m_lastTime=time;
            if (dt<0.25f) m_ramp=(std::min)(1.0f,m_ramp+step);
            else m_ramp=(std::max)(0.0f,m_ramp-step);
            return m_ramp*m_ramp*(3-2*m_ramp);
        }
    private:
        float m_errorTime,m_lastTime,m_ramp;
    };

    // Traits define Valid, Inverse and Multiply for the caller's matrix type.
    // The owner key identifies an entity; negative owner means world space.
    template <typename Matrix,typename Traits>
    class ContactLatch
    {
    public:
        ContactLatch() : m_active(false),m_owner(-1),m_frame(-1) {}
        void Reset() { m_active=false; m_owner=-1; m_frame=-1; }
        bool IsActive() const { return m_active; }
        bool Update(int frame,int64_t owner,const Matrix *ownerToWorld,const Matrix &contact,bool latch,Matrix &out)
        {
            if (frame<0 || !Traits::Valid(contact) ||
                (owner>=0 && (!ownerToWorld || !Traits::Valid(*ownerToWorld)))) return false;
            if (m_active && (frame<m_frame || static_cast<int64_t>(frame)-m_frame>1 || owner!=m_owner)) Reset();
            if (!latch) { Reset(); out=contact; return true; }
            if (!m_active)
            {
                m_local=owner>=0 ? Traits::Multiply(Traits::Inverse(*ownerToWorld),contact) : contact;
                m_owner=owner; m_active=true;
            }
            const Matrix resolved=owner>=0 ? Traits::Multiply(*ownerToWorld,m_local) : m_local;
            if (!Traits::Valid(resolved)) { Reset(); return false; }
            m_frame=frame; out=resolved; return true;
        }
        bool Reanchor(int64_t owner,const Matrix *ownerToWorld,const Matrix &contact)
        {
            if (!m_active || owner!=m_owner || !Traits::Valid(contact) ||
                (owner>=0 && (!ownerToWorld || !Traits::Valid(*ownerToWorld)))) return false;
            m_local=owner>=0 ? Traits::Multiply(Traits::Inverse(*ownerToWorld),contact) : contact;
            return true;
        }
    private:
        bool m_active; int64_t m_owner; int m_frame; Matrix m_local;
    };
}
#endif
