#include "../ragdoll_collision_rules.h"
#include <cassert>
struct Object { int id; };
struct Ragdoll { struct Element { Object *pObject; } list[15]; int listCount; };
struct Environment {
 bool allowed[15][15]; int changes;
 bool ShouldCollide(Object *a,Object *b) { return allowed[a->id][b->id]; }
 void DisableCollisions(Object *a,Object *b) { assert(allowed[a->id][b->id]); allowed[a->id][b->id]=allowed[b->id][a->id]=false; ++changes; }
 void EnableCollisions(Object *a,Object *b) { assert(!allowed[a->id][b->id]); allowed[a->id][b->id]=allowed[b->id][a->id]=true; ++changes; }
};
int main()
{
    RagdollCollisionRules rules;
    const char *pairs[]={"6,8","6,11","4,8","4,11","14,12","13,9","13,14","9,12","8,11","6,1","4,1","6,0","4,0"};
    for (unsigned int i=0;i<sizeof(pairs)/sizeof(pairs[0]);++i) assert(rules.AddPair(pairs[i]));
    int enabled=0;
    for(int i=0;i<15;++i) for(int j=i+1;j<15;++j)
    {
        assert(rules.Allows(i,j)==rules.Allows(j,i));
        enabled+=rules.Allows(i,j) ? 1 : 0;
    }
    assert(enabled==13 && rules.Allows(0,4) && !rules.Allows(0,1));
    Object objects[15]; Ragdoll rag={}; Environment env={}; rag.listCount=15;
    for(int i=0;i<15;++i) { objects[i].id=i; rag.list[i].pObject=&objects[i]; for(int j=0;j<15;++j) env.allowed[i][j]=true; }
    env.allowed[0][1]=env.allowed[1][0]=false; // Already disabled by a joint.
    RagdollApplyCollisionRules(&env,rag,rules);
    int actual=0; for(int i=0;i<15;++i) for(int j=i+1;j<15;++j) actual+=env.allowed[i][j] ? 1 : 0;
    assert(actual==13 && env.changes==91);
    RagdollApplyCollisionRules(&env,rag,rules); assert(env.changes==91);
    RagdollClearCollisionPairs(&env,rag);
    for(int i=0;i<15;++i) for(int j=i+1;j<15;++j) assert(env.allowed[i][j]);
    assert(env.changes==183);

    assert(rules.AddPair(" 2 , 3 ") && rules.Allows(3,2));
    assert(!rules.AddPair(NULL) && !rules.AddPair("1") && !rules.AddPair("1,x"));
    assert(!rules.AddPair("-1,2") && !rules.AddPair("0,24") && !rules.AddPair("3,3") && !rules.AddPair("1,2x"));
    rules.SetSelfCollisions(false); assert(!rules.Allows(0,4));
    rules.SetSelfCollisions(true); assert(rules.Allows(0,4));
    rules.Reset(); assert(!rules.Allows(0,4));
}
