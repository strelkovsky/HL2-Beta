// Format-independent input and output for StudioRender eye projection.
#ifndef STUDIO_EYE_PROJECTION_H
#define STUDIO_EYE_PROJECTION_H
struct StudioEyeInput
{
    float bone[3][4], origin[3], up[3], forward[3];
    float zOffset, radius, irisScale;
    bool hasTarget;
    float target[3], viewRight[3], viewUp[3];
};
struct StudioEyelidInput
{
    float radius, up[3], upperTarget[3], lowerTarget[3];
    int upper[3], lower[3], upperLid, lowerLid;
    bool nonFACS;
};
struct StudioEyeOutput
{
    float origin[3], localUp[3], worldUp[3], worldForward[3];
    float irisU[4], irisV[4], glintU[4], glintV[4];
    bool glintValid;
};
#endif
