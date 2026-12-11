#ifndef C_PIXEL_VISIBILITY_H
#define C_PIXEL_VISIBILITY_H
#include "materialsystem/imaterialocclusionquery.h"
class Vector;
void PixelVisibility_Shutdown();

// Each instance owns a visible/full query pair. A negative result means that
// the caller should use its existing trace-based visibility test for now.
class CPixelVisibility
{
public:
 CPixelVisibility();
 ~CPixelVisibility();
 float Update( const Vector &position, float radius );
 void Reset();
private:
 MaterialOcclusionQueryHandle_t m_visible, m_total;
 int m_visiblePixels, m_totalPixels;
 bool m_pendingVisible, m_pendingTotal;
 float m_lastFraction;
};
#endif
