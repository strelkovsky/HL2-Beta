#ifndef IMDL44ENTITYPREVIEW_H
#define IMDL44ENTITYPREVIEW_H

// Optional experimental renderer; model-to-world is a row-major 3x4 matrix.
#define MDL44_ENTITY_PREVIEW_VERSION "Mdl44EntityPreview014"
#define MDL44_ENTITY_PREVIEW_BONES_VERSION "Mdl44EntityPreview013"
#define MDL44_ENTITY_PREVIEW_PREVIOUS_VERSION "Mdl44EntityPreview012"
#define MDL44_ENTITY_PREVIEW_COMPAT_VERSION "Mdl44EntityPreview011"
#define MDL44_ENTITY_PREVIEW_LEGACY_VERSION "Mdl44EntityPreview010"
struct model_t;
struct Studio44Layer { int sequence; float cycle, weight; };
enum Studio44RenderPass { STUDIO44_DRAW_ALL, STUDIO44_DRAW_OPAQUE, STUDIO44_DRAW_TRANSLUCENT, STUDIO44_DRAW_SHADOW };
class IMdl44EntityPreview
{
public:
    virtual bool Draw(const model_t *model, const char *name, const float *transform, unsigned int skin, int body, float time, int sequence, float cycle, const Studio44Layer *layers, unsigned int layerCount, const float *flexWeights, unsigned int flexCount, const float *viewTarget, const float *lightingOffset, const float *poseParameters, unsigned int poseCount, const float *controllers, unsigned int controllerCount) = 0;
    virtual bool RigidBounds(const char *name, float *mins, float *maxs) = 0;
    virtual bool DrawWithPass(const model_t *model, const char *name, const float *transform, unsigned int skin, int body, float time, int sequence, float cycle, const Studio44Layer *layers, unsigned int layerCount, const float *flexWeights, unsigned int flexCount, const float *viewTarget, const float *lightingOffset, const float *poseParameters, unsigned int poseCount, const float *controllers, unsigned int controllerCount, Studio44RenderPass pass) = 0;
    // World-space bounds; the caller must first check the view frustum.
    virtual bool IsOccluded(const float *mins, const float *maxs) = 0;
    // Bone matrices are contiguous world-space 3x4 transforms, borrowed for this call.
    virtual bool DrawWithBones(const model_t *model, const char *name, const float *transform, unsigned int skin, int body, float time, int sequence, float cycle, const Studio44Layer *layers, unsigned int layerCount, const float *flexWeights, unsigned int flexCount, const float *viewTarget, const float *lightingOffset, const float *poseParameters, unsigned int poseCount, const float *controllers, unsigned int controllerCount, Studio44RenderPass pass, const float *worldBones, unsigned int boneCount) = 0;
    // The renderable is borrowed for this synchronous draw and material proxy binding.
    virtual bool DrawWithBonesAndProxy(const model_t *model, const char *name, const float *transform, unsigned int skin, int body, float time, int sequence, float cycle, const Studio44Layer *layers, unsigned int layerCount, const float *flexWeights, unsigned int flexCount, const float *viewTarget, const float *lightingOffset, const float *poseParameters, unsigned int poseCount, const float *controllers, unsigned int controllerCount, Studio44RenderPass pass, const float *worldBones, unsigned int boneCount, void *proxyData) = 0;
};
extern IMdl44EntityPreview *g_pMdl44EntityPreview;
#endif
