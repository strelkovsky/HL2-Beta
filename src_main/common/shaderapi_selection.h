#pragma once

#include "vstdlib/icommandline.h"

// Keep launcher-owned and engine-owned material systems on the same backend.
inline const char *SelectShaderAPIDLL()
{
	if ( CommandLine()->FindParm( "-noshaderapi" ) )
		return "shaderapiempty.dll";
	if ( CommandLine()->FindParm( "-vulkan" ) )
		return "shaderapivulkan.dll";
	if ( CommandLine()->FindParm( "-dx12" ) )
		return "shaderapidx12.dll";
	return "shaderapidx9.dll";
}
