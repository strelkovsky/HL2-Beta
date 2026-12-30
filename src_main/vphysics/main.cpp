#ifdef _WIN32

#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#endif	// _WIN32
#include <unordered_map>
#include <unordered_set>
#include "mathlib.h"
#include "utlvector.h"
#include "vphysics_internal.h"

#ifdef _WIN32
HMODULE	gPhysicsDLLHandle;

#pragma warning (disable:4100)

BOOL WINAPI DllMain( HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpvReserved )
{
 	if ( fdwReason == DLL_PROCESS_ATTACH )
    {
		MathLib_Init( 2.2f, 2.2f, 0.0f, 2.0f, false, false, false, false );
		// store out module handle
		gPhysicsDLLHandle = (HMODULE)hinstDLL;
	}
	else if ( fdwReason == DLL_PROCESS_DETACH )
    {
    }
	return TRUE;
}

#endif		// _WIN32


#include "interface.h"
#include "vphysics_interface.h"
#include "vphysics/object_hash.h"
#include "vphysics/collision_set.h"

extern IPhysicsEnvironment *CreatePhysicsEnvironment( void );

class CPhysicsObjectPairHash : public IPhysicsObjectPairHash
{
public:
	void AddObjectPair( void *pObject0, void *pObject1 )
	{
		m_Pairs[pObject0].insert( pObject1 );
		m_Pairs[pObject1].insert( pObject0 );
	}

	void RemoveObjectPair( void *pObject0, void *pObject1 )
	{
		RemoveObject( pObject0, pObject1 );
		RemoveObject( pObject1, pObject0 );
	}

	bool IsObjectPairInHash( void *pObject0, void *pObject1 )
	{
		auto it = m_Pairs.find( pObject0 );
		return it != m_Pairs.end() && it->second.count( pObject1 ) != 0;
	}

	void RemoveAllPairsForObject( void *pObject0 )
	{
		auto it = m_Pairs.find( pObject0 );
		if ( it == m_Pairs.end() )
			return;

		for ( void *pObject : it->second )
		{
			if ( pObject != pObject0 )
				RemoveObject( pObject, pObject0 );
		}
		m_Pairs.erase( it );
	}

	bool IsObjectInHash( void *pObject0 )
	{
		return m_Pairs.count( pObject0 ) != 0;
	}

	int GetPairCountForObject( void *pObject0 )
	{
		auto it = m_Pairs.find( pObject0 );
		return it != m_Pairs.end() ? (int)it->second.size() : 0;
	}

	int GetPairListForObject( void *pObject0, int nMaxCount, void **ppObjectList )
	{
		auto it = m_Pairs.find( pObject0 );
		if ( it == m_Pairs.end() )
			return 0;

		int nCount = 0;
		for ( void *pObject : it->second )
		{
			if ( nCount >= nMaxCount )
				break;
			ppObjectList[nCount++] = pObject;
		}
		return nCount;
	}

private:
	void RemoveObject( void *pObject0, void *pObject1 )
	{
		auto it = m_Pairs.find( pObject0 );
		if ( it != m_Pairs.end() && it->second.erase( pObject1 ) && it->second.empty() )
			m_Pairs.erase( it );
	}

	std::unordered_map< void *, std::unordered_set< void * > > m_Pairs;
};

class CPhysicsCollisionSet : public IPhysicsCollisionSet
{
public:
	void EnableCollisions( int index0, int index1 )
	{
		if ( (unsigned)index0 < 32 && (unsigned)index1 < 32 )
		{
			m_Collisions[index0] |= 1u << index1;
			m_Collisions[index1] |= 1u << index0;
		}
	}

	void DisableCollisions( int index0, int index1 )
	{
		if ( (unsigned)index0 < 32 && (unsigned)index1 < 32 )
		{
			m_Collisions[index0] &= ~( 1u << index1 );
			m_Collisions[index1] &= ~( 1u << index0 );
		}
	}

	bool ShouldCollide( int index0, int index1 )
	{
		return (unsigned)index0 < 32 && (unsigned)index1 < 32 && ( m_Collisions[index0] & ( 1u << index1 ) ) != 0;
	}

private:
	unsigned int m_Collisions[32] = {};
};

class CPhysicsInterface : public CBaseAppSystem< IPhysics >
{
public:
	virtual void *QueryInterface( const char *pInterfaceName )
	{
		CreateInterfaceFn factory = Sys_GetFactoryThis();
		return factory( pInterfaceName, NULL );
	}

	virtual void Shutdown()
	{
		DestroyAllCollisionSets();
	}

	virtual	IPhysicsEnvironment *CreateEnvironment( void )
	{
		IPhysicsEnvironment *pEnvironment = CreatePhysicsEnvironment();
		m_envList.AddToTail( pEnvironment );
		return pEnvironment;
	}

	void DestroyEnvironment( IPhysicsEnvironment *pEnvironment )
	{
		m_envList.FindAndRemove( pEnvironment );
		delete pEnvironment;
	}

	virtual IPhysicsEnvironment		*GetActiveEnvironmentByIndex( int index )
	{
		if ( index < 0 || index >= m_envList.Count() )
			return NULL;

		return m_envList[index];
	}

	virtual IPhysicsObjectPairHash *CreateObjectPairHash()
	{
		return new CPhysicsObjectPairHash;
	}

	virtual void DestroyObjectPairHash( IPhysicsObjectPairHash *pHash )
	{
		delete pHash;
	}

	virtual IPhysicsCollisionSet *FindOrCreateCollisionSet( unsigned int id, int maxElementCount )
	{
		if ( !id || maxElementCount <= 0 || maxElementCount > 32 )
			return NULL;

		return &m_CollisionSets[id];
	}

	virtual IPhysicsCollisionSet *FindCollisionSet( unsigned int id )
	{
		auto it = m_CollisionSets.find( id );
		return it == m_CollisionSets.end() ? NULL : &it->second;
	}

	virtual void DestroyAllCollisionSets()
	{
		m_CollisionSets.clear();
	}

private:
	std::unordered_map< unsigned int, CPhysicsCollisionSet > m_CollisionSets;
	CUtlVector< IPhysicsEnvironment *>	m_envList;
};


static CPhysicsInterface g_MainDLLInterface;
IPhysics *g_PhysicsInternal = &g_MainDLLInterface;
EXPOSE_SINGLE_INTERFACE_GLOBALVAR( CPhysicsInterface, IPhysics, VPHYSICS_INTERFACE_VERSION, g_MainDLLInterface );
