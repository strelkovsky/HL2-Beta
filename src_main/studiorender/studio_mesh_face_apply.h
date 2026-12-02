// Apply face parameters to the material immediately before drawing a mesh.
#ifndef STUDIO_MESH_FACE_APPLY_H
#define STUDIO_MESH_FACE_APPLY_H
#include "studio_mesh_face.h"
namespace StudioMeshFaceApply
{
    template<typename Material>
    void Apply(Material *material, const StudioMeshFace &face)
    {
        if (!material) return;
        if (face.eye)
        {
            bool found;
            auto var=material->FindVar("$eyeorigin",&found,false); if(found) var->SetVecValue(face.eyeOrigin,3);
            var=material->FindVar("$eyeup",&found,false); if(found) var->SetVecValue(face.eyeUp,3);
            var=material->FindVar("$irisu",&found,false); if(found) var->SetVecValue(face.irisU,4);
            var=material->FindVar("$irisv",&found,false); if(found) var->SetVecValue(face.irisV,4);
            if (face.glint)
            {
                var=material->FindVar("$glintu",&found,false); if(found) var->SetVecValue(face.glintU,4);
                var=material->FindVar("$glintv",&found,false); if(found) var->SetVecValue(face.glintV,4);
            }
        }
        if (face.mouth)
        {
            bool hasForward=false, hasIllumination=false;
            auto forward=material->FindVar("$forward",&hasForward,false);
            auto illumination=material->FindVar("$illumfactor",&hasIllumination,false);
            if (hasForward && hasIllumination)
            { forward->SetVecValue(face.mouthForward,3); illumination->SetFloatValue(face.mouthIllumination); }
        }
    }
}
#endif
