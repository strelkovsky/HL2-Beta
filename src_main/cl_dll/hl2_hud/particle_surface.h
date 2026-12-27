#pragma once

struct FieldSample
{
    float value;
    Vector gradient;
    float best;
    const C_BaseEntity *owner;
};

// March a scalar field of particles. Each boundary cell is emitted once,
// even when a sculpture consists of multiple network pages.
class CParticleSurface
{
public:
    struct Vertex { Vector pos, normal; };
    CUtlVector<Vertex> mesh;
    CUtlVector<FieldSample> samples;
    int size[3], stride;
    Vector lo;
    float step, radius, facets;
    bool Init(Vector origin, Vector low, Vector hi, float spacing, float support, float faceting)
    {
        mesh.RemoveAll();
        lo = low;
        step = spacing;
        radius = support;
        facets = faceting;
        for ( int i = 0; i < 3; ++i )
        {
            lo[i] = floorf( (origin[i]+lo[i]-radius-step)/step ) * step - origin[i];
            size[i] = 3 + (int)((hi[i]+radius-lo[i])/step);
            if ( size[i] <= 0 || size[i] > 80 ) return false;
        }
        stride = size[0] * size[1];
        samples.SetCount( stride * size[2] );
        for ( int i = 0; i < samples.Count(); ++i )
        {
            samples[i].value = -0.34f;
            samples[i].gradient.Init();
            samples[i].best = 0;
            samples[i].owner = NULL;
        }
        return true;
    }
    void Add(Vector p,const C_BaseEntity *page)
    {
        p -= lo;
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
            FieldSample &s = samples[x + y*size[0] + z*stride];
            s.value += w*w*w;
            if ( w > s.best ) { s.best = w; s.owner = page; }
            s.gradient += delta * (w*w);
        }
    }
    void Build(const C_BaseEntity *owner)
    {
        const int offsets[] = { 0,1,size[0],size[0]+1,stride,stride+1,stride+size[0],stride+size[0]+1 };
        const int tetra[6][4] = { {0,1,3,7},{0,3,2,7},{0,2,6,7},{0,6,4,7},{0,4,5,7},{0,5,1,7} };
        Vector shift[8];
        for ( int i = 0; i < 8; ++i )
            shift[i].Init((i&1)*step,((i>>1)&1)*step,((i>>2)&1)*step);
        for ( int z = 0; z < size[2]-1; ++z )
        for ( int y = 0; y < size[1]-1; ++y )
        for ( int x = 0; x < size[0]-1; ++x )
        {
            const FieldSample *cell = &samples[x + y*size[0] + z*stride];
            int mask = 0;
            for ( int i = 0; i < 8; ++i )
                if ( cell[offsets[i]].value >= 0 ) mask |= 1<<i;
            if ( !mask || mask == 255 ) continue;
            int best = 0;
            for ( int j = 1; j < 8; ++j )
                if ( cell[offsets[j]].best > cell[offsets[best]].best ) best = j;
            if ( cell[offsets[best]].owner != owner ) continue;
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
                Vertex v[4];
                for ( int a = 0; a < ni; ++a )
                for ( int b = 0; b < no; ++b )
                {
                    int i = inside[a], j = outside[b];
                    const FieldSample &u = cell[offsets[i]], &w = cell[offsets[j]];
                    float f = u.value / (u.value - w.value);
                    Vertex &pt = v[a*no+b];
                    pt.pos = base + shift[i] + (shift[j]-shift[i])*f;
                    pt.normal = u.gradient + (w.gradient-u.gradient)*f;
                    VectorNormalize( pt.normal );
                }
                AddFace( v[0], v[1], v[2] );
                if ( ni == 2 ) AddFace( v[1], v[2], v[3] );
            }
        }
    }

    void AddFace( Vertex a, Vertex b, Vertex c )
    {
        Vector n = CrossProduct(b.pos-a.pos,c.pos-a.pos);
        if ( VectorNormalize(n) < 0.0001f ) return;
        bool reverse = DotProduct(n,a.normal+b.normal+c.normal) > 0;
        if ( !reverse ) n = -n;
        // Keep a little facet lighting in the otherwise smooth surface.
        a.normal = a.normal * (1-facets) + n * facets;
        b.normal = b.normal * (1-facets) + n * facets;
        c.normal = c.normal * (1-facets) + n * facets;
        mesh.AddToTail( a );
        mesh.AddToTail( reverse ? c : b );
        mesh.AddToTail( reverse ? b : c );
    }

};
