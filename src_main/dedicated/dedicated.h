//===== Copyright © 1996-2005, Valve Corporation, All rights reserved. ======//
//
// Purpose:
//
// Purpose: Defines a group of app systems that all have the same lifetime
// that need to be connected/initialized, etc. in a well-defined order
//
// $NoKeywords: $
//
//===========================================================================//

#ifndef DEDICATED_H
#define DEDICATED_H

#ifdef _WIN32
#pragma once
#endif

#ifndef _WIN32
class IDedicatedServerAPI001;
extern IDedicatedServerAPI001 *engine;
#else
#include "appframework/AppFramework.h"

class IDedicatedServerAPI;
extern IDedicatedServerAPI *engine;

class CDedicatedAppSystemGroup : public CSteamAppSystemGroup
{
public:
	virtual bool Create( );
	virtual bool PreInit( );
	virtual int Main( );
	virtual void PostShutdown();
	virtual void Destroy();

	// Used to chain to base class
	AppModule_t LoadModule( CreateInterfaceFn factory )
	{
		return CSteamAppSystemGroup::LoadModule( factory );
	}

	// Method to add various global singleton systems
	bool AddSystems( AppSystemInfo_t *pSystems )
	{
		return CSteamAppSystemGroup::AddSystems( pSystems );
	}

	void *FindSystem( const char *pInterfaceName )
	{
		return CSteamAppSystemGroup::FindSystem( pInterfaceName );
	}
};
#endif

#endif // DEDICATED_H
