#include <vector>
#include <cmath>
#include "studio44_transform.h"
#include "studio_mesh_upload.h"
#include "studio_mesh_selection.h"
#include "studio_mesh_flex_blend.h"
#include "studio_mesh_face_apply.h"
#include "studio_mesh_build.h"
#include "studio_mesh_backend.h"
#include "studio_mesh_materials.h"
#include "studio_mesh_material_state.h"
#include "studio_mesh_pass.h"
#include "studio_material_pass.h"
#include "studio_mesh_model_load.h"
#include "studio_geometry_data_source.h"
#include "studio_mesh_lod.h"
#include "studio_mesh_lod_choice.h"
#include "istudiorender.h"
#include "materialsystem/imaterialsystem.h"
#include "materialsystem/imaterial.h"
#include "materialsystem/imaterialvar.h"
#include "materialsystem/imesh.h"

// memdbgon must be the last include file.
#include "tier0/memdbgon.h"

bool StudioMeshBuildFlexDeltas( const IStudioMeshFlexSource &source, std::vector<StudioMeshVertexDelta> &out )
{ return StudioMeshFlexBlend::Build(source,out); }

namespace
{
    struct BoneState { int32_t hardware, bone; };
    struct StripData { StudioMeshStrip strip; std::vector<BoneState> states; };
    struct UploadedMesh
    {
        IMaterialSystem *materials;
        IMaterial *material;
        IMesh *mesh;
        bool software, extendedPalette;
        std::vector<StudioMeshVertex> sourceVertices;
        std::vector<uint16_t> sourceIndices;
        std::vector<StripData> strips;
    };

    // Stateless mesh operations shared by IStudioRender and its compatibility adapter.
    class StudioMeshImplementation
    {
    public:
        static void *Create( IMaterialSystem *materials, IMaterial *material, const IStudioMeshSource &source, bool software )
        {
            const unsigned int vertexCount = source.VertexCount(), indexCount = source.IndexCount();
            if ( !materials || !material || !vertexCount || vertexCount > 65535 || !indexCount || indexCount > 0x7fffffff ) return NULL;
            std::vector<StudioMeshVertex> vertices( vertexCount );
            std::vector<uint16_t> indices( indexCount );
            bool extendedPalette = false;
            for ( unsigned int i = 0; i < vertexCount; ++i )
            {
                StudioMeshVertex &v = vertices[i];
                if ( !source.Vertex( i, v ) || v.boneCount > 3 || v.vertex.boneCount > 3 ) return NULL;
                if ( software )
                {
                    if ( !v.vertex.boneCount ) return NULL;
                    for ( unsigned int j=0; j<v.vertex.boneCount; ++j )
                        if ( v.vertex.bones[j] < 0 || v.vertex.bones[j] >= 128 || !std::isfinite(v.vertex.weights[j]) || v.vertex.weights[j] < 0.0f ) return NULL;
                }
                else
                {
                    for ( unsigned int j = 0; j < v.boneCount; ++j )
                    {
                        if ( v.weightIndex[j] >= v.vertex.boneCount || v.boneId[j] < -1 || v.boneId[j] >= NUM_MODEL_TRANSFORMS ) return NULL;
                        if ( v.boneId[j] >= 16 ) extendedPalette = true;
                    }
                    StudioMeshWeights::Result weights;
                    if ( !StudioMeshWeights::Prepare(v.vertex,v.weightIndex,v.boneId,v.boneCount,true,false,weights) ) return NULL;
                }
            }
            for ( unsigned int i = 0; i < indexCount; ++i )
                if ( !source.Index( i, indices[i] ) || indices[i] >= vertexCount ) return NULL;

            UploadedMesh *result = new UploadedMesh;
            if ( !result ) return NULL;
            result->materials = materials;
            result->mesh = NULL;
            result->software = software;
            const unsigned int stripCount = source.StripCount();
            for ( unsigned int i = 0; i < stripCount; ++i )
            {
                StripData data;
                if ( !source.Strip( i, data.strip ) || data.strip.indexOffset > indexCount ||
                     data.strip.indexCount > indexCount - data.strip.indexOffset || data.strip.boneCount > 4 )
                { delete result; return NULL; }
                for ( unsigned int j = 0; j < data.strip.boneStateCount; ++j )
                {
                    BoneState state;
                    if ( !source.BoneState( i, j, state.hardware, state.bone ) ||
                         ( state.bone >= 0 && ( state.bone >= 128 || state.hardware < 0 || state.hardware >= NUM_MODEL_TRANSFORMS ) ) )
                    { delete result; return NULL; }
                    if ( state.bone >= 0 && state.hardware >= 16 ) extendedPalette = true;
                    data.states.push_back( state );
                }
                result->strips.push_back( data );
            }
            if ( result->strips.empty() ) { delete result; return NULL; }
            result->extendedPalette = extendedPalette;
            // Keep the original vertices for a software fallback when a high
            // palette is drawn with an older override or skin material.
            if ( extendedPalette && !software )
            {
                for ( size_t i=0; i<vertices.size(); ++i )
                {
                    const StudioVertexView::Vertex &v=vertices[i].vertex;
                    if (!v.boneCount) { delete result; return NULL; }
                    for (unsigned int j=0;j<v.boneCount;++j)
                        if (v.bones[j]<0 || v.bones[j]>=128 || !std::isfinite(v.weights[j]) || v.weights[j]<0.0f)
                        { delete result; return NULL; }
                }
                result->sourceVertices=vertices; result->sourceIndices=indices;
            }
            if ( software )
            {
                result->sourceVertices.swap(vertices); result->sourceIndices.swap(indices);
                material->IncrementReferenceCount(); result->material=material;
                return result;
            }
            IMesh *mesh = materials->CreateStaticMesh( MATERIAL_VERTEX_FORMAT_MODEL, false );
            if ( !mesh ) { delete result; return NULL; }
            CMeshBuilder builder;
            const bool built = StudioMeshBuild::Build( builder, mesh, MATERIAL_HETEROGENOUS,
                static_cast<int>( vertexCount ), static_cast<int>( indexCount ),
                [&]( CMeshBuilder &out, int i ) {
                    const StudioMeshVertex &v = vertices[i];
                    return StudioMeshUpload::Write( out, v.vertex, v.tangent, v.weightIndex,
                        v.boneId, v.boneCount, true, false );
                },
                [&]( int i ) { return indices[i]; } );
            if ( !built )
            {
                materials->DestroyStaticMesh( mesh );
                delete result;
                return NULL;
            }
            material->IncrementReferenceCount();
            result->material = material;
            result->mesh = mesh;
            return result;
        }

