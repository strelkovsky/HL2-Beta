// SE2007-compatible include path for the shared base types.
#pragma once
#include "../basetypes.h"

template <typename T>
inline T AlignValue( T val, unsigned alignment )
{
	return (T)( ( (uintptr_t)val + alignment - 1 ) & ~( alignment - 1 ) );
}

enum ThreeState_t
{
	TRS_FALSE,
	TRS_TRUE,
	TRS_NONE,
};
