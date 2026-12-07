// Shared sequence-layer and pose-grid calculations for studio bone setup.
#ifndef GAME_SHARED_STUDIO_BONE_SEQUENCE_H
#define GAME_SHARED_STUDIO_BONE_SEQUENCE_H
#include <cmath>

namespace StudioBoneSequence
{
    inline bool LayerTiming(float start,float peak,float tail,float end,float cycle,float weight,float poseValue,
                            bool weighted,bool spline,bool crossfade,bool noBlend,bool poseDriven,
                            float &childCycle,float &childWeight)
    {
        childCycle=cycle; childWeight=0;
        if (!std::isfinite(start) || !std::isfinite(peak) || !std::isfinite(tail) || !std::isfinite(end) ||
            !std::isfinite(cycle) || !std::isfinite(weight) || !std::isfinite(poseValue)) return false;
        if (start==end) { childWeight=weight; return true; }
        const float index=poseDriven ? poseValue : cycle;
        if (index<start || index>=end) return true;
        float amount=1;
        if (weighted)
        {
            if (index<peak && start!=peak) amount=(index-start)/(peak-start);
            else if (index>tail && end!=tail) amount=(end-index)/(end-tail);
            if (!std::isfinite(amount) || amount<0 || amount>1) return false;
            if (spline) amount=amount*amount*(3-2*amount);
        }
        if (crossfade && index>tail)
        { const float divisor=1-weight+amount*weight; childWeight=divisor>0 ? amount*weight/divisor : 0; }
        else childWeight=noBlend ? amount : weight*amount;
        if (!poseDriven) childCycle=(cycle-start)/(end-start);
        return std::isfinite(childCycle) && std::isfinite(childWeight);
    }

    // KeyAt reads one key in the selected axis, allowing either layout to
    // provide its own validated relative-offset access.
    template <typename KeyAt>
    inline bool PoseAxis(int count,float poseStart,float poseEnd,float loop,float axisStart,float axisEnd,
                         float normalized,bool hasKeys,KeyAt keyAt,int &index,float &fraction)
    {
        if (count<2 || !std::isfinite(normalized) || !std::isfinite(poseStart) || !std::isfinite(poseEnd) ||
            !std::isfinite(loop) || !std::isfinite(axisStart) || !std::isfinite(axisEnd)) return false;
        float value=normalized;
        if (loop!=0)
        {
            const float wrap=(poseStart+poseEnd)*0.5f+loop*0.5f, shift=loop-wrap;
            value-=loop*std::floor((value+shift)/loop);
        }
        int selected=0; float part=0;
        if (!hasKeys)
        {
            const float span=poseEnd-poseStart;
            if (span==0) return false;
            const float begin=(axisStart-poseStart)/span, end=(axisEnd-poseStart)/span;
            if (end==begin) return false;
            float position=(value-begin)/(end-begin);
            if (position<0) position=0; if (position>1) position=1;
            const float scaled=position*(count-1);
            if (!std::isfinite(scaled)) return false;
            selected=static_cast<int>(scaled); if (selected>=count-1) selected=count-2;
            part=scaled-selected;
        }
        else
        {
            value=value*(poseEnd-poseStart)+poseStart;
            do
            {
                const float a=keyAt(selected),b=keyAt(selected+1);
                if (!std::isfinite(a) || !std::isfinite(b) || a==b) return false;
                part=(value-a)/(b-a);
                if (selected>=count-2 || part<=1.0f) break;
                ++selected;
            } while (true);
            if (part<0) part=0; if (part>1) part=1;
        }
        if (!std::isfinite(part)) return false;
        index=selected; fraction=part; return true;
    }
}
#endif
