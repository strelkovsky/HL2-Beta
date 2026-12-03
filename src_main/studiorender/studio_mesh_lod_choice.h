#ifndef STUDIO_MESH_LOD_CHOICE_H
#define STUDIO_MESH_LOD_CHOICE_H

namespace StudioMeshLodChoice
{
    // r_lod == -1 chooses by projected size. Forced values are clamped to
    // visible LODs, excluding the last LOD when it is reserved for shadows.
    template<typename Collection>
    unsigned int Select(const Collection &collection, float pixels, int forced, unsigned int skin, int body, float &metric)
    {
        const unsigned int count=collection.LodCount(); metric=0.0f;
        if (!count) return 0;
        unsigned int lod=0;
        if (forced==-1)
        {
            if (!collection.LodForPixelWidth(pixels,lod,metric)) lod=0;
        }
        else if (forced>=0)
        {
            unsigned int visible=count; float last=0;
            if (collection.LodSwitchPoint(visible-1,last) && last<0 && visible>1) --visible;
            lod=static_cast<unsigned int>(forced)<visible ? static_cast<unsigned int>(forced) : visible-1;
        }
        return collection.HasSkinAtLod(skin,body,lod) ? lod : 0;
    }
}
#endif
