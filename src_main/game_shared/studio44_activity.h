// Activity-weight selection shared by MDL 44 callers; mirrors SE2007's
// weighted choice and its negative-weight current-sequence rule.
#ifndef GAME_SHARED_STUDIO44_ACTIVITY_H
#define GAME_SHARED_STUDIO44_ACTIVITY_H
#include <climits>
#include <cstdint>

namespace Studio44Activity
{
    inline int Magnitude(int weight)
    {
        const int64_t value=weight<0 ? -static_cast<int64_t>(weight) : static_cast<int64_t>(weight);
        return value>INT_MAX ? INT_MAX : static_cast<int>(value);
    }
    template<class Entry> int FindSticky(const Entry *entries,int count,int current)
    {
        if(!entries || current<0) return -1;
        for(int i=0;i<count;++i) if(entries[i].sequence==current && entries[i].weight<0) return current;
        return -1;
    }
    class WeightedSelection
    {
    public:
        WeightedSelection() : m_selected(-1), m_total(0) {}
        // randomInt(max) returns an integer in [0,max]; true keeps the current sequence.
        template<class RandomInt> bool Add(int sequence,int weight,int current,RandomInt randomInt)
        {
            if(sequence==current && weight<0) { m_selected=sequence; return true; }
            int magnitude=Magnitude(weight);
            if(magnitude>INT_MAX-m_total) magnitude=INT_MAX-m_total;
            m_total+=magnitude;
            if(!m_total || randomInt(m_total-1)<magnitude) m_selected=sequence;
            return false;
        }
        int Result() const { return m_selected; }
    private:
        int m_selected,m_total;
    };
    class HeaviestSelection
    {
    public:
        HeaviestSelection() : m_selected(-1),m_weight(0) {}
        void Add(int sequence,int weight)
        {
            int magnitude=Magnitude(weight);
            if(magnitude>m_weight) { m_weight=magnitude; m_selected=sequence; }
        }
        int Result() const { return m_selected; }
    private:
        int m_selected,m_weight;
    };
}
#endif
