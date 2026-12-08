// Format-independent parameters borrowed for one studio-model draw.
#ifndef STUDIO_MODEL_RENDER_INFO_H
#define STUDIO_MODEL_RENDER_INFO_H
#include "model_types.h"
struct model_t;
// Per-entity storage, owned by the client and borrowed during a draw.
struct StudioFlexDelayState
{
    float *weights;
    unsigned int count;
    int lastFrame;
    int frame;
    float frameTime;
    bool enabled;
};
// Animation state is independent of the MDL file version.
struct StudioModelAnimationLayer { int sequence; float cycle, weight; };
enum { STUDIO_MODEL_MAX_LAYERS = 16 };
static_assert(sizeof(StudioModelAnimationLayer)==12, "animation layer ABI");
// Compatibility name for existing model-info consumers.
typedef StudioModelAnimationLayer Studio44Layer;
enum StudioModelDrawPass { STUDIO_MODEL_DRAW_ALL, STUDIO_MODEL_DRAW_OPAQUE, STUDIO_MODEL_DRAW_TRANSLUCENT, STUDIO_MODEL_DRAW_SHADOW };
// Both animated entities and static props use the same pass precedence.
inline StudioModelDrawPass StudioModelPassForFlags( unsigned int flags )
{
    if ( flags & STUDIO_SHADOW_RENDER ) return STUDIO_MODEL_DRAW_SHADOW;
    if ( flags & STUDIO_TWOPASS ) return ( flags & STUDIO_TRANSPARENCY ) ? STUDIO_MODEL_DRAW_TRANSLUCENT : STUDIO_MODEL_DRAW_OPAQUE;
    return STUDIO_MODEL_DRAW_ALL;
}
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
    const StudioModelAnimationLayer *layers; unsigned int layerCount;
    const float *flexWeights; unsigned int flexCount;
    StudioFlexDelayState *flexDelay;
    const float *viewTarget, *lightingOffset;
    const float *poseParameters; unsigned int poseCount;
    const float *controllers; unsigned int controllerCount;
    StudioModelDrawPass pass;
    const float *worldBones; unsigned int boneCount;
    void *proxyData;
    // A model instance owns its decals; zero-initialized callers have none.
    unsigned short modelInstance;
    bool hasModelInstance;
};
#endif
