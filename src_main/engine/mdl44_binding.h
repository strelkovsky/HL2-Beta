// Bind VVD 4 vertex influences to a validated MDL 44 skeleton.
#ifndef ENGINE_MDL44_BINDING_H
#define ENGINE_MDL44_BINDING_H
#include "mdl44_animation.h"
#include "vvd4_native.h"
#include "../public/studio_vertex_view.h"
#include "../game_shared/studio_bone_hierarchy.h"
#include "../game_shared/studio_bone_matrix.h"
#include <cmath>

namespace Mdl44Binding
{
    struct Influence { uint16_t bone; float weight; };
    struct Vertex { unsigned int count; Influence influences[3]; };
    inline bool Bind(const Mdl44Skeleton::Skeleton &skeleton, const Vvd4Native::Vertices &vertices,
                     std::vector<Vertex> &out)
    {
        if (skeleton.bones.empty()) return false;
        std::vector<Vertex> result; result.reserve(vertices.vertices.size());
        for (size_t i = 0; i < vertices.vertices.size(); ++i)
        {
            StudioVertexView::Vertex source;
            if (!StudioVertexView::ReadVvd4(vertices.vertices[i].data, sizeof(vertices.vertices[i].data), source) ||
                !source.boneCount || source.boneCount > 3) return false;
            Vertex bound = {}; bound.count = source.boneCount;
            float total = 0.0f;
            for (unsigned int j = 0; j < source.boneCount; ++j)
            {
                if (source.bones[j] < 0 || static_cast<size_t>(source.bones[j]) >= skeleton.bones.size() ||
                    !std::isfinite(source.weights[j]) || source.weights[j] < 0.0f) return false;
                bound.influences[j].bone = static_cast<uint16_t>(source.bones[j]);
                bound.influences[j].weight = source.weights[j];
                total += source.weights[j];
            }
            if (!std::isfinite(total) || total <= 0.0f) return false;
            result.push_back(bound);
        }
        out.swap(result);
        return true;
    }

    struct Matrix { float m[3][4]; };
    inline Matrix Multiply(const Matrix &a, const Matrix &b)
    {
        Matrix r; StudioBoneMatrix::Concat(a.m,b.m,r.m);
        return r;
    }
    // SE2007 Studio_CalcBoneToBoneTransform: output poseToBone times
    // inverse(input poseToBone). Matrices are rigid, as in MatrixInvert.
    inline bool BoneToBoneMatrices(const float inputMatrix[3][4], const float outputMatrix[3][4], Matrix &out)
    {
        Matrix input, output, inverse={};
        std::memcpy(input.m,inputMatrix,sizeof(input.m));
        std::memcpy(output.m,outputMatrix,sizeof(output.m));
        for(int i=0;i<3;++i) for(int j=0;j<4;++j)
            if(!std::isfinite(input.m[i][j]) || !std::isfinite(output.m[i][j])) return false;
        StudioBoneMatrix::InverseRigid(input.m,inverse.m);
        Matrix result=Multiply(output,inverse);
        for(int i=0;i<3;++i) for(int j=0;j<4;++j) if(!std::isfinite(result.m[i][j])) return false;
        out=result; return true;
    }
    inline bool BoneToBone(const Mdl44Skeleton::Skeleton &skeleton, int inputBone, int outputBone, Matrix &out)
    {
        if (inputBone<0 || outputBone<0 || static_cast<size_t>(inputBone)>=skeleton.bones.size() ||
            static_cast<size_t>(outputBone)>=skeleton.bones.size()) return false;
        Matrix input, output;
        return skeleton.bones[inputBone].poseToBone.Read(input.m) &&
            skeleton.bones[outputBone].poseToBone.Read(output.m) && BoneToBoneMatrices(input.m,output.m,out);
    }
    inline bool TransformAttachmentPosition(const Matrix &transform,const Matrix &attachment,float *position)
    {
        if (!position) return false;
        float result[3];
        for(int i=0;i<3;++i)
        {
            result[i]=transform.m[i][3];
            for(int j=0;j<3;++j) result[i]+=transform.m[i][j]*attachment.m[j][3];
            if(!std::isfinite(result[i])) return false;
        }
        std::memcpy(position,result,sizeof(result)); return true;
    }
    inline bool AttachmentPositionInBoneSpace(const Mdl44Skeleton::Skeleton &skeleton, int inputBone,
                                               int outputBone, const Matrix &attachment, float *position)
    {
        Matrix transform;
        return position && BoneToBone(skeleton,inputBone,outputBone,transform) &&
            TransformAttachmentPosition(transform,attachment,position);
    }
    inline bool LocalMatrix(const Mdl44Animation::LocalPose &pose, Matrix &out)
    {
        float q[4], length=0;
        for(int i=0;i<4;++i) { if(!std::isfinite(pose.rotation[i])) return false; length+=pose.rotation[i]*pose.rotation[i]; }
        if (!std::isfinite(length) || length < 0.000001f) return false;
        length=1.0f/std::sqrt(length); for(int i=0;i<4;++i) q[i]=pose.rotation[i]*length;
        const float x=q[0],y=q[1],z=q[2],w=q[3];
        Matrix r = {};
        r.m[0][0]=1-2*(y*y+z*z); r.m[0][1]=2*(x*y-z*w); r.m[0][2]=2*(x*z+y*w);
        r.m[1][0]=2*(x*y+z*w); r.m[1][1]=1-2*(x*x+z*z); r.m[1][2]=2*(y*z-x*w);
        r.m[2][0]=2*(x*z-y*w); r.m[2][1]=2*(y*z+x*w); r.m[2][2]=1-2*(x*x+y*y);
        for(int i=0;i<3;++i) { if(!std::isfinite(pose.position[i])) return false; r.m[i][3]=pose.position[i]; }
        out=r; return true;
    }
    // Export local poses only after validating the complete array. Normalize
    // rotations exactly as LocalMatrix does for model-space bone matrices.
    inline bool CopyLocalPoses(const std::vector<Mdl44Animation::LocalPose> &pose,
                               float *positions, float *rotations, unsigned int capacity,
                               unsigned int &count)
    {
        if (!positions || !rotations || pose.empty() || pose.size()>capacity) return false;
        for (size_t i=0;i<pose.size();++i)
        {
            Matrix check;
            if (!LocalMatrix(pose[i],check)) return false;
        }
        for (size_t i=0;i<pose.size();++i)
        {
            std::memcpy(positions+i*3,pose[i].position,sizeof(pose[i].position));
            float length=0;
            for(int j=0;j<4;++j) length+=pose[i].rotation[j]*pose[i].rotation[j];
            const float scale=1.0f/std::sqrt(length);
            for(int j=0;j<4;++j) rotations[i*4+j]=pose[i].rotation[j]*scale;
        }
        count=static_cast<unsigned int>(pose.size()); return true;
    }

