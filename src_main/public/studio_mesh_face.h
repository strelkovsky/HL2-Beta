// Material parameters for a selected studio model mesh.
#ifndef STUDIO_MESH_FACE_H
#define STUDIO_MESH_FACE_H
struct StudioMouthInput { float bone[3][4], forward[3], flexWeight; };
struct StudioMouthOutput { float forward[3], illumination; };
struct StudioMeshFace
{
    bool eye, glint, mouth;
    float eyeOrigin[3], eyeUp[3], irisU[4], irisV[4], glintU[4], glintV[4];
    float mouthForward[3], mouthIllumination;
};
#endif
