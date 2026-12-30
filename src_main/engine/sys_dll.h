
//========= Copyright © 1996-2001, Valve LLC, All rights reserved. ============
//
// Purpose: Expose functions from sys_dll.cpp.
//
// $NoKeywords: $
//=============================================================================

#ifndef SYS_DLL_H
#define SYS_DLL_H

#include "interface.h"
extern CreateInterfaceFn physicsFactory;

// This factory gets to many of the major app-single systems,
// including the material system, vgui, vgui surface, the file system.
extern CreateInterfaceFn g_AppSystemFactory;
extern CreateInterfaceFn g_GameSystemFactory;

class IHammer;
extern IHammer *g_pHammer;

inline bool InEditMode()
{
	return g_pHammer != NULL;
}

void LoadEntityDLLs( const char *szBaseDir );
void UnloadEntityDLLs( void );

// This returns true if someone called Error() or Sys_Error() and we're exiting.
// Since we call exit() from inside those, some destructors need to be safe and not crash.
bool IsInErrorExit();
bool Sys_MessageBox(const char *title, const char *info, bool bShowOkAndCancel);

bool ServerDLL_Load();
void ServerDLL_Unload();

extern CreateInterfaceFn g_ServerFactory;

#endif


