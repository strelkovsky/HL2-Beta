#include "cbase.h"
#include "view.h"
#include "blob_shared.h"
#include "particle_surface.h"
#include "materialsystem/imesh.h"
#include "materialsystem/imaterialsystem.h"
#include "tier0/memdbgon.h"

class C_NPC_Blob : public C_BaseEntity
{
    DECLARE_CLASS(C_NPC_Blob,C_BaseEntity);
    DECLARE_CLIENTCLASS();
public:
    C_NPC_Blob() : m_frost(0), m_mineRadius(0), m_count(0), m_previous(0), m_last(0), m_dirty(true) {}
    Vector m_points[BLOB_POINTS], m_smooth[BLOB_POINTS];
    float m_frost, m_mineRadius;
    Vector m_drift[8];
    void MineSurface(float now);
    int m_count, m_previous;
    float m_last;
    bool m_dirty;
    CParticleSurface m_surface;

    bool TestCollision(const Ray_t &ray,unsigned int mask,trace_t &tr)
    {
        return TraceBlob(ray,mask,tr,GetAbsOrigin(),m_points,m_count);
    }
    void GetRenderBounds(Vector &lo,Vector &hi)
    {
        Vector pad(24,24,24);
        lo = WorldAlignMins()-pad;
        hi = WorldAlignMaxs()+pad;
    }
    void OnDataChanged(DataUpdateType_t type)
    {
        BaseClass::OnDataChanged(type);
        m_dirty = true;
        if ( type == DATA_UPDATE_CREATED ) m_previous = 0;
    }
    int DrawModel(int flags);
};
IMPLEMENT_CLIENTCLASS_DT(C_NPC_Blob,DT_EP3Blob,CNPC_Blob)
    RecvPropArray(RecvPropVector(RECVINFO(m_points[0])),m_points),
    RecvPropInt(RECVINFO(m_count)),
    RecvPropFloat(RECVINFO(m_frost)),
    RecvPropFloat(RECVINFO(m_mineRadius)),
END_RECV_TABLE()

// EP3 mines have eight moving samples inside a unit sphere, scaled to the
// physical radius. Local simulation avoids sending new positions each tick.
void C_NPC_Blob::MineSurface(float now)
{
    if ( !m_previous )
    {
        for ( int i=0; i<8; ++i )
        {
            m_smooth[i].Init((i&1) ? .45f : -.45f,(i&2) ? .45f : -.45f,(i&4) ? .45f : -.45f);
            m_drift[i].Init(sinf(2.3f*i),cosf(3.1f*i),sinf(1.7f*i+2));
            VectorNormalize(m_drift[i]);
            m_drift[i] *= 5;
        }
        m_previous = 8;
    }
    else if ( now==m_last ) return;
    float dt = clamp(now-m_last,0.f,.1f);
    m_last = now;
    Vector pad(m_mineRadius,m_mineRadius,m_mineRadius);
    if ( !m_surface.Init(vec3_origin,-pad,pad,max(.85f,m_mineRadius*.22f),5.5f,0) ) return;
    for ( int i=0; i<8; ++i )
    {
        Vector &p = m_smooth[i], &v = m_drift[i];
        float remaining = dt;
        for ( int n=0; n<5 && remaining>0; ++n )
        {
            if ( (p+v*remaining).LengthSqr()<=1 )
            {
                p += v*remaining;
                break;
            }
            float b = DotProduct(p,v);
            float hit = (sqrtf(max(0.f,b*b+25*(1-p.LengthSqr())))-b)/25.f;
            p += v*clamp(hit,0.f,remaining);
            VectorNormalize(p);
            v -= p*(2*DotProduct(p,v));
            remaining -= max(.0001f,hit);
        }
        m_surface.Add(p*m_mineRadius,this);
    }
    m_surface.Build(this);
}