    // Produces model-space skin matrices: global animated bone * inverse bind.
    inline bool BuildSkinMatrices(const Mdl44Skeleton::Skeleton &skeleton,
                                  const std::vector<Mdl44Animation::LocalPose> &pose,
                                  std::vector<Matrix> &out, std::vector<Matrix> *animatedBones = NULL)
    {
        const size_t count=skeleton.bones.size();
        if (!count || pose.size()!=count) return false;
        std::vector<Matrix> world(count), result(count);
        std::vector<unsigned char> ready(count,0);
        std::vector<int> path(count);
        for(size_t i=0;i<count;++i)
        {
            if (!StudioBoneHierarchy::BuildChain(count,static_cast<int>(i),ready.data(),path.data(),
                [&](int bone) { return skeleton.bones[bone].Parent(); },
                [&](int current,int parent) {
                    Matrix local; if (!LocalMatrix(pose[current],local)) return false;
                    world[current]=parent<0 ? local : Multiply(world[parent],local); return true;
                })) return false;
        }
        for(size_t i=0;i<count;++i)
        {
            Matrix inverse; if (!skeleton.bones[i].poseToBone.Read(inverse.m)) return false;
            for(int r=0;r<3;++r) for(int c=0;c<4;++c) if(!std::isfinite(inverse.m[r][c])) return false;
            result[i]=Multiply(world[i],inverse);
        }
        out.swap(result); if(animatedBones) animatedBones->swap(world); return true;
    }
    // Physical bones arrive in world space. Convert them to model space before
    // multiplying by poseToBone, matching the ordinary StudioRender skin path.
    inline bool BuildSkinMatricesFromWorld(const Mdl44Skeleton::Skeleton &skeleton, const float *modelToWorld,
        const float *worldBones, unsigned int count, std::vector<Matrix> &skin, std::vector<Matrix> &modelBones)
    {
        if (!modelToWorld || !worldBones || count!=skeleton.bones.size() || !count) return false;
        Matrix inverse,root;
        for (int i=0;i<3;++i) for(int j=0;j<4;++j)
            if (!std::isfinite(modelToWorld[i*4+j])) return false;
        std::memcpy(root.m,modelToWorld,sizeof(root.m));
        StudioBoneMatrix::InverseRigid(root.m,inverse.m);
        std::vector<Matrix> result(count), local(count);
        for (unsigned int i=0;i<count;++i)
        {
            Matrix world, bind;
            std::memcpy(world.m,worldBones+i*12,sizeof(world.m));
            if (!skeleton.bones[i].poseToBone.Read(bind.m)) return false;
            for(int r=0;r<3;++r) for(int c=0;c<4;++c)
                if (!std::isfinite(world.m[r][c]) || !std::isfinite(bind.m[r][c])) return false;
            local[i]=Multiply(inverse,world); result[i]=Multiply(local[i],bind);
            for(int r=0;r<3;++r) for(int c=0;c<4;++c)
                if (!std::isfinite(result[i].m[r][c])) return false;
        }
        skin.swap(result); modelBones.swap(local); return true;
    }
    inline bool DeformPosition(const StudioVertexView::Vertex &vertex, const Vertex &binding,
                               const std::vector<Matrix> &matrices, float result[3])
    {
        if (!result || !binding.count || binding.count>3) return false;
        float p[3]={0,0,0}, total=0;
        for(unsigned int i=0;i<binding.count;++i)
        {
            const Influence &influence=binding.influences[i];
            if(influence.bone>=matrices.size() || !std::isfinite(influence.weight) || influence.weight<0) return false;
            total+=influence.weight; const Matrix &m=matrices[influence.bone];
            for(int r=0;r<3;++r)
                p[r]+=influence.weight*(m.m[r][0]*vertex.position[0]+m.m[r][1]*vertex.position[1]+m.m[r][2]*vertex.position[2]+m.m[r][3]);
        }
        if(!std::isfinite(total) || total<=0) return false;
        for(int i=0;i<3;++i) { if(!std::isfinite(p[i])) return false; result[i]=p[i]/total; }
        return true;
    }
}
#endif
