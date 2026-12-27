#include "cbase.h"
#include "view.h"
#include "ice_collision.h"
#include "materialsystem/imesh.h"
#include "materialsystem/imaterialsystem.h"
#include "tier0/memdbgon.h"

class C_IceSculpture : public C_BaseEntity
{
    DECLARE_CLASS( C_IceSculpture, C_BaseEntity );
    DECLARE_CLIENTCLASS();
public:
    bool TestCollision( const Ray_t &ray, unsigned int, trace_t &tr )
    {
        return TraceIce( ray, tr, GetAbsOrigin(), m_points, m_live );
    }
    void GetRenderBounds( Vector &mins, Vector &maxs )
    {
        mins = WorldAlignMins() - Vector( 4, 4, 4 );
        maxs = WorldAlignMaxs() + Vector( 4, 4, 4 );
    }
    int DrawModel( int flags );
    Vector m_points[ICE_PAGE];
    int m_live;
};

IMPLEMENT_CLIENTCLASS_DT( C_IceSculpture, DT_IceSculpture, CIceSculpture )
    RecvPropArray( RecvPropVector( RECVINFO( m_points[0] ) ), m_points ),
    RecvPropInt( RECVINFO( m_live ) ),
END_RECV_TABLE()

// Draw a batch of interlocking crystals. The stock client has no EP3
// surface renderer. Use the same cell centres as the movement traces.
int C_IceSculpture::DrawModel( int flags )
{
    if ( !m_live )
        return 0;
    static const Vector vertices[] = {
        Vector(-1,1.618f,0), Vector(1,1.618f,0), Vector(-1,-1.618f,0), Vector(1,-1.618f,0),
        Vector(0,-1,1.618f), Vector(0,1,1.618f), Vector(0,-1,-1.618f), Vector(0,1,-1.618f),
        Vector(1.618f,0,-1), Vector(1.618f,0,1), Vector(-1.618f,0,-1), Vector(-1.618f,0,1)
    };
    static const int faces[][3] = {
        {0,11,5},{0,5,1},{0,1,7},{0,7,10},{0,10,11},{1,5,9},{5,11,4},{11,10,2},
        {10,7,6},{7,1,8},{3,9,4},{3,4,2},{3,2,6},{3,6,8},{3,8,9},{4,9,5},
        {2,4,11},{6,2,10},{8,6,7},{9,8,1}
    };
    int count = 0;
    for ( int i = 0; i < ICE_PAGE; ++i )
        if ( m_live & (1<<i) ) ++count;
    IMaterial *mat = materials->FindMaterial( "debug/debugvertexcolor", NULL );
    IMesh *mesh = materials->GetDynamicMesh( true, NULL, NULL, mat );
    CMeshBuilder mb;
    mb.Begin( mesh, MATERIAL_TRIANGLES, count * 20 );
    for ( int i = 0; i < ICE_PAGE; ++i )
    {
        if ( !(m_live & (1<<i)) ) continue;
        Vector center = GetAbsOrigin() + m_points[i];
        Vector eye = MainViewOrigin() - center;
        VectorNormalize( eye );
        float scale = 5.0f + 0.28f * sinf( center.x + center.y * 1.7f );
        for ( int f = 0; f < 20; ++f )
        {
            Vector normal = vertices[faces[f][0]] + vertices[faces[f][1]] + vertices[faces[f][2]];
            VectorNormalize( normal );
            float rim = 1.0f - fabsf( DotProduct( eye, normal ) );
            float light = clamp( 0.37f + 0.27f * normal.z - 0.14f * normal.y + 0.5f * rim * rim, 0.0f, 1.0f );
            for ( int v = 2; v >= 0; --v )
            {
                const Vector &offset = vertices[faces[f][v]];
                Vector pos = center + offset * scale;
                float k = clamp( light + 0.08f * offset.z, 0.0f, 1.0f );
                mb.Position3fv( pos.Base() );
                mb.Color4ub( 24 + 211*k*k, 92 + 159*k, 158 + 97*k, 255 );
                mb.AdvanceVertex();
            }
        }
    }
    mb.End();
    mesh->Draw();
    return 1;
}
