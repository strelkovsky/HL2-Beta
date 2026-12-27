#include "cbase.h"
#include "view.h"
#include "ice_collision.h"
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
    struct IceVertex { Vector pos, normal; };
    CUtlVector<IceVertex> m_mesh;
    bool m_dirty;
    void Rebuild();
    void AddFace( IceVertex a, IceVertex b, IceVertex c );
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
struct IceSample
{
    float value;
    Vector gradient;
    float best;
    const C_IceSculpture *owner;
};

void C_IceSculpture::Rebuild()
{
    m_dirty = false;
    m_mesh.RemoveAll();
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
    int size[3];
    for ( int i = 0; i < 3; ++i )
    {
        lo[i] = floorf( (origin[i]+lo[i]-radius-step)/step ) * step - origin[i];
        size[i] = 3 + (int)((hi[i]+radius-lo[i])/step);
        if ( size[i] <= 0 || size[i] > 80 ) return;
    }
    const int stride = size[0] * size[1];
    CUtlVector<IceSample> samples;
    samples.SetCount( stride * size[2] );
    for ( int i = 0; i < samples.Count(); ++i )
    {
        samples[i].value = -0.34f;
        samples[i].gradient.Init();
        samples[i].best = 0;
        samples[i].owner = NULL;
    }
    // All pages sample the same world grid. Assign each boundary cube to
    // its strongest contributor, so adjacent pages share normals and edges.
    for ( int k = 0; k < s_pages.Count(); ++k )
    {
        C_IceSculpture *page = s_pages[k];
        if ( !page->m_live || !Near(page) ) continue;
        for ( int i = 0; i < ICE_PAGE; ++i )
        {
            if ( !(page->m_live & (1<<i)) ) continue;
            Vector p = (page->GetAbsOrigin()-origin) + page->m_points[i] - lo;
            int a[3], b[3];
            for ( int j = 0; j < 3; ++j )
            {
                a[j] = max(0,(int)((p[j]-radius)/step));
                b[j] = min(size[j]-1,(int)((p[j]+radius)/step));
            }
            for ( int z = a[2]; z <= b[2]; ++z )
            for ( int y = a[1]; y <= b[1]; ++y )
            for ( int x = a[0]; x <= b[0]; ++x )
            {
                Vector delta = Vector(x*step,y*step,z*step) - p;
                float w = 1.f - delta.LengthSqr() / (radius*radius);
                if ( w <= 0 ) continue;
                IceSample &s = samples[x + y*size[0] + z*stride];
                s.value += w*w*w;
                if ( w > s.best ) { s.best = w; s.owner = page; }
                s.gradient += delta * (w*w);
            }
        }

    }
    const int offsets[] = { 0,1,size[0],size[0]+1,stride,stride+1,stride+size[0],stride+size[0]+1 };
    const int tetra[6][4] = { {0,1,3,7},{0,3,2,7},{0,2,6,7},{0,6,4,7},{0,4,5,7},{0,5,1,7} };
    Vector shift[8];
    for ( int i = 0; i < 8; ++i )
        shift[i].Init((i&1)*step,((i>>1)&1)*step,((i>>2)&1)*step);
    for ( int z = 0; z < size[2]-1; ++z )
    for ( int y = 0; y < size[1]-1; ++y )
    for ( int x = 0; x < size[0]-1; ++x )
    {
        const IceSample *cell = &samples[x + y*size[0] + z*stride];
        int mask = 0;
        for ( int i = 0; i < 8; ++i )
            if ( cell[offsets[i]].value >= 0 ) mask |= 1<<i;
        if ( !mask || mask == 255 ) continue;
        int best = 0;
        for ( int j = 1; j < 8; ++j )
            if ( cell[offsets[j]].best > cell[offsets[best]].best ) best = j;
        if ( cell[offsets[best]].owner != this ) continue;
        Vector base = lo + Vector(x*step,y*step,z*step);
        for ( int t = 0; t < 6; ++t )
        {
            int inside[4], outside[4], ni = 0, no = 0;
            for ( int j = 0; j < 4; ++j )
            {
                int id = tetra[t][j];
                if ( mask & (1<<id) ) inside[ni++] = id;
                else outside[no++] = id;
            }
            if ( !ni || !no ) continue;
            IceVertex v[4];
            for ( int a = 0; a < ni; ++a )
            for ( int b = 0; b < no; ++b )
            {
                int i = inside[a], j = outside[b];
                const IceSample &u = cell[offsets[i]], &w = cell[offsets[j]];
                float f = u.value / (u.value - w.value);
                IceVertex &pt = v[a*no+b];
                pt.pos = base + shift[i] + (shift[j]-shift[i])*f;
                pt.normal = u.gradient + (w.gradient-u.gradient)*f;
                VectorNormalize( pt.normal );
            }
            AddFace( v[0], v[1], v[2] );
            if ( ni == 2 ) AddFace( v[1], v[2], v[3] );
        }
    }
}

void C_IceSculpture::AddFace( IceVertex a, IceVertex b, IceVertex c )
{
    Vector n = CrossProduct(b.pos-a.pos,c.pos-a.pos);
    if ( VectorNormalize(n) < 0.0001f ) return;
    bool reverse = DotProduct(n,a.normal+b.normal+c.normal) > 0;
    if ( !reverse ) n = -n;
    // Keep a little facet lighting in the otherwise smooth surface.
    a.normal = a.normal * 0.78f + n * 0.22f;
    b.normal = b.normal * 0.78f + n * 0.22f;
    c.normal = c.normal * 0.78f + n * 0.22f;
    m_mesh.AddToTail( a );
    m_mesh.AddToTail( reverse ? c : b );
    m_mesh.AddToTail( reverse ? b : c );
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
    for ( int first = 0; first < m_mesh.Count(); first += 3072 )
    {
        int count = min( 3072, m_mesh.Count()-first );
        IMesh *mesh = materials->GetDynamicMesh( true, NULL, NULL, mat );
        CMeshBuilder mb;
        mb.Begin( mesh, MATERIAL_TRIANGLES, count/3 );
        for ( int i = first; i < first+count; ++i )
        {
            Vector pos = origin + m_mesh[i].pos;
            const Vector &n = m_mesh[i].normal;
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
