// Borrowed native model geometry exposed to the common StudioRender uploader.
#ifndef ENGINE_STUDIO_MODEL_MESH_SOURCE_H
#define ENGINE_STUDIO_MODEL_MESH_SOURCE_H
#include "mdl44_model.h"
#include "studio_mesh_model_source.h"
#include <climits>
#include <memory>

// Translates MDL/VVD/VTX records into the renderer's model-source interface.
class StudioModelMeshSource : public IStudioMeshModelSource5
{
public:
    StudioModelMeshSource(const Mdl44::StudioModel &model, bool flexAvailable)
        : m_model(model), m_flexAvailable(flexAvailable), m_meshHasFlex(false), m_mesh(StudioVertexView::Mesh::Vvd4,NULL,NULL,0), m_body(0), m_submodel(0), m_meshIndex(0), m_prepared(false) {}
    virtual bool Counts(unsigned int &bodies, unsigned int &skins, unsigned int &lods) const
    {
        const Studio44::studiohdr_t *header=m_model.Header();
        if (!header || header->numbodyparts<0 || header->numskinfamilies<0 || m_model.LodCount()>UINT_MAX) return false;
        bodies=header->numbodyparts; skins=header->numskinfamilies; lods=static_cast<unsigned int>(m_model.LodCount()); return true;
    }
    virtual bool BodyPart(unsigned int body, int &base, unsigned int &models) const
    {
        Studio44::bodypart_t part;
        if (body>INT_MAX || !m_model.BodyPart(static_cast<int>(body),part) || part.modelCount<0) return false;
        base=part.base; models=static_cast<unsigned int>(part.modelCount); return true;
    }
    virtual bool MeshCount(unsigned int body, unsigned int model, unsigned int &meshes) const
    {
        Studio44::model_t submodel;
        if (body>INT_MAX || model>INT_MAX || !m_model.SubModel(static_cast<int>(body),static_cast<int>(model),submodel) || submodel.meshCount<0) return false;
        meshes=static_cast<unsigned int>(submodel.meshCount); return true;
    }
    virtual bool PrepareMesh(unsigned int body, unsigned int model, unsigned int mesh)
    {
        m_group.reset(); m_prepared=false;
        if (!m_model.Mesh(body,model,mesh,m_mesh)) return false;
        m_meshHasFlex=false;
        if (m_flexAvailable && !m_model.MeshHasFlex(body,model,mesh,m_meshHasFlex)) return false;
        m_body=body; m_submodel=model; m_meshIndex=mesh; m_prepared=true; return true;
    }
    virtual StudioMaterialView Materials() const { return m_model.Materials(); }
    virtual bool MaterialName(unsigned int skin, unsigned int lod, const char *&name) const
    {
        if (!m_prepared) return false;
        uint16_t index;
        if (!m_model.MeshMaterial(m_body,m_submodel,m_meshIndex,skin,index)) return false;
        name=m_model.MaterialName(lod,index); return true;
    }
    virtual bool MaterialIndex(unsigned int skin, unsigned int &material) const
    {
        if (!m_prepared) return false;
        uint16_t index;
        if (!m_model.MeshMaterial(m_body,m_submodel,m_meshIndex,skin,index)) return false;
        material=index; return true;
    }
    virtual bool ReplacementCount(unsigned int lod, unsigned int &count) const
    {
        size_t size;
        if (!m_model.ReplacementCount(lod,size) || size>UINT_MAX) return false;
        count=static_cast<unsigned int>(size); return true;
    }
    virtual bool Replacement(unsigned int lod, unsigned int entry, unsigned int &material, const char *&name) const
    {
        uint16_t index;
        if (!m_model.Replacement(lod,entry,index,name)) return false;
        material=index; return true;
    }
    virtual bool LodSwitchPoint(unsigned int lod, float &out) const { return m_model.LodSwitchPoint(lod,out); }
    virtual bool GroupCount(unsigned int lod, unsigned int &count) const
    {
        size_t size;
        if (!m_prepared || !m_model.GroupCount(m_body,m_submodel,lod,m_meshIndex,size) || size>UINT_MAX) return false;
        count=static_cast<unsigned int>(size); return true;
    }
    virtual const IStudioMeshSource *Group(unsigned int lod, unsigned int group, bool &hardware, bool &flex)
    {
        m_group.reset(); Mdl44::GroupView view;
        if (!m_prepared || !m_model.Group(m_body,m_submodel,lod,m_meshIndex,group,view)) return NULL;
        hardware=(view.Flags() & Vtx7::STRIPGROUP_IS_HWSKINNED)!=0;
        flex=m_flexAvailable && (m_meshHasFlex || (view.Flags() & (Vtx7::STRIPGROUP_IS_FLEXED | Vtx7::STRIPGROUP_IS_DELTA_FLEXED))!=0);
        m_group.reset(new Mdl44::MeshSource(m_mesh,view)); return m_group.get();
    }
    virtual bool NativeGroup(unsigned int lod, unsigned int group, StudioNativeMeshView &out, bool &hardware, bool &flex) const
    {
        Mdl44::GroupView view;
        if (!m_prepared || !m_model.Group(m_body,m_submodel,lod,m_meshIndex,group,view) || !view.NativeView(m_mesh,out)) return false;
        hardware=(view.Flags() & Vtx7::STRIPGROUP_IS_HWSKINNED)!=0;
        flex=m_flexAvailable && (m_meshHasFlex || (view.Flags() & (Vtx7::STRIPGROUP_IS_FLEXED | Vtx7::STRIPGROUP_IS_DELTA_FLEXED))!=0);
        return true;
    }
private:
    const Mdl44::StudioModel &m_model; bool m_flexAvailable, m_meshHasFlex;
    StudioVertexView::Mesh m_mesh; unsigned int m_body, m_submodel, m_meshIndex;
    bool m_prepared;
    std::unique_ptr<Mdl44::MeshSource> m_group;
};

#endif
