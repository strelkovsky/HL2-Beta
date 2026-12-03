#ifndef STUDIO_SHADOW_LOD_H
#define STUDIO_SHADOW_LOD_H
// SE2007: a compiled shadow LOD takes priority; -2 selects the last LOD;
// automatic mode otherwise uses the penultimate available LOD.
namespace StudioShadowLod
{
    template<typename Collection>
    unsigned int Select(const Collection &collection, bool hasShadowLod, int requested, unsigned int skin, int body)
    {
        const unsigned int count=collection.LodCount();
        if (!count) return 0;
        unsigned int lod;
        if (hasShadowLod || requested==-2) lod=count-1;
        else if (requested<0) lod=count>1 ? count-2 : 0;
        else lod=static_cast<unsigned int>(requested)<count ? static_cast<unsigned int>(requested) : count-1;
        return collection.HasSkinAtLod(skin,body,lod) ? lod : 0;
    }
}
#endif
