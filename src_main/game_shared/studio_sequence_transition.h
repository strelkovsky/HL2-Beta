// Client sequence cross-fades, following SE2007 CSequenceTransitioner.
#ifndef GAME_SHARED_STUDIO_SEQUENCE_TRANSITION_H
#define GAME_SHARED_STUDIO_SEQUENCE_TRANSITION_H
#include "studio_model_render_info.h"
#include <cmath>

class StudioSequenceTransition
{
public:
    enum { MaxPrevious = 8 };
    StudioSequenceTransition() : m_count(0) {}
    void Reset() { m_count=0; }
    int CurrentSequence() const { return m_count ? m_entries[m_count-1].sequence : -1; }

    void Update(int sequence, float cycle, float playback, float time, bool force, float fade)
    {
        if (!std::isfinite(time) || !std::isfinite(cycle) || !std::isfinite(playback)) { Reset(); return; }
        if (m_count && time<m_entries[m_count-1].time) Reset();
        if (!m_count) { m_count=1; m_entries[0]=Entry(); }
        Entry *current=&m_entries[m_count-1];
        if (current->valid && (current->sequence!=sequence || force))
        {
            if (!std::isfinite(fade) || fade<=0) Reset();
            else
            {
                current->fade=fade;
                if (m_count==MaxPrevious+1)
                {
                    for (int i=1;i<m_count;++i) m_entries[i-1]=m_entries[i];
                    --m_count;
                }
            }
            m_entries[m_count++]=Entry();
            current=&m_entries[m_count-1];
        }
        current->sequence=sequence; current->cycle=cycle; current->playback=playback; current->time=time; current->valid=true;
        for (int i=0;i<m_count-1;)
        {
            if (Weight(m_entries[i],time)>0) { ++i; continue; }
            for (int j=i+1;j<m_count;++j) m_entries[j-1]=m_entries[j];
            --m_count;
        }
    }

    template<class Rate>
    int Append(StudioModelAnimationLayer *out, int capacity, float time, const Rate &rate) const
    {
        if (!out || capacity<=0 || !std::isfinite(time)) return 0;
        int count=0;
        // Accumulate the most recently replaced sequence first, as in SE2007.
        for (int i=m_count-2;i>=0 && count<capacity;--i)
        {
            const Entry &e=m_entries[i]; const float weight=Weight(e,time);
            if (weight<=0 || time<e.time) continue;
            float cyclesPerSecond=0; bool looping=false;
            if (!rate(e.sequence,cyclesPerSecond,looping) || !std::isfinite(cyclesPerSecond)) continue;
            float cycle=e.cycle+(time-e.time)*e.playback*cyclesPerSecond;
            if (!std::isfinite(cycle)) continue;
            if (looping) { cycle=std::fmod(cycle,1.0f); if (cycle<0) cycle+=1.0f; }
            else { if (cycle<0) cycle=0; if (cycle>0.999f) cycle=0.999f; }
            out[count].sequence=e.sequence; out[count].cycle=cycle; out[count].weight=weight; ++count;
        }
        return count;
    }
private:
    struct Entry
    {
        int sequence; float cycle, playback, time, fade; bool valid;
        Entry() : sequence(-1), cycle(0), playback(0), time(0), fade(0), valid(false) {}
    };
    static float Weight(const Entry &e,float time)
    {
        if (!e.valid || e.fade<=0 || time<e.time) return 0;
        float value=1.0f-(time-e.time)/e.fade;
        if (value<=0) return 0;
        if (value>=1) return 1;
        return value*value*(3.0f-2.0f*value);
    }
    Entry m_entries[MaxPrevious+1]; int m_count;
};
#endif
