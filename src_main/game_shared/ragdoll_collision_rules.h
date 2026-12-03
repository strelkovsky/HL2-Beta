#ifndef RAGDOLL_COLLISION_RULES_H
#define RAGDOLL_COLLISION_RULES_H
#include "ragdoll_shared.h"
#include <cctype>
#include <cstdlib>
#include <cstring>

// SE2007 collision sets start empty; collisionpair opts individual pairs in.
class RagdollCollisionRules
{
public:
    RagdollCollisionRules() { Reset(); }
    void Reset() { std::memset(m_pairs,0,sizeof(m_pairs)); m_selfCollisions=true; }
    void SetSelfCollisions(bool enabled) { m_selfCollisions=enabled; }
    bool AddPair(const char *text)
    {
        if (!text) return false;
        char *end=NULL;
        const long first=std::strtol(text,&end,10);
        if (end==text) return false;
        while (*end && std::isspace(static_cast<unsigned char>(*end))) ++end;
        if (*end++!=',') return false;
        const char *secondStart=end;
        const long second=std::strtol(secondStart,&end,10);
        if (end==secondStart) return false;
        while (*end && std::isspace(static_cast<unsigned char>(*end))) ++end;
        if (*end || first<0 || second<0 || first>=RAGDOLL_MAX_ELEMENTS || second>=RAGDOLL_MAX_ELEMENTS || first==second) return false;
        m_pairs[first][second]=m_pairs[second][first]=true;
        return true;
    }
    bool Allows(int first,int second) const
    { return m_selfCollisions && first>=0 && second>=0 && first<RAGDOLL_MAX_ELEMENTS && second<RAGDOLL_MAX_ELEMENTS && m_pairs[first][second]; }
private:
    bool m_pairs[RAGDOLL_MAX_ELEMENTS][RAGDOLL_MAX_ELEMENTS];
    bool m_selfCollisions;
};
// Only change filters when needed: the legacy IVP exclusion table allocates a
// pair on disable and expects it to be removed before its objects are destroyed.
template<typename Environment, typename Ragdoll>
void RagdollApplyCollisionRules(Environment *env, Ragdoll &ragdoll, const RagdollCollisionRules &rules)
{
    for (int i=0;i<ragdoll.listCount;++i)
        for (int j=i+1;j<ragdoll.listCount;++j)
        {
            auto *a=ragdoll.list[i].pObject, *b=ragdoll.list[j].pObject;
            if (!a || !b) continue;
            const bool allowed=rules.Allows(i,j), current=env->ShouldCollide(a,b);
            if (allowed && !current) env->EnableCollisions(a,b);
            else if (!allowed && current) env->DisableCollisions(a,b);
        }
}

template<typename Environment, typename Ragdoll>
void RagdollClearCollisionPairs(Environment *env, Ragdoll &ragdoll)
{
    for (int i=0;i<ragdoll.listCount;++i)
        for (int j=i+1;j<ragdoll.listCount;++j)
        {
            auto *a=ragdoll.list[i].pObject, *b=ragdoll.list[j].pObject;
            if (a && b && !env->ShouldCollide(a,b)) env->EnableCollisions(a,b);
        }
}
#endif
