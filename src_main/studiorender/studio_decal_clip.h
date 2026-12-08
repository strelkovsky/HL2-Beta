// Triangle rejection and clipping decisions shared by studio decal builders.
#ifndef STUDIO_DECAL_CLIP_H
#define STUDIO_DECAL_CLIP_H

namespace StudioDecalClip
{
    enum Flag { MinusU=1, MinusV=2, PlusU=4, PlusV=8 };
    enum Decision { Reject, Accept, Clip };

    inline int Flags(float u, float v)
    {
        int flags=0;
        if (u<0.0f) flags|=MinusU; else if (u>1.0f) flags|=PlusU;
        if (v<0.0f) flags|=MinusV; else if (v>1.0f) flags|=PlusV;
        return flags;
    }

    // SE2007 only creates clipped vertices for single-bone decals. For a
    // skinned triangle with a vertex inside, retaining the original vertices
    // avoids inventing interpolated bone weights.
    inline Decision Classify(int a, int b, int c, bool useClippedVertices)
    {
        if (a & b & c) return Reject;
        if (!(a | b | c)) return Accept;
        if (!useClippedVertices && (!a || !b || !c)) return Accept;
        return Clip;
    }
}
#endif
