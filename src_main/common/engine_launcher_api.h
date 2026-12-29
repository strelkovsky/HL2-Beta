// engine/launcher interface
#if !defined( ENGINE_LAUNCHER_APIH )
#define ENGINE_LAUNCHER_APIH
#ifdef _WIN32
#pragma once
#endif

#include "interface.h"

#include "appframework/IAppSystem.h"

// The original beta ABI has Run at slot zero. Old launchers still request it.
#define VENGINE_LAUNCHER_API_VERSION_001 "VENGINE_LAUNCHER_API_VERSION001"

class IEngineAPI001
{
public:
	virtual bool Run( void *instance, char *basedir, CreateInterfaceFn launcherFactory ) = 0;
};

// SE2007 startup contract, limited to the data used by the beta engine.
struct StartupInfo_t
{
	void *m_pInstance;
	const char *m_pBaseDirectory;
};

enum
{
	RUN_OK = 0,
	RUN_RESTART,
};

#define VENGINE_LAUNCHER_API_VERSION "VENGINE_LAUNCHER_API_VERSION002"

class IEngineAPI : public IAppSystem
{
public:
	virtual void SetStartupInfo( StartupInfo_t &info ) = 0;
	virtual int Run() = 0;
};

#endif // ENGINE_LAUNCHER_APIH
