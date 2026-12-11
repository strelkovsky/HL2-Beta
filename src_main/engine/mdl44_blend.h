// MDL v44 pose-parameter blend grids, following SE2007 Studio_LocalPoseParameter.
#ifndef ENGINE_MDL44_BLEND_H
#define ENGINE_MDL44_BLEND_H
#include "mdl44_sequence.h"
#include <cmath>
#include <vector>

namespace Mdl44Blend
{
    struct PoseParameter { const char *name; float start, end, loop; };
    struct Axis
    {
        Axis() : parameter(-1), start(0), end(0), poseStart(0), poseEnd(0), poseLoop(0) {}
        int parameter; float start, end, poseStart, poseEnd, poseLoop; std::vector<float> keys;
    };
    struct Grid
    {
        Grid() : width(0), height(0), parameterCount(0) {}
        int width, height; size_t parameterCount; Axis axis[2];
    };
    struct Weights { unsigned int animation[4]; float weight[4]; };

    inline bool ReadFloat(const unsigned char *data, size_t size, size_t offset, float &out)
    {
        if (offset>size || size-offset<4) return false;
        std::memcpy(&out,data+offset,4); return std::isfinite(out);
    }

    // Parameter names borrow data; a virtual group retains its source buffer.
    inline bool ParseParameters(const unsigned char *data,size_t size,std::vector<PoseParameter> &out)
    {
        StudioFormat::Header header;
        if (!StudioFormat::ReadHeader(data,size,344,header) || header.numlocalposeparameters<0 || header.localposeparamindex<0) return false;
        const size_t length=static_cast<size_t>(header.length), start=static_cast<size_t>(header.localposeparamindex);
        const size_t count=static_cast<size_t>(header.numlocalposeparameters), stride=20;
        if (start>length || count>(length-start)/stride) return false;
        std::vector<PoseParameter> result;
        for (size_t i=0;i<count;++i)
        {
            const size_t pos=start+i*stride; PoseParameter parameter;
            const int64_t nameAt=static_cast<int64_t>(pos)+StudioFormat::ReadI32(data,pos);
            if (nameAt<0 || static_cast<uint64_t>(nameAt)>=length) return false;
            parameter.name=reinterpret_cast<const char *>(data+static_cast<size_t>(nameAt));
            if (!*parameter.name || !std::memchr(parameter.name,0,length-static_cast<size_t>(nameAt)) ||
                !ReadFloat(data,length,pos+8,parameter.start) || !ReadFloat(data,length,pos+12,parameter.end) ||
                !ReadFloat(data,length,pos+16,parameter.loop)) return false;
            result.push_back(parameter);
        }
        out.swap(result); return true;
    }

    // Sequence and pose descriptors are relative to this model group, not its master.
    inline bool ParseGrid(const unsigned char *data, size_t size, size_t sequence, Grid &out)
    {
        StudioFormat::Header header;
        if (!StudioFormat::ReadHeader(data,size,344,header) || header.numlocalseq<0 || header.localseqindex<0 ||
            header.numlocalposeparameters<0 || header.localposeparamindex<0) return false;
        const size_t length=static_cast<size_t>(header.length), seqStart=static_cast<size_t>(header.localseqindex);
        const size_t count=static_cast<size_t>(header.numlocalseq), poseStart=static_cast<size_t>(header.localposeparamindex);
        const size_t poseCount=static_cast<size_t>(header.numlocalposeparameters), seqSize=212, poseSize=20;
        if (seqStart>length || count>(length-seqStart)/seqSize || sequence>=count ||
            poseStart>length || poseCount>(length-poseStart)/poseSize) return false;
        Grid grid; const size_t at=seqStart+sequence*seqSize;
        grid.width=StudioFormat::ReadI32(data,at+68); grid.height=StudioFormat::ReadI32(data,at+72);
        if (grid.width<=0 || grid.height<=0 || static_cast<int64_t>(grid.width)*grid.height>INT32_MAX ||
            StudioFormat::ReadI32(data,at+56)!=grid.width*grid.height) return false;
        std::vector<PoseParameter> parameters;
        if (!ParseParameters(data,size,parameters)) return false;
        grid.parameterCount=parameters.size();
        const int32_t keyOffset=StudioFormat::ReadI32(data,at+160);
        if (keyOffset<0 || static_cast<size_t>(keyOffset)>length-at) return false;
        for (int axis=0;axis<2;++axis)
        {
            Axis &a=grid.axis[axis]; a.parameter=StudioFormat::ReadI32(data,at+76+axis*4);
            const int dim=axis ? grid.height : grid.width;
            if (dim<=1) a.parameter=-1;
            if (a.parameter < -1 || (a.parameter>=0 && static_cast<size_t>(a.parameter)>=poseCount) ||
                !ReadFloat(data,length,at+84+axis*4,a.start) || !ReadFloat(data,length,at+92+axis*4,a.end)) return false;
            if (a.parameter>=0)
            {
                const PoseParameter &pose=parameters[static_cast<size_t>(a.parameter)];
                a.poseStart=pose.start; a.poseEnd=pose.end; a.poseLoop=pose.loop;
            }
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
        if (static_cast<size_t>(a.parameter)>=grid.parameterCount || (!a.keys.empty() && a.keys.size()!=static_cast<size_t>(count))) return false;
        return StudioBoneSequence::PoseAxis(count,a.poseStart,a.poseEnd,a.poseLoop,a.start,a.end,values[a.parameter],
            !a.keys.empty(),[&](int i) { return a.keys[static_cast<size_t>(i)]; },index,fraction);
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
