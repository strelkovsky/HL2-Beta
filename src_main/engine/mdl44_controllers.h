// Apply MDL 44 bone controllers after sequence and layer evaluation, as in SE2007 CalcBoneAdj.
#ifndef ENGINE_MDL44_CONTROLLERS_H
#define ENGINE_MDL44_CONTROLLERS_H
#include "mdl44_animation.h"
#include "../public/studio44.h"
#include <cmath>
#include <vector>

namespace Mdl44Controllers
{
    inline bool Apply(const unsigned char *data, size_t size, const Studio44::studiohdr_t &header,
                      const float *controllers, unsigned int controllerCount,
                      std::vector<Mdl44Animation::LocalPose> &pose)
    {
        if (header.numbonecontrollers < 0 || (controllerCount && !controllers)) return false;
        if (!controllerCount || !header.numbonecontrollers) return true;
        std::vector<Mdl44Animation::LocalPose> result(pose);
        for (int i=0; i<header.numbonecontrollers; ++i)
        {
            Studio44::bonecontroller_t record;
            if (!Studio44::BoneController(data,size,header,i,record) || record.bone<0 ||
                static_cast<size_t>(record.bone)>=result.size() || record.inputfield<0 ||
                !std::isfinite(record.start) || !std::isfinite(record.end)) return false;
            // Some models can contain channels not supplied by this entity.
            if (static_cast<unsigned int>(record.inputfield)>=controllerCount) continue;
            float input=controllers[record.inputfield];
            if (!std::isfinite(input)) return false;
            if (input<0) input=0;
            if (input>1) input=1;
            const float value=(1.0f-input)*record.start+input*record.end;
            if (!std::isfinite(value)) return false;
            Mdl44Animation::LocalPose &bone=result[record.bone];
            // Values match STUDIO_TYPES / STUDIO_X through STUDIO_ZR in studio.h.
            const int type=record.type & 0x0003ffff;
            if (type==1 || type==2 || type==4)
                bone.position[type==1 ? 0 : type==2 ? 1 : 2]+=value;
            else if (type==8 || type==16 || type==32)
            {
                // SE2007 QuaternionSM(1, adjustment, pose): adjustment * pose.
                const float half=value * (3.14159265358979323846f/360.0f);
                float a[4]={0,0,0,std::cos(half)};
                a[type==8 ? 0 : type==16 ? 1 : 2]=std::sin(half);
                const float *b=bone.rotation;
                float q[4]={a[0]*b[3]+a[1]*b[2]-a[2]*b[1]+a[3]*b[0],
                            -a[0]*b[2]+a[1]*b[3]+a[2]*b[0]+a[3]*b[1],
                            a[0]*b[1]-a[1]*b[0]+a[2]*b[3]+a[3]*b[2],
                            -a[0]*b[0]-a[1]*b[1]-a[2]*b[2]+a[3]*b[3]};
                float norm=0; for(int j=0;j<4;++j) norm+=q[j]*q[j];
                if (!std::isfinite(norm) || norm<0.000001f) return false;
                norm=1.0f/std::sqrt(norm);
                for(int j=0;j<4;++j) bone.rotation[j]=q[j]*norm;
            }
        }
        pose.swap(result);
        return true;
    }
}
#endif
