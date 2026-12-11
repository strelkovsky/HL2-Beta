#include "studio_test_bone.h"
// mdl44_virtual_test <gman_high.mdl> <male_shared.mdl> <breen_anims.mdl> <gman_gestures.mdl> [combine_apc.mdl]
#include "../mdl44_virtual.h"
#include "../../public/studio44_attachment.h"
#include "../studio_model_buffer.h"
#include "../../game_shared/shareddefs.h"
#include <cassert>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <limits>
static std::vector<unsigned char> Read(const char *p)
{ std::ifstream f(p,std::ios::binary); return std::vector<unsigned char>((std::istreambuf_iterator<char>(f)),std::istreambuf_iterator<char>()); }
int main(int argc,char **argv)
{
    if(argc!=5 && argc!=6 && argc!=10) return 2;
    StudioVirtual::Model model;
    // Header decoding also accepts unaligned buffers and rejects truncation.
    std::vector<unsigned char> first=Read(argv[1]), unaligned(first.size()+1);
    std::memcpy(unaligned.data()+1,first.data(),first.size());
    // Every borrowed bind matrix must belong to the group buffer and remain
    // readable while the virtual model owns that buffer.
    {
        std::shared_ptr<StudioModelBuffer> owner(new StudioModelBuffer);
        assert(owner->Assign(first.data(),first.size()));
        std::weak_ptr<StudioModelBuffer> lifetime=owner;
        StudioFormat::BoneTable sk; assert(StudioFormat::ReadBoneTable(owner->Data(),owner->Size(),sk));
        Mdl44Animation::Animations animations={}; Mdl44Sequence::Data sequences={};
        StudioVirtual::Model virtualModel;
        StudioFormat::BoneTable invalid=sk;
        invalid.records=owner->Data()+owner->Size()-1;
        assert(!virtualModel.Append("invalid",invalid,animations,sequences,NULL,NULL,NULL,NULL,owner));
        assert(virtualModel.Groups().empty());
        std::vector<unsigned char> corrupt=first; StudioFormat::Header corruptHeader={};
        assert(StudioFormat::ReadHeader(corrupt.data(),corrupt.size(),sizeof(corruptHeader),corruptHeader));
        const int32_t badName=INT32_MAX;
        std::memcpy(corrupt.data()+corruptHeader.boneindex,&badName,sizeof(badName));
        std::shared_ptr<StudioModelBuffer> corruptOwner(new StudioModelBuffer);
        assert(corruptOwner->Assign(corrupt.data(),corrupt.size()));
        invalid=sk; invalid.records=corruptOwner->Data()+corruptHeader.boneindex;
        assert(!virtualModel.Append("invalid-name",invalid,animations,sequences,NULL,NULL,NULL,NULL,corruptOwner));
        assert(virtualModel.Groups().empty());
        // The group must reject malformed surface offsets and cyclic parents,
        // even if the caller supplies a table into the pinned allocation.
        for (int kind=0;kind<2;++kind)
        {
            corrupt=first; const int32_t bad=kind==0 ? INT32_MAX : 1;
            const size_t field=static_cast<size_t>(corruptHeader.boneindex)+(kind==0 ? 176 : 4);
            std::memcpy(corrupt.data()+field,&bad,sizeof(bad));
            assert(corruptOwner->Assign(corrupt.data(),corrupt.size()));
            invalid=sk; invalid.records=corruptOwner->Data()+corruptHeader.boneindex;
            assert(!virtualModel.Append("invalid-bone",invalid,animations,sequences,NULL,NULL,NULL,NULL,corruptOwner));
            assert(virtualModel.Groups().empty());
        }
        invalid=StudioFormat::BoneTable();
        assert(virtualModel.Append("pinned",sk,animations,sequences,NULL,NULL,NULL,NULL,owner));
        sk=StudioFormat::BoneTable(); owner.reset(); assert(!lifetime.expired());
        float matrix[3][4]; assert(virtualModel.Groups()[0].bones[0].ReadPoseToBone(matrix));
    }
    StudioFormat::Header header={};
    assert(StudioFormat::ReadHeader(unaligned.data()+1,first.size(),sizeof(header),header));
    assert(header.version==44 && header.numbones==70 && header.numlocalseq==7);
    assert(header.numlocalattachments>0);
    std::vector<unsigned char> flagged=first;
    const int32_t attachmentFlags=StudioFormat::ATTACHMENT_WORLD_ALIGN;
    std::memcpy(flagged.data()+header.localattachmentindex+4,&attachmentFlags,sizeof(attachmentFlags));
    std::vector<StudioVirtual::Attachment> decodedAttachments;
    assert(Mdl44Virtual::ReadAttachments(flagged.data(),flagged.size(),decodedAttachments));
    int decodedFlags=0;
    assert(decodedAttachments[0].valid && StudioFormat::AttachmentFlags(flagged.data(),flagged.size(),header,0,decodedFlags) && decodedFlags==attachmentFlags);
    assert(!StudioFormat::AttachmentFlags(flagged.data(),flagged.size(),header,-1,decodedFlags) && decodedFlags==attachmentFlags);
    if (argc==6)
    {
        std::vector<unsigned char> apc=Read(argv[5]);
        std::vector<StudioVirtual::Attachment> apcAttachments;
        assert(Mdl44Virtual::ReadAttachments(apc.data(),apc.size(),apcAttachments));
        StudioFormat::Header apcHeader={};
        assert(StudioFormat::ReadHeader(apc.data(),apc.size(),sizeof(apcHeader),apcHeader));
        int aligned=0;
        for (size_t i=0;i<apcAttachments.size();++i)
        {
            int flags=0;
            if (apcAttachments[i].valid && std::strncmp(apcAttachments[i].name,"damage",6)==0 &&
                StudioFormat::AttachmentFlags(apc.data(),apc.size(),apcHeader,static_cast<int>(i),flags) &&
                (flags & StudioFormat::ATTACHMENT_WORLD_ALIGN)) ++aligned;
        }
        assert(aligned==4);
    }
    assert(header.boneindex == 408 && header.bonetablebynameindex > header.boneindex);
    const char *surfaceName=NULL;
    assert(StudioFormat::SurfaceProperty(first.data(),first.size(),header,surfaceName));
    assert(std::strcmp(surfaceName,"flesh")==0 && header.contents==1);
    StudioFormat::Header invalidSurface=header;
    invalidSurface.surfacepropindex=-1;
    assert(!StudioFormat::SurfaceProperty(first.data(),first.size(),invalidSurface,surfaceName));
    assert(std::strcmp(surfaceName,"flesh")==0);
    invalidSurface=header; invalidSurface.surfacepropindex=header.length;
    assert(!StudioFormat::SurfaceProperty(first.data(),first.size(),invalidSurface,surfaceName));
    std::vector<unsigned char> unterminated=first;
    invalidSurface=header; invalidSurface.surfacepropindex=header.length-1;
    unterminated[invalidSurface.surfacepropindex]='x';
    assert(!StudioFormat::SurfaceProperty(unterminated.data(),unterminated.size(),invalidSurface,surfaceName));
    assert(!StudioFormat::SurfaceProperty(first.data(),100,header,surfaceName));

    // The native header and all header-relative data share one owned buffer.
    StudioModelBuffer owned;
    assert(!owned.Header() && !owned.Data() && owned.Size()==0);
    assert(owned.Assign(unaligned.data()+1,first.size()));
    assert(reinterpret_cast<const void *>(owned.Header())==reinterpret_cast<const void *>(owned.Data()));
    assert(reinterpret_cast<uintptr_t>(owned.Header())%alignof(StudioFormat::Header)==0);
    assert(owned.Size()==static_cast<size_t>(header.length));
    assert(std::memcmp(owned.Data(),first.data(),owned.Size())==0);
    const char *partNameOwned=NULL; int modelCountOwned=0,baseOwned=0;
    assert(StudioFormat::BodyPart(owned.Data(),owned.Size(),*owned.Header(),1,partNameOwned,modelCountOwned,baseOwned));
    assert(std::strcmp(partNameOwned,"briefcase")==0 && modelCountOwned==2);
    const unsigned char *oldOwned=owned.Data();
    assert(!owned.Assign(first.data(),100));
    assert(owned.Data()==oldOwned && owned.Header()->version==44);
    assert(owned.Assign(owned.Data(),owned.Size()));
    assert(owned.Header()->checksum==header.checksum && std::memcmp(owned.Data(),first.data(),owned.Size())==0);

    const char *hitboxName=NULL; int hitboxCount=-1;
    assert(header.numhitboxsets==1);
    assert(StudioFormat::HitboxSet(first.data(),first.size(),header,0,hitboxName,hitboxCount));
    assert(std::strcmp(hitboxName,"default")==0 && hitboxCount==17);
    StudioFormat::hitbox_t box={}; const char *boxName=NULL;
    assert(StudioFormat::Hitbox(first.data(),first.size(),header,0,0,box,boxName));
    assert(box.bone==6 && box.group==1 && std::strcmp(boxName,"")==0);
    assert(!StudioFormat::Hitbox(first.data(),first.size(),header,0,17,box,boxName));
    assert(!StudioFormat::Hitbox(first.data(),first.size(),header,0,-1,box,boxName));
    std::vector<unsigned char> named=first;
    const size_t boxAt=static_cast<size_t>(header.hitboxsetindex)+12;
    const int32_t nameOffset=static_cast<int32_t>(named.size());
    named.insert(named.end(),{'h','e','a','d',0});
    std::memcpy(named.data()+boxAt+32,&nameOffset,sizeof(nameOffset));
    StudioFormat::Header namedHeader=header; namedHeader.length=static_cast<int32_t>(named.size());
    assert(StudioFormat::Hitbox(named.data(),named.size(),namedHeader,0,0,box,boxName));
    assert(std::strcmp(boxName,"head")==0);
    int32_t badName=INT32_MAX; std::memcpy(named.data()+boxAt+32,&badName,sizeof(badName));
    assert(!StudioFormat::Hitbox(named.data(),named.size(),namedHeader,0,0,box,boxName));
    assert(!StudioFormat::HitboxSet(first.data(),first.size(),header,-1,hitboxName,hitboxCount));
    assert(!StudioFormat::HitboxSet(first.data(),first.size(),header,1,hitboxName,hitboxCount));
    StudioFormat::Header invalidSets=header; invalidSets.hitboxsetindex=header.length-4;
    assert(!StudioFormat::HitboxSet(first.data(),first.size(),invalidSets,0,hitboxName,hitboxCount));
    assert(std::strcmp(hitboxName,"default")==0 && hitboxCount==17);
    std::vector<unsigned char> corruptSet=first; int32_t hugeCount=INT32_MAX;
    std::memcpy(corruptSet.data()+header.hitboxsetindex+4,&hugeCount,sizeof(hugeCount));
    assert(!StudioFormat::HitboxSet(corruptSet.data(),corruptSet.size(),header,0,hitboxName,hitboxCount));
    std::vector<unsigned char> partial(408, 0x7f);
    std::memcpy(partial.data(),first.data(),80);
    int32_t shortLength=80; std::memcpy(partial.data()+76,&shortLength,sizeof(shortLength));
    StudioFormat::Header partialHeader={};
    assert(StudioFormat::ReadHeader(partial.data(),partial.size(),80,partialHeader));
    assert(partialHeader.bonetablebynameindex==0 && partialHeader.reserved[6]==0);
    assert(!StudioFormat::ReadHeader(partial.data(),partial.size(),sizeof(partialHeader),partialHeader));
    assert(!StudioFormat::ReadHeader(unaligned.data()+1,100,sizeof(header),header));
    assert(header.version==44 && header.numbones==70);
    const char *partName=NULL; int partModels=0, partBase=0;
    assert(StudioFormat::BodyPart(first.data(),first.size(),header,1,partName,partModels,partBase));
    assert(std::strcmp(partName,"briefcase")==0 && partModels==2 && partBase==1);
    assert(StudioFormat::BodyGroupValue(1,partModels,partBase)==1);
    assert(StudioFormat::SetBodyGroupValue(1,partModels,partBase,0)==0);
    assert(StudioFormat::SetBodyGroupValue(0,partModels,partBase,1)==1);
    assert(StudioFormat::SetBodyGroupValue(1,partModels,partBase,-1)==1);
    assert(StudioFormat::SetBodyGroupValue(1,partModels,partBase,2)==1);
    assert(StudioFormat::SetBodyGroupValue(INT32_MAX-1,2,INT32_MAX,1)==INT32_MAX-1);
    assert(!StudioFormat::BodyPart(first.data(),first.size(),header,-1,partName,partModels,partBase));
    assert(!StudioFormat::BodyPart(first.data(),first.size(),header,2,partName,partModels,partBase));
    std::vector<unsigned char> corruptBody=first; int32_t zeroBase=0;
    std::memcpy(corruptBody.data()+header.bodypartindex+16+8,&zeroBase,sizeof(zeroBase));
    assert(!StudioFormat::BodyPart(corruptBody.data(),corruptBody.size(),header,1,partName,partModels,partBase));
    int32_t badBodyName=INT32_MAX;
    std::memcpy(corruptBody.data()+header.bodypartindex+16,&badBodyName,sizeof(badBodyName));
    std::memcpy(corruptBody.data()+header.bodypartindex+16+8,&partBase,sizeof(partBase));
    assert(!StudioFormat::BodyPart(corruptBody.data(),corruptBody.size(),header,1,partName,partModels,partBase));
    int bodyVariations=0;
    assert(StudioFormat::BodyVariations(unaligned.data()+1,first.size(),header,bodyVariations));
    assert(bodyVariations==2); // Retail G-Man has one bodygroup with two variants.
    StudioFormat::Header invalidBody=header;
    invalidBody.bodypartindex=header.length-8;
    assert(!StudioFormat::BodyVariations(unaligned.data()+1,first.size(),invalidBody,bodyVariations));
    assert(bodyVariations==2); // Failed validation leaves the output unchanged.
    invalidBody=header; invalidBody.numbodyparts=-1;
    assert(!StudioFormat::BodyVariations(unaligned.data()+1,first.size(),invalidBody,bodyVariations));
    std::vector<unsigned char> synthetic(32,0);
    StudioFormat::Header overflow={}; overflow.length=32; overflow.numbodyparts=2;
    int32_t huge=INT32_MAX, two=2;
    std::memcpy(synthetic.data()+4,&huge,sizeof(huge));
    std::memcpy(synthetic.data()+20,&two,sizeof(two));
    assert(!StudioFormat::BodyVariations(synthetic.data(),synthetic.size(),overflow,bodyVariations));
    float mins[3],maxs[3];
    assert(StudioFormat::Bounds(header,true,mins,maxs));
    StudioFormat::Header view=header;
    for(int i=0;i<3;++i) { view.view_bbmin[i]=-10.0f-i; view.view_bbmax[i]=20.0f+i; }
    assert(StudioFormat::Bounds(view,true,mins,maxs));
    for(int i=0;i<3;++i) { assert(mins[i]==view.view_bbmin[i]); assert(maxs[i]==view.view_bbmax[i]); }
    StudioFormat::Header invalid=view; invalid.view_bbmax[0]=invalid.view_bbmin[0]-1.0f;
    assert(!StudioFormat::Bounds(invalid,true,mins,maxs));
    invalid=header; invalid.illumposition[0]=std::numeric_limits<float>::quiet_NaN();
    assert(!StudioFormat::ValidVector(invalid.illumposition));
    std::vector<std::vector<unsigned char> > modelBytes(5);
    for(int i=1;i<5;++i)
    {
        modelBytes[i]=Read(argv[i]); const std::vector<unsigned char> &bytes=modelBytes[i]; StudioFormat::BoneTable skeleton;
        Mdl44Animation::Animations anims; Mdl44Sequence::Data seqs;
        const bool sk=StudioFormat::ReadBoneTable(bytes.data(),bytes.size(),skeleton);
        const bool an=Mdl44Animation::Parse(bytes.data(),bytes.size(),anims);
        const bool se=Mdl44Sequence::Parse(bytes.data(),bytes.size(),seqs);
        if(!sk || !an || !se)
        { std::fprintf(stderr,"could not parse %s: skeleton=%d anim=%d sequences=%d\n",argv[i],sk,an,se); return 1; }
        std::vector<StudioVirtual::Attachment> attachments;
        assert(Mdl44Virtual::ReadAttachments(bytes.data(),bytes.size(),attachments));
        assert(model.Append(argv[i],skeleton,anims,seqs,NULL,&attachments));
    }
    assert(model.Groups().size()==4);
    // SE2007: remap bones by name, skip unmapped bones, and deduplicate only
    // against prior groups (not attachments within the same group).
    {
        StudioFormat::BoneTable root,child;
        StudioTestBone records[]={StudioTestBone("root"),StudioTestBone("head"),
                                  StudioTestBone("HEAD"),StudioTestBone("missing"),StudioTestBone("root")};
        root=StudioFormat::BoneTable(records[0].Data(),2,sizeof(StudioTestBone));
        child=StudioFormat::BoneTable(records[2].Data(),3,sizeof(StudioTestBone));
        StudioVirtual::Attachment eyes={},same={},duplicate={},childEyes={},socket={},lost={},other={};
        eyes.name="eyes";eyes.bone=1;eyes.valid=true;
        same.name="same";same.bone=0;same.valid=true;
        duplicate=same;
        childEyes.name="EYES";childEyes.bone=0;childEyes.valid=true;
        socket.name="child_socket";socket.bone=0;socket.valid=true;
        lost.name="lost";lost.bone=1;lost.valid=true;
        other.name="other";other.bone=2;other.valid=true;
        std::vector<StudioVirtual::Attachment> rootAttachments={eyes,same,duplicate};
        std::vector<StudioVirtual::Attachment> childAttachments={childEyes,socket,lost,other};
        StudioVirtual::Model combined;Mdl44Animation::Animations anims;Mdl44Sequence::Data seqs;
        assert(combined.Append("root",root,anims,seqs,NULL,&rootAttachments));
        assert(combined.Append("child",child,anims,seqs,NULL,&childAttachments));
        assert(combined.Attachments().size()==5);
        const StudioVirtual::Attachment *attachment=NULL;int mapped=-1;
        assert(combined.GetAttachment(0,attachment,mapped) && !std::strcmp(attachment->name,"eyes") && mapped==1);
        assert(combined.GetAttachment(3,attachment,mapped) && !std::strcmp(attachment->name,"child_socket") && mapped==1);
        float world[12]={0,-1,0,10, 1,0,0,20, 0,0,1,30};
        StudioFormat::AlignAttachmentToWorld(0,world);
        assert(world[1]==-1 && world[4]==1 && world[3]==10 && world[7]==20 && world[11]==30);
        StudioFormat::AlignAttachmentToWorld(StudioFormat::ATTACHMENT_WORLD_ALIGN,world);
        assert(world[0]==1 && world[1]==0 && world[2]==0 && world[3]==10 &&
               world[4]==0 && world[5]==1 && world[6]==0 && world[7]==20 &&
               world[8]==0 && world[9]==0 && world[10]==1 && world[11]==30);
        assert(combined.GetAttachment(4,attachment,mapped) && !std::strcmp(attachment->name,"other") && mapped==0);
        assert(!combined.GetAttachment(5,attachment,mapped));
    }
    const StudioVirtual::Entry *idle=model.FindSequence("idle_subtle");
    const StudioVirtual::Entry *head=model.FindSequence("HG_headback");
    const StudioVirtual::Entry *lean=model.FindSequence("P_leanback");
    assert(idle && idle->group==0 && head && head->group==3 && lean && lean->group==3);
    // Bounds come from the selected virtual sequence's own MDL group.
    const size_t idleIndex=size_t(idle-&model.Sequences()[0]);
    const size_t headIndex=size_t(head-&model.Sequences()[0]);
    const Mdl44Sequence::Sequence *idleSequence=model.GetSequence(idleIndex);
    const Mdl44Sequence::Sequence *headSequence=model.GetSequence(headIndex);
    float seqMin[3],seqMax[3];
    assert(idleSequence && headSequence && StudioFormat::LocalSequenceBounds(first.data(),first.size(),header,static_cast<int>(idle->index),seqMin,seqMax));
    assert(seqMin[0]<-8.3f && seqMin[0]>-8.4f && seqMax[2]>72.8f && seqMax[2]<72.9f);
    const std::vector<unsigned char> gestureBytes=Read(argv[4]);
    StudioFormat::Header gestureHeader;
    assert(StudioFormat::ReadHeader(gestureBytes.data(),gestureBytes.size(),sizeof(gestureHeader),gestureHeader));
    assert(StudioFormat::LocalSequenceBounds(gestureBytes.data(),gestureBytes.size(),gestureHeader,static_cast<int>(head->index),seqMin,seqMax));
    const size_t at=static_cast<size_t>(gestureHeader.localseqindex)+head->index*212;
    float expectedMin[3],expectedMax[3];
    std::memcpy(expectedMin,gestureBytes.data()+at+32,sizeof(expectedMin));
    std::memcpy(expectedMax,gestureBytes.data()+at+44,sizeof(expectedMax));
    for(int i=0;i<3;++i) { assert(seqMin[i]==expectedMin[i]); assert(seqMax[i]==expectedMax[i]); }
    std::vector<unsigned char> invalidBounds=first;
    const size_t idleAt=static_cast<size_t>(header.localseqindex)+idle->index*212;
    float invalidValue=std::numeric_limits<float>::quiet_NaN();
    std::memcpy(invalidBounds.data()+idleAt+32,&invalidValue,sizeof(invalidValue));
    seqMin[0]=123.0f; seqMax[0]=456.0f;
    assert(!StudioFormat::LocalSequenceBounds(invalidBounds.data(),invalidBounds.size(),header,static_cast<int>(idle->index),seqMin,seqMax));
    assert(seqMin[0]==123.0f && seqMax[0]==456.0f);
    invalidValue=100000.0f; std::memcpy(invalidBounds.data()+idleAt+36,&invalidValue,sizeof(invalidValue));
    invalidValue=0.0f; std::memcpy(invalidBounds.data()+idleAt+32,&invalidValue,sizeof(invalidValue));
    assert(!StudioFormat::LocalSequenceBounds(invalidBounds.data(),invalidBounds.size(),header,static_cast<int>(idle->index),seqMin,seqMax));
    assert(!StudioFormat::LocalSequenceBounds(first.data(),first.size(),header,static_cast<int>(idle->index),NULL,seqMax));
    assert(model.GetSequence(model.Sequences().size())==NULL);

    StudioVirtual::SequenceInfo info;
    assert(model.GetSequenceInfo(size_t(head-&model.Sequences()[0]),info) && info.hasDuration);
    assert(std::fabs(info.duration-2.3f)<0.001f && info.flags==0);
    assert(!model.GetSequenceInfo(model.Sequences().size(),info));
    const StudioVirtual::Group &gesture=model.Groups()[3];
    assert(gesture.masterBone.size()==56 && gesture.boneMap.size()==70);
    for(size_t i=0;i<gesture.masterBone.size();++i) assert(gesture.masterBone[i]>=0 && gesture.boneMap[gesture.masterBone[i]]==int(i));
    assert(model.GetSequence(size_t(head-&model.Sequences()[0])) == &model.Groups()[head->group].sequences.sequences[head->index]);
    assert(model.GetSequence(model.Sequences().size()) == NULL);
    // A standalone model follows its transition matrix, including reverse edges.
    Mdl44Sequence::Data graph;
    graph.nodes.push_back("standing"); graph.nodes.push_back("walking"); graph.nodes.push_back("crouching");
    const unsigned char matrix[]={0,2,2, 1,0,3, 2,2,0};
    graph.transitions=Mdl44Sequence::TransitionTable(matrix,sizeof(matrix));
    const char *names[]={"idle_stand","idle_crouch","start_walk","walk_to_crouch","no_node"};
    const int entries[]={1,3,1,2,0}, exits[]={1,3,2,3,0};
    for(int i=0;i<5;++i)
    {
        Mdl44Sequence::Sequence seq={}; seq.label=names[i]; seq.entryNode=entries[i]; seq.exitNode=exits[i];
        seq.nodeFlags=i==3 ? 1 : 0; seq.exitPhase=i==3 ? 0.75f : 0.0f;
        graph.sequences.push_back(seq);
    }
    StudioVirtual::Model standalone;
    assert(standalone.Append("synthetic",model.Groups()[0].bones,model.Groups()[0].animations,graph));
    int direction=1;
    assert(standalone.FindTransitionSequence(0,1,direction)==2 && direction==1);
    direction=1; assert(standalone.FindTransitionSequence(2,1,direction)==3 && direction==1);
    direction=1; assert(standalone.FindTransitionSequence(1,0,direction)==3 && direction==-1);
    direction=-1; assert(standalone.FindTransitionSequence(0,4,direction)==4 && direction==1);
    direction=1; assert(standalone.FindTransitionSequence(-1,1,direction)==1 && direction==1);
    int entry,exit,flags; float phase;
    int nextNode=-1;
    assert(standalone.GetTransition(1,3,nextNode) && nextNode==2);
    assert(!standalone.GetTransition(0,3,nextNode) && nextNode==2);
    assert(!standalone.GetTransition(1,4,nextNode) && nextNode==2);
    assert(standalone.SequenceNodes(3,entry,exit,flags,phase));
    assert(entry==2 && exit==3 && flags==1 && phase==0.75f);
    assert(!standalone.SequenceNodes(5,entry,exit,flags,phase));

    // Included groups merge node names case-insensitively as in AppendNodes.
    Mdl44Sequence::Data rootGraph=graph;
    unsigned char includeBytes[19]={}; const int32_t includeLabelOffset=8,includeNameOffset=9;
    std::memcpy(includeBytes,&includeLabelOffset,4); std::memcpy(includeBytes+4,&includeNameOffset,4); std::memcpy(includeBytes+9,"child.mdl",10);
    rootGraph.includes=Mdl44Sequence::IncludeTable(includeBytes,sizeof(includeBytes),0,1);
    StudioVirtual::Model combined;
    assert(combined.Append("root",model.Groups()[0].bones,model.Groups()[0].animations,rootGraph));
    Mdl44Sequence::Data childGraph;
    childGraph.nodes.push_back("WALKING"); childGraph.nodes.push_back("swimming");
    const unsigned char childTransitions[4]={0,0,0,0};
    childGraph.transitions=Mdl44Sequence::TransitionTable(childTransitions,sizeof(childTransitions));
    Mdl44Sequence::Sequence child={}; child.label="child_transition"; child.entryNode=1; child.exitNode=2;
    childGraph.sequences.push_back(child);
    assert(combined.Append("child",model.Groups()[0].bones,model.Groups()[0].animations,childGraph));
    assert(combined.SequenceNodes(5,entry,exit,flags,phase));
    assert(entry==2 && exit==4);
    assert(combined.NodeCount()==4 && !std::strcmp(combined.NodeName(2),"walking") && !std::strcmp(combined.NodeName(4),"swimming"));
    assert(combined.GetTransition(1,4,nextNode) && nextNode==4);
    assert(!combined.NodeName(0) && !combined.NodeName(5));
    // SE2007 deliberately returns the goal node instead of a merged matrix.
    direction=1; assert(combined.FindTransitionSequence(0,1,direction)==1 && direction==1);

    // Invalid on-disk node references and out-of-range matrix entries are rejected.
    std::vector<unsigned char> corruptNodes=first;
    const int32_t badNode=header.numlocalnodes+1;
    std::memcpy(corruptNodes.data()+header.localseqindex+112,&badNode,sizeof(badNode));
    Mdl44Sequence::Data badGraph;
    assert(!Mdl44Sequence::Parse(corruptNodes.data(),corruptNodes.size(),badGraph));
    corruptNodes=first; corruptNodes[header.localnodeindex]=static_cast<unsigned char>(header.numlocalnodes+1);
    assert(!Mdl44Sequence::Parse(corruptNodes.data(),corruptNodes.size(),badGraph));
    std::vector<unsigned char> corruptBlend=first;
    const size_t blendAt=static_cast<size_t>(header.localseqindex)+static_cast<size_t>(StudioFormat::ReadI32(first.data(),header.localseqindex+60));
    const int16_t negativeAnimation=-1; std::memcpy(corruptBlend.data()+blendAt,&negativeAnimation,sizeof(negativeAnimation));
    assert(!Mdl44Sequence::Parse(corruptBlend.data(),corruptBlend.size(),badGraph));
    std::vector<unsigned char> corruptWeight=first;
    const size_t weightAt=static_cast<size_t>(header.localseqindex)+static_cast<size_t>(StudioFormat::ReadI32(first.data(),header.localseqindex+156));
    const float badWeight=std::numeric_limits<float>::quiet_NaN(); std::memcpy(corruptWeight.data()+weightAt,&badWeight,sizeof(badWeight));
    assert(!Mdl44Sequence::Parse(corruptWeight.data(),corruptWeight.size(),badGraph));

    bool foundActivity=false;
    for(size_t i=0;i<model.Sequences().size();++i)
    {
        const StudioVirtual::Entry &entry=model.Sequences()[i];
        const std::vector<unsigned char> data=Read(argv[entry.group+1]); StudioFormat::Header groupHeader={};
        const char *activity=NULL;
        assert(StudioFormat::ReadHeader(data.data(),data.size(),sizeof(groupHeader),groupHeader));
        assert(StudioFormat::LocalSequenceString(data.data(),data.size(),groupHeader,static_cast<int>(entry.index),true,activity));
        if(activity && *activity) foundActivity=true;
    }
    assert(foundActivity);
    assert(!model.FindSequence("not_a_sequence"));
    std::printf("%u groups, %u virtual sequences, %u animations; G-Man gestures mapped to group %u\n",
        unsigned(model.Groups().size()),unsigned(model.Sequences().size()),unsigned(model.Animations().size()),unsigned(head->group));
    if(argc==10)
    {
        StudioVirtual::Model citizen; std::vector<std::vector<unsigned char> > citizenBytes(10);
        for(int i=5;i<10;++i)
        {
            citizenBytes[i]=Read(argv[i]); const std::vector<unsigned char> &bytes=citizenBytes[i]; StudioFormat::BoneTable sk;
            Mdl44Animation::Animations an; Mdl44Sequence::Data se;
            assert(StudioFormat::ReadBoneTable(bytes.data(),bytes.size(),sk));
            assert(Mdl44Animation::Parse(bytes.data(),bytes.size(),an));
            assert(Mdl44Sequence::Parse(bytes.data(),bytes.size(),se));
            assert(citizen.Append(argv[i],sk,an,se));
        }
        // Citizen activities are in included animation groups; verify remapping
        // for every exposed sequence with a nonzero entry or exit node.
        int mappedNodes=0, verifiedEdges=0;
        for(size_t i=0;i<citizen.Sequences().size();++i)
        {
            const StudioVirtual::Entry &where=citizen.Sequences()[i];
            const StudioVirtual::Group &group=citizen.Groups()[where.group];
            const Mdl44Sequence::Sequence &seq=group.sequences.sequences[where.index];
            int in,out,flags; float exitPhase;
            assert(citizen.SequenceNodes(i,in,out,flags,exitPhase));
            assert(in==(seq.entryNode ? group.masterNode[seq.entryNode-1]+1 : 0));
            assert(out==(seq.exitNode ? group.masterNode[seq.exitNode-1]+1 : 0));
            if(in || out) ++mappedNodes;
            if(in && out && in!=out) ++verifiedEdges;
        }
        assert(mappedNodes>0 && verifiedEdges>0);
        std::printf("citizen: %d node sequences, %d transition edges\n",mappedNodes,verifiedEdges);
        assert(citizen.Sequences().size()==812);
        assert(citizen.Sequences().size()>512 && citizen.Sequences().size()<=size_t(1<<ANIMATION_SEQUENCE_BITS));
        std::printf("citizen: %u virtual sequences fit the %d-bit network field\n",unsigned(citizen.Sequences().size()),ANIMATION_SEQUENCE_BITS);
    }
}
