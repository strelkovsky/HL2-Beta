#ifndef MATERIALSYSTEM_IMATERIALOCCLUSIONQUERY_H
#define MATERIALSYSTEM_IMATERIALOCCLUSIONQUERY_H
#define MATERIAL_OCCLUSION_QUERY_INTERFACE_VERSION "MaterialOcclusionQuery001"
typedef unsigned int MaterialOcclusionQueryHandle_t;
enum { INVALID_MATERIAL_OCCLUSION_QUERY = 0, MATERIAL_OCCLUSION_PENDING = -1, MATERIAL_OCCLUSION_ERROR = -2 };
class IMaterialOcclusionQuery
{
public:
 virtual MaterialOcclusionQueryHandle_t Create() = 0;
 virtual void Destroy( MaterialOcclusionQueryHandle_t handle ) = 0;
 virtual bool Begin( MaterialOcclusionQueryHandle_t handle ) = 0;
 virtual bool End( MaterialOcclusionQueryHandle_t handle ) = 0;
 virtual int GetPixels( MaterialOcclusionQueryHandle_t handle, bool flush ) = 0;
};
#endif
