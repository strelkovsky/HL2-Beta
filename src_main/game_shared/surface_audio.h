// Sound selection for legacy and SE2007 surface properties.
#ifndef SURFACE_AUDIO_H
#define SURFACE_AUDIO_H

struct SurfaceAudioSound
{
    unsigned short index;
    unsigned short count;
};

inline SurfaceAudioSound SurfaceImpactSound( const surfacedata_t &source, const surfacedata_t *hit, float speed )
{
    SurfaceAudioSound result = { source.impact, source.impactCount };
    if ( source.audio.impactHardCount )
    {
        result.index = source.audio.impactHard;
        result.count = source.audio.impactHardCount;
        if ( source.audio.impactSoftCount && hit &&
             ( hit->audio.hardnessFactor < source.audio.hardThreshold ||
               ( source.audio.hardVelocityThreshold > 0 && speed < source.audio.hardVelocityThreshold ) ) )
        {
            result.index = source.audio.impactSoft;
            result.count = source.audio.impactSoftCount;
        }
    }
    else if ( source.audio.impactSoftCount )
    {
        result.index = source.audio.impactSoft;
        result.count = source.audio.impactSoftCount;
    }
    return result;
}

inline SurfaceAudioSound SurfaceScrapeSound( const surfacedata_t &source, const surfacedata_t *hit )
{
    SurfaceAudioSound result = { source.scrape, source.scrapeCount };
    if ( source.audio.scrapeRoughCount )
    {
        result.index = source.audio.scrapeRough;
        result.count = source.audio.scrapeRoughCount;
        if ( source.audio.scrapeSmoothCount && hit && hit->audio.roughnessFactor < source.audio.roughThreshold )
        {
            result.index = source.audio.scrapeSmooth;
            result.count = source.audio.scrapeSmoothCount;
        }
    }
    else if ( source.audio.scrapeSmoothCount )
    {
        result.index = source.audio.scrapeSmooth;
        result.count = source.audio.scrapeSmoothCount;
    }
    return result;
}
#endif