int C_NPC_Blob::DrawModel(int flags)
{
    if ( m_count<=0 || m_count>BLOB_POINTS ) return 0;
    Vector origin = GetAbsOrigin();
    float now = gpGlobals->curtime;
    if ( m_mineRadius>0 ) MineSurface(now);
    else if ( m_dirty )
    {
        float f = clamp((now-m_last)*14.f,.2f,1.f);
        Vector lo(FLT_MAX,FLT_MAX,FLT_MAX), hi = -lo;
        for ( int i=0; i<m_count; ++i )
        {
            if ( i>=m_previous ) m_smooth[i] = m_points[i];
            else m_smooth[i] += (m_points[i]-m_smooth[i])*f;
            VectorMin(lo,m_smooth[i],lo);
            VectorMax(hi,m_smooth[i],hi);
        }
        m_last = now;
        m_previous = m_count;
        m_dirty = false;
        if ( !m_surface.Init(vec3_origin,lo,hi,5.f,21.f,0) ) return 0;
        for ( int i=0; i<m_count; ++i ) m_surface.Add(m_smooth[i],this);
        m_surface.Build(this);
    }

    // Approximate light through gel and its pulsing core on the legacy DX9 path.
    IMaterial *mat = materials->FindMaterial("debug/debugvertexcolor",NULL);
    Vector eye = MainViewOrigin()-origin;
    VectorNormalize(eye);
    Vector light(-.33f,-.41f,.85f), halfAngle = light+eye;
    VectorNormalize(halfAngle);
    // EP3 UpdateBaseColor and the red pre-leap warning use the existing render colour.
    float blue = GetRenderColor().b/255.f;
    float green = GetRenderColor().g/255.f;
    float red = GetRenderColor().r/255.f;
    float heat = clamp((red-blue)*2.25f,0.f,1.f);
    float acid = clamp((green-blue)*2.5f,0.f,1.f);
    Vector core(2*sinf(now*3),3*cosf(now*3),3+2*sinf(now*5));
    float pulse = 1+.17f*sinf(now*7);
    for ( int first=0; first<m_surface.mesh.Count(); first+=3072 )
    {
        int count = min(3072,m_surface.mesh.Count()-first);
        IMesh *mesh = materials->GetDynamicMesh(true,NULL,NULL,mat);
        CMeshBuilder mb;
        mb.Begin(mesh,MATERIAL_TRIANGLES,count/3);
        for ( int i=first; i<first+count; ++i )
        {
            const CParticleSurface::Vertex &v = m_surface.mesh[i];
            Vector pos = origin+v.pos;
            Vector d = v.pos-core;
            d -= eye*DotProduct(d,eye);
            float glow = clamp(1-d.LengthSqr()/((m_count==1 ? 42.f : 235.f)*pulse),0.f,1.f);
            float edge = 1-fabsf(DotProduct(v.normal,eye));
            float glint = max(0.f,DotProduct(v.normal,halfAngle));
            glint *= glint;
            glint *= glint;
            glint *= glint;
            float k = .24f+.19f*DotProduct(v.normal,light)+.59f*edge*edge;
            float spec = 230*glint*glint;
            mb.Position3fv(pos.Base());
            float r = min(255.f,red*(6+60*k+heat*(75+220*k))+spec+(305-150*acid)*glow);
            float g = min(255.f,green*(21+220*k)*(1-.65f*heat)+spec+acid*64+145*glow*glow);
            float b = min(255.f,blue*(42+216*k-48*glow+85*(1-red))*(1-.59f*heat-.46f*acid)+spec);
            if ( m_mineRadius>0 )
            {
                float flash = .5f+.5f*sinf(now*23);
                r = min(255.f,65+170*k+spec+80*flash);
                g = min(255.f,100+165*k+spec+80*flash);
                b = min(255.f,15+35*k+spec);
            }
            float ice = clamp(.4f+.55f*k+spec/255.f,0.f,1.f);
            mb.Color4ub(r+(185*ice-r)*m_frost,g+(75+169*ice-g)*m_frost,b+(121+134*ice-b)*m_frost,255);
            mb.AdvanceVertex();
        }
        mb.End();
        mesh->Draw();
    }
    return 1;
}