    public:
        static void DestroyMesh( void *handle )
        {
            UploadedMesh *mesh = static_cast<UploadedMesh *>( handle );
            if ( !mesh ) return;
            if ( mesh->mesh ) mesh->materials->DestroyStaticMesh( mesh->mesh );
            mesh->material->DecrementReferenceCount();
            delete mesh;
        }

        static bool DrawMesh( void *handle, IMaterial *material, const float *transform, float alpha, const float *color=NULL, void *proxyData=NULL )
        {
            return Draw( handle, material, transform, NULL, 0, alpha, NULL, 0, color, proxyData );
        }

        static bool DrawSkinnedMesh( void *handle, IMaterial *material, const float *transform,
                                      const float *boneMatrices, unsigned int boneCount, float alpha,
                                      const StudioMeshVertexDelta *deltas, unsigned int deltaCount, const float *color=NULL, void *proxyData=NULL )
        {
            if ( !boneMatrices || !boneCount || boneCount > 128 ) return false;
            return Draw( handle, material, transform, boneMatrices, boneCount, alpha, deltas, deltaCount, color, proxyData );
        }

    private:
        static bool DrawSoftware( UploadedMesh *mesh, IMaterial *material, const float *transform,
                           const float *bones, unsigned int boneCount, float alpha, const StudioMeshVertexDelta *deltas, unsigned int deltaCount, const float *color, void *proxyData )
        {
            if ( !bones || !boneCount ) return false;
            std::vector<StudioMeshVertex> transformed=mesh->sourceVertices;
            for ( size_t i=0; i<transformed.size(); ++i )
            {
                StudioMeshVertex &v=transformed[i]; const StudioMeshVertex &src=mesh->sourceVertices[i];
                StudioVertexView::Vertex morphed=src.vertex;
                float tangent[4]; std::memcpy(tangent,src.tangent,sizeof(tangent));
                if (deltas && src.meshVertex<deltaCount)
                {
                    for(int j=0;j<3;++j) { morphed.position[j]+=deltas[src.meshVertex].position[j]; morphed.normal[j]+=deltas[src.meshVertex].normal[j]; tangent[j]+=deltas[src.meshVertex].normal[j]; }
                    float normalLength=0, tangentLength=0;
                    for(int j=0;j<3;++j) { normalLength+=morphed.normal[j]*morphed.normal[j]; tangentLength+=tangent[j]*tangent[j]; }
                    if(normalLength>0) { normalLength=std::sqrt(normalLength); for(int j=0;j<3;++j) morphed.normal[j]/=normalLength; }
                    if(tangentLength>0) { tangentLength=std::sqrt(tangentLength); for(int j=0;j<3;++j) tangent[j]/=tangentLength; }
                }
                if (!Studio44Transform::SkinVertex(morphed,tangent,bones,boneCount,
                    v.vertex.position,v.vertex.normal,v.tangent)) return false;
            }
            float matrix[4][4]; Studio44Transform::ToMaterial(transform,NULL,matrix);
            mesh->materials->MatrixMode(MATERIAL_MODEL); mesh->materials->PushMatrix(); mesh->materials->LoadMatrix(&matrix[0][0]);
            mesh->materials->SetNumBoneWeights(0);
            StudioMeshMaterialState<IMaterial> materialState(material,alpha,color);
            mesh->materials->Bind(material,proxyData);
            IMesh *dynamic=mesh->materials->GetDynamicMesh(false,0,0,material);
            if (!dynamic) { mesh->materials->MatrixMode(MATERIAL_MODEL); mesh->materials->PopMatrix(); return false; }
            CMeshBuilder builder; builder.Begin(dynamic,MATERIAL_HETEROGENOUS,static_cast<int>(transformed.size()),static_cast<int>(mesh->sourceIndices.size()));
            for(size_t i=0;i<transformed.size();++i)
            {
                const StudioMeshVertex &v=transformed[i];
                builder.Position3fv(v.vertex.position); builder.Normal3fv(v.vertex.normal); builder.TexCoord2fv(0,v.vertex.texcoord);
                if (material->NeedsTangentSpace()) builder.UserData(v.tangent);
                builder.Color4ub(255,255,255,255); builder.AdvanceVertex();
            }
            for(size_t i=0;i<mesh->sourceIndices.size();++i) { builder.Index(mesh->sourceIndices[i]); builder.AdvanceIndex(); }
            builder.End();
            for(size_t i=0;i<mesh->strips.size();++i)
            {
                const StudioMeshStrip &strip=mesh->strips[i].strip;
                dynamic->SetPrimitiveType(strip.flags & 2 ? MATERIAL_TRIANGLE_STRIP : MATERIAL_TRIANGLES);
                dynamic->SetColorMesh(NULL); dynamic->Draw(strip.indexOffset,strip.indexCount);
            }
            mesh->materials->MatrixMode(MATERIAL_MODEL); mesh->materials->PopMatrix();
            return true;
        }

