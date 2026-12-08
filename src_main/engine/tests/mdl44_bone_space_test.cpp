// mdl44_bone_space_test <retail model.mdl> [retail strider.mdl]
#include "../studio44_bone_queries.h"
#include "../../game_shared/studio_bone_blend.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <limits>
static bool Near(float a,float b) { return std::fabs(a-b)<0.001f; }
int main(int argc,char **argv)
{
    if(argc!=2 && argc!=3) return 2;
    Mdl44Skeleton::Skeleton synthetic; synthetic.bones=Studio44::BoneTable(NULL,2);
    // A missing source record must not replace an already initialized pose.
    std::vector<Mdl44Animation::LocalPose> preserved(1); preserved[0].position[0]=42;
    assert(!StudioBoneBlend::InitPose(synthetic.bones,preserved));
    assert(preserved.size()==1 && preserved[0].position[0]==42);
    float a[3][4]={{0,-1,0,2},{1,0,0,3},{0,0,1,4}};
    const float b[3][4]={{1,0,0,-5},{0,1,0,6},{0,0,1,7}};
    Studio44::bone_t records[2]={}; records[0].parent=-1; records[1].parent=0;
    synthetic.bones=Studio44::BoneTable(reinterpret_cast<const unsigned char *>(records),2);
    int parent=99;
    synthetic.bones.records=NULL; assert(!Studio44BoneQueries::Parent(synthetic.bones,0,parent) && parent==99);
    synthetic.bones.records=reinterpret_cast<const unsigned char *>(records);
    assert(Studio44BoneQueries::Parent(synthetic.bones,0,parent) && parent==-1);
    assert(Studio44BoneQueries::Parent(synthetic.bones,1,parent) && parent==0);
    assert(!Studio44BoneQueries::Parent(synthetic.bones,2,parent) && parent==0);
    records[1].parent=1; assert(!Studio44BoneQueries::Parent(synthetic.bones,1,parent) && parent==0);
    records[1].parent=0;
    std::memcpy(records[0].poseToBone,a,sizeof(a));
    std::memcpy(records[1].poseToBone,b,sizeof(b));
    Mdl44Binding::Matrix m;
    assert(Mdl44Binding::BoneToBone(synthetic.bones,0,1,m));
    const float expected[3][4]={{0,1,0,-8},{-1,0,0,8},{0,0,1,3}};
    float query[12]={}; assert(Studio44BoneQueries::BoneToBone(synthetic.bones,0,1,query));
    assert(!std::memcmp(query,m.m,sizeof(query)));
    assert(!Studio44BoneQueries::BoneToBone(synthetic.bones,0,1,NULL));
    assert(!Studio44BoneQueries::BoneToBone(synthetic.bones,0,2,query));
    assert(!std::memcmp(query,m.m,sizeof(query)));
    for(int i=0;i<3;++i) for(int j=0;j<4;++j) assert(Near(m.m[i][j],expected[i][j]));
    Mdl44Binding::Matrix attachment={}; attachment.m[0][3]=1; attachment.m[1][3]=2; attachment.m[2][3]=3;
    float point[3]={};
    assert(Mdl44Binding::AttachmentPositionInBoneSpace(synthetic.bones,0,1,attachment,point));
    assert(Near(point[0],-6) && Near(point[1],7) && Near(point[2],6));
    // Physical bone matrices in world coordinates must produce the same skin
    // transforms as model-space matrices, including a rotated model origin.
    const float modelToWorld[12]={0,-1,0,20, 1,0,0,30, 0,0,1,40};
    const float physicalWorld[24]={0,-1,0,18, 1,0,0,31, 0,0,1,43,
                                   0,-1,0,19, 1,0,0,34, 0,0,1,45};
    std::vector<Mdl44Binding::Matrix> skin, modelBones;
    assert(Mdl44Binding::BuildSkinMatricesFromWorld(synthetic.bones,modelToWorld,physicalWorld,2,skin,modelBones));
    assert(Near(modelBones[0].m[0][3],1) && Near(modelBones[0].m[1][3],2) && Near(modelBones[0].m[2][3],3));
    assert(Near(modelBones[1].m[0][3],4) && Near(modelBones[1].m[1][3],1) && Near(modelBones[1].m[2][3],5));
    Mdl44Binding::Matrix reference=Mdl44Binding::Multiply(modelBones[0],Mdl44Binding::Matrix{ {{0,-1,0,2},{1,0,0,3},{0,0,1,4}} });
    for(int i=0;i<3;++i) for(int j=0;j<4;++j) assert(Near(skin[0].m[i][j],reference.m[i][j]));
    assert(!Mdl44Binding::BuildSkinMatricesFromWorld(synthetic.bones,modelToWorld,physicalWorld,1,skin,modelBones));
    assert(skin.size()==2 && modelBones.size()==2);
    Mdl44Binding::Matrix unchanged=m;
    assert(!Mdl44Binding::BoneToBone(synthetic.bones,-1,1,m));
    assert(!std::memcmp(&m,&unchanged,sizeof(m)));
    records[0].poseToBone[0][0]=std::numeric_limits<float>::quiet_NaN();
    assert(!Mdl44Binding::BoneToBone(synthetic.bones,0,1,m));
    assert(!std::memcmp(&m,&unchanged,sizeof(m)));
    std::ifstream f(argv[1],std::ios::binary);
    std::vector<unsigned char> data((std::istreambuf_iterator<char>(f)),std::istreambuf_iterator<char>());
    Mdl44Skeleton::Skeleton actual; assert(Mdl44Skeleton::Parse(data.data(),data.size(),actual));
    assert(actual.bones.size()>6);
    std::shared_ptr<StudioModelBuffer> buffer(new StudioModelBuffer); assert(buffer->Assign(data.data(),data.size()));
    StudioModelData pinned(buffer); float direct[12]; Mdl44Binding::Matrix expectedBone;
    for (size_t i=0;i<actual.bones.size();++i)
    {
        assert(Mdl44Binding::BoneToBone(actual.bones,0,static_cast<int>(i),expectedBone));
        assert(Studio44BoneQueries::BoneToBone(pinned,0,static_cast<int>(i),direct));
        for (int j=0;j<12;++j) assert(Near(direct[j],expectedBone.m[j/4][j%4]));
    }
    direct[0]=123; assert(!Studio44BoneQueries::BoneToBone(pinned,-1,0,direct) && direct[0]==123);
    Mdl44Binding::Matrix forward,reverse;
    assert(Mdl44Binding::BoneToBone(actual.bones,0,6,forward));
    assert(Mdl44Binding::BoneToBone(actual.bones,6,0,reverse));
    Mdl44Binding::Matrix identity=Mdl44Binding::Multiply(forward,reverse);
    for(int i=0;i<3;++i) for(int j=0;j<4;++j) assert(Near(identity.m[i][j],i==j?1.0f:0.0f));
    if(argc==3)
    {
        std::ifstream striderFile(argv[2],std::ios::binary);
        std::vector<unsigned char> bytes((std::istreambuf_iterator<char>(striderFile)),std::istreambuf_iterator<char>());
        Studio44::studiohdr_t header={}; Mdl44Skeleton::Skeleton strider;
        assert(Studio44::ReadHeader(bytes.data(),bytes.size(),sizeof(header),header));
        assert(Mdl44Skeleton::Parse(bytes.data(),bytes.size(),strider));
        const char *names[]={"left skewer","right skewer"};
        const char *boneNames[]={"Combine_Strider.Leg_Left_Bone1","Combine_Strider.Leg_Right_Bone1"};
        for(int side=0;side<2;++side)
        {
            int attachmentIndex=-1, outputBone=-1;
            for(int i=0;i<header.numlocalattachments;++i)
            {
                const size_t at=static_cast<size_t>(header.localattachmentindex)+static_cast<size_t>(i)*92;
                const int32_t offset=Mdl44Skeleton::ReadI32(bytes.data(),at);
                if(offset>0 && at+static_cast<size_t>(offset)<bytes.size() &&
                   !std::strcmp(reinterpret_cast<const char *>(bytes.data()+at+offset),names[side])) { attachmentIndex=i; break; }
            }
            for(size_t i=0;i<strider.bones.size();++i) if(!std::strcmp(strider.bones[i].Name(),boneNames[side])) outputBone=static_cast<int>(i);
            assert(attachmentIndex>=0 && outputBone>=0);
            const size_t at=static_cast<size_t>(header.localattachmentindex)+static_cast<size_t>(attachmentIndex)*92;
            const int inputBone=Mdl44Skeleton::ReadI32(bytes.data(),at+8);
            Mdl44Binding::Matrix local; assert(Studio44::AttachmentLocalTransform(bytes.data(),bytes.size(),header,attachmentIndex,&local.m[0][0]));
            float result[3]; assert(Mdl44Binding::AttachmentPositionInBoneSpace(strider.bones,inputBone,outputBone,local,result));
            assert(inputBone==outputBone);
            for(int i=0;i<3;++i) assert(Near(result[i],local.m[i][3]));
            std::printf("strider %s: attachment %d, follower bone %d\n",names[side],attachmentIndex,outputBone);
        }
    }
    std::printf("bone-to-bone transform: synthetic rotation and retail skeleton passed\n");
}
