#pragma once

#include "utlbuffer.h"

// BSP 19 wraps IVP polygon surfaces in a VPHY header.
static bool ConvertVPhysicsSolids( const byte *data, int size, int solidCount, CUtlBuffer &converted, int &convertedSolidCount )
{
	struct VPhysicsSolidHeader
	{
		char signature[4];
		unsigned short version;
		unsigned short type;
		int surfaceSize;
		float dragAxisAreas[3];
		int axisMapSize;
	};
	static_assert( sizeof( VPhysicsSolidHeader ) == 28, "VPHY polygon header layout" );

	const byte *end = data + size;
	convertedSolidCount = 0;
	for ( int i = 0; i < solidCount; ++i )
	{
		int solidSize;
		if ( end - data < static_cast<int>( sizeof( solidSize ) ) )
			return false;
		memcpy( &solidSize, data, sizeof( solidSize ) );
		data += sizeof( solidSize );
		if ( solidSize < 12 || solidSize > end - data )
			return false;

		VPhysicsSolidHeader header;
		memset( &header, 0, sizeof( header ) );
		memcpy( &header, data, min( solidSize, static_cast<int>( sizeof( header ) ) ) );
		if ( memcmp( header.signature, "VPHY", sizeof( header.signature ) ) != 0 || header.version != 0x100 )
			return false;

		// MOPP has a 12-byte header. A negative size marks its compact
		// surface for conversion by VPhysics and preserves the original indices.
		if ( header.type == 1 )
		{
			const int moppSize = header.surfaceSize;
			if ( moppSize < 48 || moppSize != solidSize - 12 || memcmp( data + 12 + 44, "MOPP", 4 ) != 0 )
				return false;
			converted.PutInt( -moppSize );
			converted.Put( data + 12, moppSize );
			++convertedSolidCount;
			data += solidSize;
			continue;
		}
		if ( header.type != 0 || solidSize < static_cast<int>( sizeof( header ) ) )
		{
			Warning( "Unsupported VPHY collision solid (version %u, type %u)\n", header.version, header.type );
			return false;
		}

		const int surfaceSize = header.surfaceSize;
		const int surfaceTagOffset = 44;
		if ( surfaceSize < surfaceTagOffset + 4 || surfaceSize > solidSize - static_cast<int>( sizeof( header ) ) )
			return false;

		const byte *surface = data + sizeof( header );
		if ( memcmp( surface + surfaceTagOffset, "IVPS", 4 ) != 0 )
			return false;

		converted.PutInt( surfaceSize );
		converted.Put( surface, surfaceSize );
		++convertedSolidCount;
		data += solidSize;
	}
	return data == end && converted.IsValid();
}

// Convert a model PHY payload and retain the trailing VPhysics key data.
inline bool ConvertVPhysicsModelData( const byte *data, int size, int solidCount, CUtlBuffer &converted )
{
 if ( solidCount <= 0 || solidCount > 1024 || size < 0 ) return false;
 int position = 0;
 for ( int i=0; i<solidCount; ++i )
 {
  if ( size - position < (int)sizeof(int) ) return false;
  int solidSize; memcpy( &solidSize, data + position, sizeof(solidSize) );
  position += sizeof(solidSize);
  if ( solidSize <= 0 || solidSize > size - position ) return false;
  position += solidSize;
 }
 if ( position >= size || data[size-1] != 0 ) return false;
 int convertedCount = 0;
 if ( !ConvertVPhysicsSolids( data, position, solidCount, converted, convertedCount ) || convertedCount != solidCount ) return false;
 converted.Put( data + position, size - position );
 return converted.IsValid();
}
