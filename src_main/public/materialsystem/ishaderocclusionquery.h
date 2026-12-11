#ifndef MATERIALSYSTEM_ISHADEROCCLUSIONQUERY_H
#define MATERIALSYSTEM_ISHADEROCCLUSIONQUERY_H

// Optional interface; kept separate from IShaderAPI to preserve its existing ABI.
#define SHADER_OCCLUSION_QUERY_INTERFACE_VERSION "ShaderOcclusionQuery001"
typedef void *ShaderOcclusionQueryHandle_t;
enum { SHADER_OCCLUSION_QUERY_PENDING = -1, SHADER_OCCLUSION_QUERY_ERROR = -2 };

class IShaderOcclusionQuery
{
public:
    virtual ShaderOcclusionQueryHandle_t Create() = 0;
    virtual void Destroy( ShaderOcclusionQueryHandle_t query ) = 0;
    virtual bool Begin( ShaderOcclusionQueryHandle_t query ) = 0;
    virtual bool End( ShaderOcclusionQueryHandle_t query ) = 0;
    virtual int GetPixels( ShaderOcclusionQueryHandle_t query, bool flush ) = 0;
};
#endif
