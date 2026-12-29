//========= Copyright © 2005-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose: perform initialization needed in most command line programs
//
//===================================================================================-=//

#include <tier0/platform.h>
#include <tier2/tier2.h>
#include <mathlib.h>
#include <vstdlib/icommandline.h>


void InitCommandLineProgram( int argc, char **argv )
{
	MathLib_Init( 1,1,1,0,false,true,true,true);
	CommandLine()->CreateCmdLine( argc, argv );
	InitDefaultFileSystem();
}
