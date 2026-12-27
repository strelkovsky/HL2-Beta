#include "cbase.h"
#include "view.h"
#include "ice_collision.h"
#include "particle_surface.h"
#include "materialsystem/imesh.h"
#include "materialsystem/imaterialsystem.h"
#include "tier0/memdbgon.h"

class C_IceSculpture;
static CUtlVector<C_IceSculpture *> s_pages;
static const float ICE_FIELD_RADIUS = 14.f;

class C_IceSculpture : public C_BaseEntity
{
    DECLARE_CLASS( C_IceSculpture, C_BaseEntity );
    DECLARE_CLIENTCLASS();
public:
    C_IceSculpture() : m_dirty(true), m_live(0), m_falling(false) { s_pages.AddToTail(this); }
    ~C_IceSculpture()
    {
        s_pages.FindAndRemove(this);
        InvalidateNeighbours();
    }
    bool Near( const C_IceSculpture *p ) const
    {
        if ( m_falling || p->m_falling ) return p == this;
        const Vector pad(40,40,40);
        return IsBoxIntersectingBox( GetAbsOrigin()+WorldAlignMins()-pad, GetAbsOrigin()+WorldAlignMaxs()+pad,
            p->GetAbsOrigin()+p->WorldAlignMins(), p->GetAbsOrigin()+p->WorldAlignMaxs() );
    }
    void InvalidateNeighbours()
    {
        for ( int i = 0; i < s_pages.Count(); ++i )
            if ( s_pages[i]->m_live && Near(s_pages[i]) ) s_pages[i]->m_dirty = true;
    }
    bool TestCollision( const Ray_t &ray, unsigned int, trace_t &tr )
    {
        return TraceIce( ray, tr, GetAbsOrigin(), m_points, m_live );
    }
    void GetRenderBounds( Vector &mins, Vector &maxs )
    {
        mins = WorldAlignMins() - Vector( 4, 4, 4 );
        maxs = WorldAlignMaxs() + Vector( 4, 4, 4 );
    }
    void OnDataChanged( DataUpdateType_t type )
    {
        BaseClass::OnDataChanged( type );
        if ( m_falling && type != DATA_UPDATE_CREATED ) return;
        m_dirty = true;
        InvalidateNeighbours();
    }
    CParticleSurface m_surface;
    bool m_dirty;
    void Rebuild();
    int DrawModel( int flags );
    Vector m_points[ICE_PAGE];
    int m_live;
    bool m_falling;
};

IMPLEMENT_CLIENTCLASS_DT( C_IceSculpture, DT_IceSculpture, CIceSculpture )
    RecvPropArray( RecvPropVector( RECVINFO( m_points[0] ) ), m_points ),
    RecvPropInt( RECVINFO( m_falling ) ),
    RecvPropInt( RECVINFO( m_live ) ),
END_RECV_TABLE()

// Polygonise the combined field, rather than drawing a sphere per sample.
// Each page owns a bounded lattice and only rebuilds it on a network change.
void C_IceSculpture::Rebuild()
{
    m_dirty = false;
    m_surface.mesh.RemoveAll();
    if ( !m_live ) return;
    const float step = 6.5f;
    const float radius = ICE_FIELD_RADIUS;
    const Vector origin = GetAbsOrigin();
    Vector lo( FLT_MAX, FLT_MAX, FLT_MAX ), hi = -lo;
    for ( int i = 0; i < ICE_PAGE; ++i )
    {
        if ( !(m_live & (1<<i)) ) continue;
        VectorMin( lo, m_points[i], lo );
        VectorMax( hi, m_points[i], hi );
    }
    if ( !m_surface.Init(origin,lo,hi,step,radius,.22f) ) return;
    // All pages sample the same world grid. Assign each boundary cube to
    // its strongest contributor, so adjacent pages share normals and edges.
    for ( int k = 0; k < s_pages.Count(); ++k )
    {
        C_IceSculpture *page = s_pages[k];
        if ( !page->m_live || !Near(page) ) continue;
        for ( int i = 0; i < ICE_PAGE; ++i )
        {
            if ( !(page->m_live & (1<<i)) ) continue;
            m_surface.Add((page->GetAbsOrigin()-origin) + page->m_points[i],page);
        }
    }
    m_surface.Build(this);
    // The static ice mesh can outlive a large temporary grid by minutes.
    m_surface.samples.Purge();
}

int C_IceSculpture::DrawModel( int flags )
{
    if ( !m_live ) return 0;
    if ( m_dirty ) Rebuild();
    IMaterial *mat = materials->FindMaterial( "debug/debugvertexcolor", NULL );
    const Vector origin = GetAbsOrigin();
    Vector eye = MainViewOrigin() - origin;
    VectorNormalize( eye );
    Vector light( -0.33f, -0.41f, 0.85f );
    Vector halfway = eye + light;
    VectorNormalize( halfway );
    for ( int first = 0; first < m_surface.mesh.Count(); first += 3072 )
    {
        int count = min( 3072, m_surface.mesh.Count()-first );
        IMesh *mesh = materials->GetDynamicMesh( true, NULL, NULL, mat );
        CMeshBuilder mb;
        mb.Begin( mesh, MATERIAL_TRIANGLES, count/3 );
        for ( int i = first; i < first+count; ++i )
        {
            Vector pos = origin + m_surface.mesh[i].pos;
            const Vector &n = m_surface.mesh[i].normal;
            float edge = 1.f - fabsf( DotProduct(n,eye) );
            float glint = max(0.f,DotProduct(n,halfway));
            glint *= glint;
            glint *= glint;
            glint *= glint;
            float k = clamp( 0.42f + 0.28f*DotProduct(n,light) + 0.38f*edge*edge + 0.55f*glint*glint, 0.f, 1.f );
            mb.Position3fv( pos.Base() );
            mb.Color4ub( 17+235*k*k, 70+184*k, 123+132*k, 255 );
            mb.AdvanceVertex();
        }
        mb.End();
        mesh->Draw();
    }
    return 1;
}