        static bool Draw( void *handle, IMaterial *material, const float *transform,
                   const float *bones, unsigned int boneCount, float alpha, const StudioMeshVertexDelta *deltas, unsigned int deltaCount, const float *color, void *proxyData=NULL )
        {
            UploadedMesh *mesh = static_cast<UploadedMesh *>( handle );
            if ( !mesh || !material || !transform ) return false;
            bool found=false;
            IMaterialVar *flags=mesh->extendedPalette ? material->FindVar("$flags2",&found,false) : NULL;
            const bool supportsExtended=found && flags && (flags->GetIntValue() & MATERIAL_VAR2_EXTENDED_STUDIO_PALETTE);
            if ( StudioMeshSelection::RequiresSoftware(mesh->software,mesh->extendedPalette,supportsExtended) )
                return DrawSoftware( mesh, material, transform, bones, boneCount, alpha, deltas, deltaCount, color, proxyData );
            if ( deltas ) return false;
            // Validate before changing the material-system matrix stacks.
            for ( size_t i=0; i<mesh->strips.size(); ++i )
                for ( size_t j=0; j<mesh->strips[i].states.size(); ++j )
                {
                    const BoneState &state=mesh->strips[i].states[j];
                    if ( state.bone < 0 ) break;
                    if ( bones ? static_cast<unsigned int>(state.bone) >= boneCount : state.bone != 0 ) return false;
                }
            float matrix[4][4];
            Studio44Transform::ToMaterial( transform, NULL, matrix );
            bool pushed[NUM_MODEL_TRANSFORMS] = {};
            mesh->materials->MatrixMode( MATERIAL_MODEL );
            mesh->materials->PushMatrix();
            mesh->materials->LoadMatrix( &matrix[0][0] );
            StudioMeshMaterialState<IMaterial> materialState(material,alpha,color);
            mesh->materials->Bind( material, proxyData );
            for ( size_t i = 0; i < mesh->strips.size(); ++i )
            {
                const StripData &data = mesh->strips[i];
                mesh->materials->SetNumBoneWeights( data.strip.boneCount );
                for ( size_t j = 0; j < data.states.size(); ++j )
                {
                    const BoneState &state = data.states[j];
                    if ( state.bone < 0 ) break;
                    mesh->materials->MatrixMode( MATERIAL_MODEL_MATRIX( state.hardware ) );
                    if ( state.hardware && !pushed[state.hardware] )
                    { mesh->materials->PushMatrix(); pushed[state.hardware] = true; }
                    float boneMatrix[4][4];
                    Studio44Transform::ToMaterial( transform, bones ? bones + static_cast<size_t>(state.bone) * 12 : NULL, boneMatrix );
                    mesh->materials->LoadMatrix( &boneMatrix[0][0] );
                }
                mesh->mesh->SetPrimitiveType( data.strip.flags & 2 ? MATERIAL_TRIANGLE_STRIP : MATERIAL_TRIANGLES );
                mesh->mesh->SetColorMesh( NULL );
                mesh->mesh->Draw( data.strip.indexOffset, data.strip.indexCount );
            }
            for ( int i = NUM_MODEL_TRANSFORMS - 1; i > 0; --i )
                if ( pushed[i] ) { mesh->materials->MatrixMode( MATERIAL_MODEL_MATRIX( i ) ); mesh->materials->PopMatrix(); }
            mesh->materials->SetNumBoneWeights( 0 );
            mesh->materials->MatrixMode( MATERIAL_MODEL );
            mesh->materials->PopMatrix();
            return true;
        }
    };
}

