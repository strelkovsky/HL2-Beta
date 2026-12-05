// Format-independent parameters borrowed for one studio-model draw.
#ifndef STUDIO_MODEL_RENDER_INFO_H
#define STUDIO_MODEL_RENDER_INFO_H
struct model_t;
struct Studio44Layer;
enum StudioModelDrawPass { STUDIO_MODEL_DRAW_ALL, STUDIO_MODEL_DRAW_OPAQUE, STUDIO_MODEL_DRAW_TRANSLUCENT, STUDIO_MODEL_DRAW_SHADOW };
struct StudioModelRenderInfo
{
    const model_t *model;
    const char *name;
    const float *modelToWorld;
    unsigned int skin;
    int body;
    float time;
    int sequence;
    float cycle;
    const Studio44Layer *layers; unsigned int layerCount;
    const float *flexWeights; unsigned int flexCount;
    const float *viewTarget, *lightingOffset;
    const float *poseParameters; unsigned int poseCount;
    const float *controllers; unsigned int controllerCount;
    StudioModelDrawPass pass;
    const float *worldBones; unsigned int boneCount;
    void *proxyData;
};
#endif
