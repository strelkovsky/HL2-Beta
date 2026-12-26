// Studio model decal geometry. The result owns its vertices and does not
// borrow the model cache or the VTX source used during construction.
#ifndef STUDIO_NATIVE_DECAL_H
#define STUDIO_NATIVE_DECAL_H
#include "studio_mesh_source.h"
#include "studio_decal_projection.h"
#include "studio_decal_triangles.h"
#include "studio_decal_clip.h"
#include "studio44_transform.h"
#include <vector>
#include <cmath>

namespace StudioNativeDecal
{
    struct Vertex
    {
        StudioVertexView::Vertex source;
        float uv[2];
        unsigned int meshVertex;
        bool clipped;
    };
    struct Triangle { Vertex vertex[3]; };
    struct RenderVertex { float position[3], normal[3], uv[2]; };

    inline bool TransformVertex(const Vertex &stored,const StudioMeshVertexDelta *delta,
                                const float *bones,unsigned int boneCount,RenderVertex &out)
    {
        StudioVertexView::Vertex source=stored.source;
        if(delta && !stored.clipped) for(int axis=0;axis<3;++axis)
        { source.position[axis]+=delta->position[axis]; source.normal[axis]+=delta->normal[axis]; }
        const float tangent[4]={1,0,0,1}; float transformedTangent[4]; RenderVertex result;
        if(!Studio44Transform::SkinVertex(source,tangent,bones,boneCount,result.position,result.normal,transformedTangent)) return false;
        // Flex deltas and bone blending do not preserve unit length. Keep
        // the mesh normal and the decal's offset independent of that scale.
        const double x=result.normal[0], y=result.normal[1], z=result.normal[2];
        const double length=std::sqrt(x*x+y*y+z*z);
        if(length>0.0) for(int axis=0;axis<3;++axis)
            result.normal[axis]=static_cast<float>(result.normal[axis]/length);
        if(boneCount>1) for(int axis=0;axis<3;++axis) result.position[axis]+=0.1f*result.normal[axis];
        result.uv[0]=stored.uv[0]; result.uv[1]=stored.uv[1]; out=result; return true;
    }
    struct Group
    {
        unsigned int body, model, mesh, lod, group;
        unsigned int bodyBase, bodyModelCount;
        std::vector<Triangle> triangles;
    };

    // A body change in one part must not hide decals on unrelated parts.
    inline bool MatchesBodyAndLod(const Group &group,int body,unsigned int lod)
    {
        return body>=0 && group.lod==lod && group.bodyBase && group.bodyModelCount &&
            (static_cast<unsigned int>(body)/group.bodyBase)%group.bodyModelCount==group.model;
    }

    inline Vertex Intersect(const Vertex &a,const Vertex &b,int axis,float edge)
    {
        const float t=(edge-a.uv[axis])/(b.uv[axis]-a.uv[axis]);
        Vertex out=a; out.clipped=true;
        for(int i=0;i<3;++i)
        {
            out.source.position[i]=a.source.position[i]+t*(b.source.position[i]-a.source.position[i]);
            out.source.normal[i]=a.source.normal[i]+t*(b.source.normal[i]-a.source.normal[i]);
        }
        const float length=std::sqrt(out.source.normal[0]*out.source.normal[0]+out.source.normal[1]*out.source.normal[1]+out.source.normal[2]*out.source.normal[2]);
        if (length>0) for(int i=0;i<3;++i) out.source.normal[i]/=length;
        for(int i=0;i<2;++i) out.uv[i]=a.uv[i]+t*(b.uv[i]-a.uv[i]);
        out.uv[axis]=edge;
        return out;
    }

    // Clip only to decide coverage for skinned triangles, retaining original
    // bone weights as in SE2007. Single-bone vertices may be interpolated.
    inline unsigned int ClipPolygon(const Vertex input[3],Vertex result[8])
    {
        Vertex a[8],b[8]; for(int i=0;i<3;++i) a[i]=input[i];
        unsigned int count=3;
        for(int plane=0;plane<4 && count;++plane)
        {
            const int axis=plane/2; const float edge=(plane&1) ? 1.0f : 0.0f;
            unsigned int n=0; Vertex previous=a[count-1];
            bool prevInside=(plane&1) ? previous.uv[axis]<=edge : previous.uv[axis]>=edge;
            for(unsigned int i=0;i<count;++i)
            {
                const Vertex current=a[i];
                const bool inside=(plane&1) ? current.uv[axis]<=edge : current.uv[axis]>=edge;
                if(inside!=prevInside) { if(n>=8) return 0; b[n++]=Intersect(previous,current,axis,edge); }
                if(inside) { if(n>=8) return 0; b[n++]=current; }
                previous=current; prevInside=inside;
            }
            count=n; for(unsigned int i=0;i<count;++i) a[i]=b[i];
        }
        for(unsigned int i=0;i<count;++i) result[i]=a[i];
        return count;
    }

    inline bool BuildGroup(const IStudioMeshSource &source,const float *poseToDecal,
                           unsigned int boneCount,float radius,bool noPokeThru,
                           bool singleBone,std::vector<Triangle> &out)
    {
        std::vector<Triangle> result;
        for(unsigned int s=0;s<source.StripCount();++s)
        {
            StudioMeshStrip strip={};
            if(!source.Strip(s,strip) || strip.indexOffset>source.IndexCount() ||
               strip.indexCount>source.IndexCount()-strip.indexOffset) return false;
            size_t count=0;
            if(!StudioDecalTriangles::Count(strip.indexCount,(strip.flags&2)!=0,count)) return false;
            for(size_t t=0;t<count;++t)
            {
                size_t positions[3]; Triangle triangle={}; int flags[3]; bool facing=true,validArea=false;
                if(!StudioDecalTriangles::Positions(strip.indexOffset,strip.indexCount,(strip.flags&2)!=0,t,positions)) return false;
                for(int i=0;i<3;++i)
                {
                    uint16_t index; StudioMeshVertex vertex={}; StudioDecalProjection::Result projected;
                    if(positions[i]>=source.IndexCount() || !source.Index(static_cast<unsigned int>(positions[i]),index) ||
                       index>=source.VertexCount() || !source.Vertex(index,vertex) ||
                       !StudioDecalProjection::Project(vertex.vertex,poseToDecal,boneCount,radius,noPokeThru,projected)) return false;
                    triangle.vertex[i].source=vertex.vertex; triangle.vertex[i].meshVertex=vertex.meshVertex;
                    triangle.vertex[i].uv[0]=projected.uv[0]; triangle.vertex[i].uv[1]=projected.uv[1];
                    flags[i]=StudioDecalClip::Flags(projected.uv[0],projected.uv[1]);
                    facing=facing && projected.frontFacing; validArea=validArea || projected.insideDepth;
                }
                if(!facing || !validArea) continue;
                const StudioDecalClip::Decision decision=StudioDecalClip::Classify(flags[0],flags[1],flags[2],singleBone);
                if(decision==StudioDecalClip::Reject) continue;
                if(decision==StudioDecalClip::Accept) { if(result.size()>=16384) return false; result.push_back(triangle); continue; }
                Vertex clipped[8]; const unsigned int n=ClipPolygon(triangle.vertex,clipped);
                if(n<3) continue;
                if(!singleBone) { if(result.size()>=16384) return false; result.push_back(triangle); continue; }
                for(unsigned int i=1;i+1<n;++i)
                { if(result.size()>=16384) return false; Triangle clippedTri={{clipped[0],clipped[i],clipped[i+1]}}; result.push_back(clippedTri); }
            }
        }
        out.swap(result); return true;
    }
}
#endif