// Owns mesh handles and their material references in the renderer module.
class StudioMeshCollection : public IStudioMeshCollection
{
public:
    StudioMeshCollection( IMaterialSystem *materials, IStudioRender038 *renderer, StudioMeshMaterialResolver resolver ) : m_materials( materials ), m_renderer( renderer ), m_resolver( resolver ) {}
    ~StudioMeshCollection() { Clear(); }
    virtual bool Add( IMaterial *const *materials, unsigned int materialCount, const IStudioMeshSource &source,
                      unsigned int body, unsigned int model, unsigned int mesh, unsigned int lod, bool software )
    {
        if ( !materials || !materialCount || !materials[0] ) return false;
        void *handle = StudioMeshImplementation::Create( m_materials, materials[0], source, software );
        if ( !handle ) return false;
        Entry entry;
        entry.handle = handle; entry.body = body; entry.model = model; entry.mesh = mesh; entry.lod = lod; entry.software = software;
        entry.materials.assign( materials, materials + materialCount );
        for ( size_t i = 0; i < entry.materials.size(); ++i )
            if ( entry.materials[i] ) entry.materials[i]->IncrementReferenceCount();
        m_entries.push_back( entry );
        return true;
    }
    virtual bool AddModelGroup( IMaterial *const *materials, unsigned int materialCount,
                               const IStudioMeshSource &source, unsigned int body, unsigned int model,
                               unsigned int mesh, unsigned int lod, bool hasHardwareData, bool hasFlex,
                               bool allowSoftware, bool &skipped )
    {
        const StudioMeshSelection::SkinningMode mode=StudioMeshSelection::Skinning(hasHardwareData,hasFlex,allowSoftware);
        skipped=(mode==StudioMeshSelection::SKIP_SOFTWARE);
        if (skipped) return true;
        return Add(materials,materialCount,source,body,model,mesh,lod,mode==StudioMeshSelection::SOFTWARE);
    }
    virtual bool ResolveModelMaterials( const StudioMaterialView &view, const char *const *names,
                                        unsigned int count, unsigned int lod, IMaterial **out ) const
    {
        if (!m_renderer) return false;
        return StudioMeshMaterials::ResolveVariants(names,count,out,[&](const char *name) -> IMaterial * {
            bool found=false;
            IMaterial *material=m_renderer->FindModelMaterial(view,name,true,&found);
            if (!found || !material)
            {
                Warning("mdl44_upload: material %s was not found for LOD %u\n",name,lod);
                material=NULL;
            }
            return material;
        });
    }
    void Swap( StudioMeshCollection &other )
    {
        m_entries.swap(other.m_entries);
        m_bodyParts.swap(other.m_bodyParts);
        m_lodSwitches.swap(other.m_lodSwitches);
    }
    virtual bool LoadModel( IStudioMeshModelSource &source, bool allowSoftware, unsigned int &skipped )
    {
        StudioMeshCollection candidate(m_materials,m_renderer,m_resolver);
        return StudioMeshModelLoad::Replace(*this,candidate,skipped,[&](StudioMeshCollection &target,unsigned int &count) {
            return StudioMeshModelLoad::Load<StudioMeshCollection,IMaterial>(source,target,allowSoftware,count);
        });
    }
    virtual bool LoadModelWithReplacements( IStudioMeshModelSource2 &source, bool allowSoftware, unsigned int &skipped )
    {
        StudioMeshCollection candidate(m_materials,m_renderer,m_resolver);
        return StudioMeshModelLoad::Replace(*this,candidate,skipped,[&](StudioMeshCollection &target,unsigned int &count) {
            return StudioMeshModelLoad::LoadWithReplacements<StudioMeshCollection,IMaterial>(source,target,allowSoftware,count);
        });
    }
    virtual bool LoadModelWithLods( IStudioMeshModelSource3 &source, bool allowSoftware, unsigned int &skipped )
    {
        StudioMeshCollection candidate(m_materials,m_renderer,m_resolver);
        return StudioMeshModelLoad::Replace(*this,candidate,skipped,[&](StudioMeshCollection &target,unsigned int &count) {
            unsigned int bodies,skins,lods;
            if (!source.Counts(bodies,skins,lods) || !lods) return false;
            std::vector<float> switches(lods);
            for (unsigned int i=0;i<lods;++i)
                if (!source.LodSwitchPoint(i,switches[i]) || !std::isfinite(switches[i])) return false;
            if (!StudioMeshModelLoad::LoadWithReplacements<StudioMeshCollection,IMaterial>(source,target,allowSoftware,count)) return false;
            target.m_lodSwitches.swap(switches); return true;
        });
    }
    virtual bool LoadModelWithGroupCounts( IStudioMeshModelSource4 &source, bool allowSoftware, unsigned int &skipped )
    {
        StudioMeshCollection candidate(m_materials,m_renderer,m_resolver);
        return StudioMeshModelLoad::Replace(*this,candidate,skipped,[&](StudioMeshCollection &target,unsigned int &count) {
            unsigned int bodies,skins,lods;
            if (!source.Counts(bodies,skins,lods) || !lods) return false;
            std::vector<float> switches(lods);
            for (unsigned int i=0;i<lods;++i)
                if (!source.LodSwitchPoint(i,switches[i]) || !std::isfinite(switches[i])) return false;
            if (!StudioMeshModelLoad::LoadWithReplacements<StudioMeshCollection,IMaterial>(source,target,allowSoftware,count,&source)) return false;
            target.m_lodSwitches.swap(switches); return true;
        });
    }
    virtual bool LoadModelWithNativeGroups( IStudioMeshModelSource5 &source, bool allowSoftware, unsigned int &skipped )
    {
        StudioMeshCollection candidate(m_materials,m_renderer,m_resolver);
        return StudioMeshModelLoad::Replace(*this,candidate,skipped,[&](StudioMeshCollection &target,unsigned int &count) {
            unsigned int bodies,skins,lods;
            if (!source.Counts(bodies,skins,lods) || !lods) return false;
            std::vector<float> switches(lods);
            for (unsigned int i=0;i<lods;++i)
                if (!source.LodSwitchPoint(i,switches[i]) || !std::isfinite(switches[i])) return false;
            if (!StudioMeshModelLoad::LoadWithReplacements<StudioMeshCollection,IMaterial>(source,target,allowSoftware,count,&source,&source)) return false;
            target.m_lodSwitches.swap(switches); return true;
        });
    }
    virtual bool LoadStudioGeometry( IStudioGeometrySource &source, bool allowSoftware, unsigned int &skipped )
    {
        StudioMeshCollection candidate(m_materials,m_renderer,m_resolver);
        return StudioMeshModelLoad::Replace(*this,candidate,skipped,[&](StudioMeshCollection &target,unsigned int &count) {
            unsigned int bodies,skins,lods;
            if (!source.Counts(bodies,skins,lods) || !lods) return false;
            std::vector<float> switches(lods);
            for (unsigned int i=0;i<lods;++i)
                if (!source.LodSwitchPoint(i,switches[i]) || !std::isfinite(switches[i])) return false;
            if (!StudioMeshModelLoad::LoadGeometry<StudioMeshCollection,IMaterial>(source,target,allowSoftware,count)) return false;
            target.m_lodSwitches.swap(switches); return true;
        });
    }
    virtual bool LoadStudioGeometryData( const StudioGeometryDataView &data, bool allowSoftware, unsigned int &skipped )
    {
        StudioGeometryDataSource source(data);
        return LoadStudioGeometry(source,allowSoftware,skipped);
    }
    virtual unsigned int LodCount() const { return static_cast<unsigned int>(m_lodSwitches.size()); }
    virtual bool LodSwitchPoint( unsigned int lod, float &out ) const
    { if (lod>=m_lodSwitches.size()) return false; out=m_lodSwitches[lod]; return true; }
    virtual bool LodForPixelWidth( float pixels, unsigned int &lod, float &metric ) const
    { return !m_lodSwitches.empty() && StudioMeshLod::Select(&m_lodSwitches[0],LodCount(),pixels,lod,metric); }
    virtual void Clear()
    {
        for ( size_t i = 0; i < m_entries.size(); ++i )
        {
            StudioMeshImplementation::DestroyMesh( m_entries[i].handle );
            for ( size_t j = 0; j < m_entries[i].materials.size(); ++j )
                if ( m_entries[i].materials[j] ) m_entries[i].materials[j]->DecrementReferenceCount();
        }
        m_entries.clear();
        m_bodyParts.clear();
        m_lodSwitches.clear();
    }
    virtual unsigned int Count() const { return static_cast<unsigned int>(m_entries.size()); }
    virtual bool Get( unsigned int index, StudioMeshGroupInfo &out ) const
    {
        if ( index >= m_entries.size() ) return false;
        const Entry &entry = m_entries[index];
        out.handle=entry.handle; out.body=entry.body; out.model=entry.model; out.mesh=entry.mesh; out.lod=entry.lod;
        out.materials=entry.materials.empty() ? NULL : &entry.materials[0];
        out.materialCount=static_cast<unsigned int>(entry.materials.size()); out.software=entry.software;
        return true;
    }
    virtual void ClearBodyParts() { m_bodyParts.clear(); }
    virtual bool AddBodyPart( int base, unsigned int modelCount )
    {
        if ( base <= 0 || !modelCount ) return false;
        BodyPart part = { base, modelCount }; m_bodyParts.push_back(part); return true;
    }
    virtual bool Select( unsigned int index, int body, unsigned int skin, unsigned int lod,
                         StudioMeshGroupInfo &out, IMaterial *&material ) const
    {
        if ( index >= m_entries.size() ) return false;
        const Entry &entry=m_entries[index];
        if ( entry.lod != lod || entry.body >= m_bodyParts.size() ) return false;
        const BodyPart &part=m_bodyParts[entry.body];
        if ( !StudioMeshSelection::Selected(body,part.base,part.modelCount,entry.model) ) return false;
        material=StudioMeshSelection::Skin(entry.materials.empty() ? NULL : &entry.materials[0], static_cast<unsigned int>(entry.materials.size()), skin);
        return material && Get(index,out);
    }
    virtual bool HasSkin( unsigned int skin, int body ) const
    { return HasSkinAtLod(skin,body,0); }
    virtual bool HasSkinAtLod( unsigned int skin, int body, unsigned int lod ) const
    {
        bool found=false;
        for (size_t i=0;i<m_entries.size();++i)
        {
            const Entry &entry=m_entries[i];
            if ( entry.lod != lod || entry.body >= m_bodyParts.size() ) continue;
            const BodyPart &part=m_bodyParts[entry.body];
            if ( !StudioMeshSelection::Selected(body,part.base,part.modelCount,entry.model) ) continue;
            found=true;
            if ( !StudioMeshSelection::Skin(entry.materials.empty() ? NULL : &entry.materials[0],static_cast<unsigned int>(entry.materials.size()),skin) ) return false;
        }
        return found;
    }
    virtual bool HasPass( unsigned int skin, bool translucent ) const
    { return HasPassWithProxy(skin,0,translucent,NULL); }
    virtual bool HasPassWithProxy( unsigned int skin, int body, bool translucent, void *proxyData ) const
    {
        for (size_t i=0;i<m_entries.size();++i)
        {
            const Entry &entry=m_entries[i];
            if (entry.body>=m_bodyParts.size()) continue;
            const BodyPart &part=m_bodyParts[entry.body];
            if (!StudioMeshSelection::Selected(body,part.base,part.modelCount,entry.model)) continue;
            IMaterial *material=StudioMeshSelection::Skin(entry.materials.empty() ? NULL : &entry.materials[0],static_cast<unsigned int>(entry.materials.size()),skin);
            const bool shadowLod=!m_lodSwitches.empty() && entry.lod==m_lodSwitches.size()-1 && m_lodSwitches.back()<0;
            if (shadowLod || !material) continue;
            const bool isTranslucent=proxyData && m_materials ?
                StudioMaterialPass::IsTranslucent(material,[&](IMaterial *m) { m_materials->Bind(m,proxyData); }) :
                material->IsTranslucent();
            if (isTranslucent==translucent) return true;
        }
        return false;
    }
    virtual bool Draw( const float *transform, unsigned int skin, float alpha, StudioMeshDrawPass pass, int body ) const
    { return DrawAtLod(transform,skin,alpha,pass,body,0); }
    virtual bool DrawAtLod( const float *transform, unsigned int skin, float alpha, StudioMeshDrawPass pass, int body, unsigned int lod ) const
    { return DrawAtLodWithState(transform,skin,alpha,NULL,pass,body,lod); }
    bool DrawAtLodWithState( const float *transform, unsigned int skin, float alpha, const float *color, StudioMeshDrawPass pass, int body, unsigned int lod, void *proxyData=NULL ) const
    {
        if ( !transform || pass < STUDIO_MESH_ALL || pass > STUDIO_MESH_TRANSLUCENT ) return false;
        bool drawn=false, present=false, attempted=false;
        for (unsigned int stage=0;stage<StudioMeshPass::StageCount(pass);++stage)
        for (unsigned int i=0;i<Count();++i)
        {
            StudioMeshGroupInfo entry; IMaterial *material=NULL;
            if ( !Select(i,body,skin,lod,entry,material) ) continue;
            present=true;
            IMaterial *effective=m_resolver(m_renderer,material,false);
            const bool translucent=StudioMaterialPass::IsTranslucent(effective,[&](IMaterial *m) { m_materials->Bind(m,proxyData); });
            if ( StudioMeshPass::Matches(StudioMeshPass::Stage(pass,stage),translucent) )
            {
                attempted=true;
                effective=m_resolver(m_renderer,material,true);
                drawn=StudioMeshImplementation::DrawMesh(entry.handle,effective,transform,alpha,color,proxyData) || drawn;
            }
        }
        return StudioMeshPass::Handled(present,attempted,drawn);
    }
    virtual bool DrawSkinned( const float *transform, unsigned int skin, const float *bones,
                              unsigned int boneCount, int body, IStudioMeshDrawCallback *callback ) const
    {
        if ( !transform || !bones || !boneCount || boneCount > 128 ) return false;
        bool drawn=false;
        for ( unsigned int i=0; i<Count(); ++i )
        {
            StudioMeshGroupInfo entry; IMaterial *material=NULL;
            if ( !Select(i,body,skin,0,entry,material) ) continue;
            material=m_resolver(m_renderer,material,true);
            const StudioMeshVertexDelta *deltas=NULL; unsigned int deltaCount=0;
            if ( callback && !callback->Prepare(entry,material,deltas,deltaCount) ) return false;
            if ( !StudioMeshImplementation::DrawSkinnedMesh(entry.handle,material,transform,bones,boneCount,1.0f,deltas,deltaCount) ) return false;
            drawn=true;
        }
        return drawn;
    }
    virtual bool DrawSkinnedFlex( const float *transform, unsigned int skin, const float *bones,
                                  unsigned int boneCount, int body, IStudioMeshFlexCallback *callback ) const
    {
        if ( !transform || !bones || !boneCount || boneCount > 128 ) return false;
        bool drawn=false;
        std::vector<StudioMeshVertexDelta> deltas;
        for ( unsigned int i=0; i<Count(); ++i )
        {
            StudioMeshGroupInfo entry; IMaterial *material=NULL;
            if ( !Select(i,body,skin,0,entry,material) ) continue;
            material=m_resolver(m_renderer,material,true);
            const IStudioMeshFlexSource *flex=NULL;
            if ( callback && !callback->Prepare(entry,material,flex) ) return false;
            deltas.clear();
            if ( flex && !StudioMeshFlexBlend::Build(*flex,deltas) ) return false;
            if ( !StudioMeshImplementation::DrawSkinnedMesh(entry.handle,material,transform,bones,boneCount,1.0f,
                    deltas.empty() ? NULL : &deltas[0], static_cast<unsigned int>(deltas.size())) ) return false;
            drawn=true;
        }
        return drawn;
    }
    virtual bool DrawSkinnedFace( const float *transform, unsigned int skin, const float *bones,
                                  unsigned int boneCount, int body, IStudioMeshFaceCallback *callback ) const
    { return DrawSkinnedFaceAtLod(transform,skin,bones,boneCount,body,callback,0); }
    virtual bool DrawSkinnedFaceAtLod( const float *transform, unsigned int skin, const float *bones,
                                       unsigned int boneCount, int body, IStudioMeshFaceCallback *callback, unsigned int lod ) const
    { return DrawSkinnedFaceAtLodWithState(transform,skin,bones,boneCount,body,callback,lod,1.0f,NULL,STUDIO_MESH_ALL); }
    bool DrawSkinnedFaceAtLodWithState( const float *transform, unsigned int skin, const float *bones,
                                       unsigned int boneCount, int body, IStudioMeshFaceCallback *callback, unsigned int lod,
                                       float alpha, const float *color, StudioMeshDrawPass pass, void *proxyData=NULL ) const
    {
        if ( !transform || !bones || !boneCount || boneCount > 128 || pass<STUDIO_MESH_ALL || pass>STUDIO_MESH_TRANSLUCENT ) return false;
        bool drawn=false, present=false, attempted=false;
        std::vector<StudioMeshVertexDelta> deltas;
        for ( unsigned int stage=0;stage<StudioMeshPass::StageCount(pass);++stage )
        for ( unsigned int i=0; i<Count(); ++i )
        {
            StudioMeshGroupInfo entry; IMaterial *material=NULL;
            if ( !Select(i,body,skin,lod,entry,material) ) continue;
            present=true;
            IMaterial *effective=m_resolver(m_renderer,material,false);
            const bool translucent=StudioMaterialPass::IsTranslucent(effective,[&](IMaterial *m) { m_materials->Bind(m,proxyData); });
            if (!StudioMeshPass::Matches(StudioMeshPass::Stage(pass,stage),translucent)) continue;
            attempted=true;
            material=m_resolver(m_renderer,material,true);
            const IStudioMeshFlexSource *flex=NULL; StudioMeshFace face={};
            if ( callback && !callback->Prepare(entry,flex,face) ) return false;
            StudioMeshFaceApply::Apply(material,face);
            deltas.clear();
            if ( flex && !StudioMeshFlexBlend::Build(*flex,deltas) ) return false;
            if ( !StudioMeshImplementation::DrawSkinnedMesh(entry.handle,material,transform,bones,boneCount,alpha,
                    deltas.empty() ? NULL : &deltas[0], static_cast<unsigned int>(deltas.size()),color,proxyData) ) return false;
            drawn=true;
        }
        return StudioMeshPass::Handled(present,attempted,drawn);
    }
    virtual bool DrawModelWithLod( const float *transform, unsigned int skin, float alpha, StudioMeshDrawPass pass,
        int body, float pixels, int forcedLod, unsigned int &selected, float &metric ) const
    {
        selected=StudioMeshLodChoice::Select(*this,pixels,forcedLod,skin,body,metric);
        return DrawAtLod(transform,skin,alpha,pass,body,selected);
    }
    virtual bool DrawSkinnedModelWithLod( const float *transform, unsigned int skin, const float *bones,
        unsigned int boneCount, int body, IStudioMeshFaceCallback *callback, float pixels,
        int forcedLod, unsigned int &selected, float &metric ) const
    {
        selected=StudioMeshLodChoice::Select(*this,pixels,forcedLod,skin,body,metric);
        return DrawSkinnedFaceAtLod(transform,skin,bones,boneCount,body,callback,selected);
    }
    virtual bool DrawModelWithRenderState( const float *transform, unsigned int skin, float alpha, const float *color,
        StudioMeshDrawPass pass, int body, float pixels, int forcedLod, unsigned int &selected, float &metric ) const
    {
        selected=StudioMeshLodChoice::Select(*this,pixels,forcedLod,skin,body,metric);
        return DrawAtLodWithState(transform,skin,alpha,color,pass,body,selected);
    }
    virtual bool DrawSkinnedModelWithRenderState( const float *transform, unsigned int skin, const float *bones,
        unsigned int boneCount, int body, IStudioMeshFaceCallback *callback, float alpha, const float *color,
        float pixels, int forcedLod, unsigned int &selected, float &metric ) const
    {
        selected=StudioMeshLodChoice::Select(*this,pixels,forcedLod,skin,body,metric);
        return DrawSkinnedFaceAtLodWithState(transform,skin,bones,boneCount,body,callback,selected,alpha,color,STUDIO_MESH_ALL);
    }
    virtual bool DrawSkinnedModelWithPass( const float *transform, unsigned int skin, const float *bones,
        unsigned int boneCount, int body, IStudioMeshFaceCallback *callback, float alpha, const float *color,
        StudioMeshDrawPass pass, float pixels, int forcedLod, unsigned int &selected, float &metric ) const
    {
        selected=StudioMeshLodChoice::Select(*this,pixels,forcedLod,skin,body,metric);
        return DrawSkinnedFaceAtLodWithState(transform,skin,bones,boneCount,body,callback,selected,alpha,color,pass);
    }
    virtual bool DrawSkinnedModelWithProxy( const float *transform, unsigned int skin, const float *bones,
        unsigned int boneCount, int body, IStudioMeshFaceCallback *callback, float alpha, const float *color,
        StudioMeshDrawPass pass, float pixels, int forcedLod, unsigned int &selected, float &metric, void *proxyData ) const
    {
        selected=StudioMeshLodChoice::Select(*this,pixels,forcedLod,skin,body,metric);
        return DrawSkinnedFaceAtLodWithState(transform,skin,bones,boneCount,body,callback,selected,alpha,color,pass,proxyData);
    }
    virtual bool DrawSkinnedFaceAtLodWithProxy( const float *transform, unsigned int skin, const float *bones,
        unsigned int boneCount, int body, IStudioMeshFaceCallback *callback, unsigned int lod, void *proxyData ) const
    { return DrawSkinnedFaceAtLodWithState(transform,skin,bones,boneCount,body,callback,lod,1.0f,NULL,STUDIO_MESH_ALL,proxyData); }
    virtual bool DrawModelWithProxy( const float *transform, unsigned int skin, float alpha, const float *color,
        StudioMeshDrawPass pass, int body, float pixels, int forcedLod, unsigned int &selected, float &metric, void *proxyData ) const
    {
        selected=StudioMeshLodChoice::Select(*this,pixels,forcedLod,skin,body,metric);
        return DrawAtLodWithState(transform,skin,alpha,color,pass,body,selected,proxyData);
    }
    virtual bool DrawAtLodWithProxy( const float *transform, unsigned int skin, float alpha, StudioMeshDrawPass pass,
        int body, unsigned int lod, void *proxyData ) const
    { return DrawAtLodWithState(transform,skin,alpha,NULL,pass,body,lod,proxyData); }
private:
    struct BodyPart { int base; unsigned int modelCount; };
    struct Entry
    {
        void *handle;
        unsigned int body, model, mesh, lod;
        std::vector<IMaterial *> materials;
        bool software;
    };
    IMaterialSystem *m_materials;
    IStudioRender038 *m_renderer;
    StudioMeshMaterialResolver m_resolver;
    std::vector<Entry> m_entries;
    std::vector<BodyPart> m_bodyParts;
    std::vector<float> m_lodSwitches;
};

