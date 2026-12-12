// KeyValues and other buffers are allocated and destroyed by different Source DLLs.
// Use the SE2007 tier0 allocator with the signatures of the static Universal CRT.
#include "tier0/dbg.h"
#include "tier0/memalloc.h"
#include "tier0/memdbgoff.h"
#include <errno.h>
#include <string.h>

extern "C"
{
void *malloc( size_t bytes ) { return g_pMemAlloc->Alloc( bytes ); }
void free( void *ptr ) { if ( ptr ) g_pMemAlloc->Free( ptr ); }
void *realloc( void *ptr, size_t bytes )
{
	if ( !ptr )
		return malloc( bytes );
	if ( !bytes )
	{
		free( ptr );
		return nullptr;
	}
	return g_pMemAlloc->Realloc( ptr, bytes );
}
size_t _msize( void *ptr ) { return g_pMemAlloc->GetSize( ptr ); }
void *_recalloc( void *ptr, size_t count, size_t size )
{
	if ( size && count > static_cast<size_t>( -1 ) / size )
	{
		errno = ENOMEM;
		return nullptr;
	}
	const size_t previous = ptr ? _msize( ptr ) : 0;
	const size_t bytes = count * size;
	void *result = realloc( ptr, bytes );
	if ( result && bytes > previous )
		memset( static_cast<char *>( result ) + previous, 0, bytes - previous );
	return result;
}
void *calloc( size_t count, size_t size ) { return _recalloc( nullptr, count, size ); }

void *_malloc_base( size_t bytes ) { return malloc( bytes ); }
void _free_base( void *ptr ) { free( ptr ); }
void *_realloc_base( void *ptr, size_t bytes ) { return realloc( ptr, bytes ); }
void *_calloc_base( size_t count, size_t size ) { return calloc( count, size ); }
void *_recalloc_base( void *ptr, size_t count, size_t size ) { return _recalloc( ptr, count, size ); }
size_t _msize_base( void *ptr ) noexcept { return _msize( ptr ); }

// VGui_InitInterfacesList uses the SE2007 _heapmin convention to detect this module.
int _heapmin() { return g_pMemAlloc != nullptr; }
}
