// MDL v44 pose-parameter blend grids, following SE2007 Studio_LocalPoseParameter.
#ifndef ENGINE_MDL44_BLEND_H
#define ENGINE_MDL44_BLEND_H
#include "mdl44_sequence.h"
#include <cmath>
#include <vector>

namespace Mdl44Blend
{
    struct PoseParameter { std::string name; float start, end, loop; };
    struct Axis { int parameter; float start, end; std::vector<float> keys; };
    struct Grid { int width, height; Axis axis[2]; std::vector<PoseParameter> parameters; };
    struct Weights { unsigned int animation[4]; float weight[4]; };

    inline bool ReadFloat(const unsigned char *data, size_t size, size_t offset, float &out)
    {
        if (offset>size || size-offset<4) return false;
        std::memcpy(&out,data+offset,4); return std::isfinite(out);
    }

    inline bool ParseParameters(const unsigned char *data,size_t size,std::vector<PoseParameter> &out)
    {
        Studio44::studiohdr_t header;
        if (!Studio44::ReadHeader(data,size,344,header) || header.numlocalposeparameters<0 || header.localposeparamindex<0) return false;
        const size_t length=static_cast<size_t>(header.length), start=static_cast<size_t>(header.localposeparamindex);
        const size_t count=static_cast<size_t>(header.numlocalposeparameters), stride=20;
        if (start>length || count>(length-start)/stride) return false;
        std::vector<PoseParameter> result;
        for (size_t i=0;i<count;++i)
        {
            const size_t pos=start+i*stride; PoseParameter parameter;
            if (!Mdl44Sequence::RelativeString(data,length,pos,Mdl44Skeleton::ReadI32(data,pos),parameter.name) || parameter.name.empty() ||
                !ReadFloat(data,length,pos+8,parameter.start) || !ReadFloat(data,length,pos+12,parameter.end) ||
                !ReadFloat(data,length,pos+16,parameter.loop)) return false;
            result.push_back(parameter);
        }
        out.swap(result); return true;
    }

    // Sequence and pose descriptors are relative to this model group, not its master.
    inline bool ParseGrid(const unsigned char *data, size_t size, size_t sequence, Grid &out)
    {
        Studio44::studiohdr_t header;
        if (!Studio44::ReadHeader(data,size,344,header) || header.numlocalseq<0 || header.localseqindex<0 ||
            header.numlocalposeparameters<0 || header.localposeparamindex<0) return false;
        const size_t length=static_cast<size_t>(header.length), seqStart=static_cast<size_t>(header.localseqindex);
        const size_t count=static_cast<size_t>(header.numlocalseq), poseStart=static_cast<size_t>(header.localposeparamindex);
        const size_t poseCount=static_cast<size_t>(header.numlocalposeparameters), seqSize=212, poseSize=20;
        if (seqStart>length || count>(length-seqStart)/seqSize || sequence>=count ||
            poseStart>length || poseCount>(length-poseStart)/poseSize) return false;
        Grid grid; const size_t at=seqStart+sequence*seqSize;
        grid.width=Mdl44Skeleton::ReadI32(data,at+68); grid.height=Mdl44Skeleton::ReadI32(data,at+72);
        if (grid.width<=0 || grid.height<=0 || static_cast<int64_t>(grid.width)*grid.height>INT32_MAX ||
            Mdl44Skeleton::ReadI32(data,at+56)!=grid.width*grid.height) return false;
        if (!ParseParameters(data,size,grid.parameters)) return false;
        const int32_t keyOffset=Mdl44Skeleton::ReadI32(data,at+160);
        if (keyOffset<0 || static_cast<size_t>(keyOffset)>length-at) return false;
        for (int axis=0;axis<2;++axis)
        {
            Axis &a=grid.axis[axis]; a.parameter=Mdl44Skeleton::ReadI32(data,at+76+axis*4);
            const int dim=axis ? grid.height : grid.width;
            if (dim<=1) a.parameter=-1;
            if (a.parameter < -1 || (a.parameter>=0 && static_cast<size_t>(a.parameter)>=poseCount) ||
                !ReadFloat(data,length,at+84+axis*4,a.start) || !ReadFloat(data,length,at+92+axis*4,a.end)) return false;
            if (keyOffset && dim>1)
            {
                size_t start=at+static_cast<size_t>(keyOffset);
                if (axis && static_cast<size_t>(grid.width)>(length-start)/4) return false;
                if (axis) start+=static_cast<size_t>(grid.width)*4;
                if (static_cast<size_t>(dim)>(length-start)/4) return false;
                for (int k=0;k<dim;++k)
                {
                    float key; if (!ReadFloat(data,length,start+static_cast<size_t>(k)*4,key)) return false;
                    if (k>0 && (key==a.keys.back() ||
                        (k>1 && ((key>a.keys.back())!=(a.keys[1]>a.keys[0]))))) return false;
                    a.keys.push_back(key);
                }
            }
        }
        out=grid; return true;
    }

    inline bool AxisPosition(const Grid &grid, int axis, const float *values, size_t valueCount, int &index, float &fraction)
    {
        index=0; fraction=0; const Axis &a=grid.axis[axis]; const int count=axis ? grid.height : grid.width;
        if (count<=1 || a.parameter<0) return true;
        if (!values || static_cast<size_t>(a.parameter)>=valueCount || !std::isfinite(values[a.parameter])) return false;
        const PoseParameter &p=grid.parameters[a.parameter]; float value=values[a.parameter];
        if (p.loop!=0) { float wrap=(p.start+p.end)*0.5f+p.loop*0.5f; float shift=p.loop-wrap; value-=p.loop*std::floor((value+shift)/p.loop); }
        if (a.keys.empty())
        {
            const float span=p.end-p.start; if (span==0) return false;
            const float localStart=(a.start-p.start)/span, localEnd=(a.end-p.start)/span;
            if (localEnd==localStart) return false;
            float setting=(value-localStart)/(localEnd-localStart);
            if (setting<0) setting=0; if (setting>1) setting=1;
            float scaled=setting*(count-1); index=static_cast<int>(scaled);
            if (index>=count-1) index=count-2; fraction=scaled-index;
        }
        else
        {
            value=value*(p.end-p.start)+p.start;
            // SE2007 selects by the segment fraction; keys can descend.
            do
            {
                fraction=(value-a.keys[index])/(a.keys[index+1]-a.keys[index]);
                if (index>=count-2 || fraction<=1.0f) break;
                ++index;
            } while (true);
            if (fraction<0) fraction=0; if (fraction>1) fraction=1;
        }
        return std::isfinite(fraction);
    }

    inline bool Calculate(const Grid &grid,const float *values,size_t valueCount,Weights &out)
    {
        if (grid.width<=0 || grid.height<=0 || static_cast<int64_t>(grid.width)*grid.height>INT32_MAX) return false;
        int x,y; float s,t;
        if (!AxisPosition(grid,0,values,valueCount,x,s) || !AxisPosition(grid,1,values,valueCount,y,t)) return false;
        const int x1=grid.width>1 ? x+1 : x, y1=grid.height>1 ? y+1 : y;
        out.animation[0]=static_cast<unsigned int>(y*grid.width+x);
        out.animation[1]=static_cast<unsigned int>(y*grid.width+x1);
        out.animation[2]=static_cast<unsigned int>(y1*grid.width+x);
        out.animation[3]=static_cast<unsigned int>(y1*grid.width+x1);
        out.weight[0]=(1-s)*(1-t); out.weight[1]=s*(1-t); out.weight[2]=(1-s)*t; out.weight[3]=s*t;
        return true;
    }
}
#endif