IStudioMeshCollection *StudioMeshCollectionCreate( IMaterialSystem *materials, IStudioRender038 *renderer, StudioMeshMaterialResolver resolver )
{ return materials && renderer && resolver ? new StudioMeshCollection( materials, renderer, resolver ) : NULL; }

void StudioMeshCollectionDestroy( IStudioMeshCollection *collection )
{ delete static_cast<StudioMeshCollection *>( collection ); }

// Mesh operations owned by the shared StudioRender implementation.
void *StudioMeshBackendCreate( IMaterialSystem *materials, IMaterial *material, const IStudioMeshSource &source, bool software )
{
    return StudioMeshImplementation::Create( materials, material, source, software );
}

void StudioMeshBackendDestroy( void *handle )
{ StudioMeshImplementation::DestroyMesh( handle ); }

bool StudioMeshBackendDraw( void *handle, IMaterial *material, const float *transform, float alpha )
{ return StudioMeshImplementation::DrawMesh( handle, material, transform, alpha ); }

bool StudioMeshBackendDrawSkinned( void *handle, IMaterial *material, const float *transform,
    const float *boneMatrices, unsigned int boneCount, float alpha,
    const StudioMeshVertexDelta *deltas, unsigned int deltaCount )
{ return StudioMeshImplementation::DrawSkinnedMesh( handle, material, transform, boneMatrices, boneCount, alpha, deltas, deltaCount ); }
