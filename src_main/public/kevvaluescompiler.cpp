//====== Copyright © 1996-2005, Valve Corporation, All rights reserved. =======
//
// Purpose:
//
//=============================================================================
#include "keyvaluescompiler.h"
#include "filesystem.h"
#include "KeyValues.h"
#include "tier1/strtools.h"

bool CRunTimeKeyValuesStringTable::ReadStringTable( int numStrings, CUtlBuffer& buf )
{
	Assert( m_Strings.Count() == 0 );

	if ( numStrings <= 0 || numStrings > 32768 || numStrings > ( buf.TellPut() - buf.TellGet() ) / 4 )
		return false;

	const int *offsets = (const int *)buf.PeekGet();
	buf.SeekGet( CUtlBuffer::SEEK_HEAD, buf.TellGet() + numStrings * sizeof( int ) );
	int stringSize = buf.GetInt();

	// Read in the string table
	if ( stringSize <= 0 || stringSize > buf.TellPut() - buf.TellGet() || *(const char *)buf.PeekGet( stringSize - 1 ) )
		return false;
	m_Strings.EnsureCapacity( numStrings );
	int i;
	for ( i = 0 ; i < numStrings; ++i )
	{
		if ( offsets[i] < 0 || offsets[i] >= stringSize )
			return false;
		m_Strings.AddToTail( (const char *)buf.PeekGet( offsets[ i ] ) );
	}

	buf.SeekGet( CUtlBuffer::SEEK_HEAD, buf.TellGet() + stringSize );

	return true;
}

CCompiledKeyValuesReader::CCompiledKeyValuesReader( IFileSystem *pFileSystem )
	: m_pFileSystem( pFileSystem ), m_Dict( 0, 0, FileInfo_t::Less )
{
}

int CCompiledKeyValuesReader::First() const
{
	return m_Dict.FirstInorder();
}

int CCompiledKeyValuesReader::Next( int i ) const
{
	return m_Dict.NextInorder( i );
}

int CCompiledKeyValuesReader::InvalidIndex() const
{
	return m_Dict.InvalidIndex();
}

void CCompiledKeyValuesReader::GetFileName( int index, char *buf, size_t bufsize )
{
	Assert( buf );
	buf[ 0 ] = 0;
	FileNameHandle_t& handle = m_Dict[ index ].hFile;
	m_pFileSystem->String( handle, buf, bufsize );
}

bool CCompiledKeyValuesReader::LoadFile( char const *filename )
{
	int i;
	m_LoadBuffer.Purge();

	if ( !m_pFileSystem->ReadFile( filename, NULL, m_LoadBuffer ) || m_LoadBuffer.TellPut() < sizeof( KVHeader_t ) )
		return false;

	KVHeader_t header;
	m_LoadBuffer.Get( &header, sizeof( header ) );

	if ( header.fileid != COMPILED_KEYVALUES_ID )
	{
		return false;
	}

	if ( header.version != COMPILED_KEYVALUES_VERSION )
	{
		return false;
	}

	if ( !m_StringTable.ReadStringTable( header.numStrings, m_LoadBuffer ) )
	{
		return false;
	}

	// Now parse the data
	int dataCount = m_LoadBuffer.GetInt();
	if ( dataCount < 0 || dataCount > 32768 || dataCount > ( m_LoadBuffer.TellPut() - m_LoadBuffer.TellGet() ) / 7 )
		return false;
	m_Data.EnsureCapacity( dataCount );
	for ( i = 0; i < dataCount; ++i )
	{
		KVInfo_t info;
		info.key = m_LoadBuffer.GetShort();
		info.value = m_LoadBuffer.GetShort();
		info.SetParent( m_LoadBuffer.GetShort() );
		info.SetSubTree( m_LoadBuffer.GetChar() == 1 ? true : false );
		if ( info.key < 0 || info.key >= header.numStrings || info.value < 0 || info.value >= header.numStrings ||
			info.GetParent() < -1 || info.GetParent() >= i )
			return false;
		m_Data.AddToTail( info );
	}

	int fileCount = m_LoadBuffer.GetInt();
	if ( !m_LoadBuffer.IsValid() || fileCount < 0 || fileCount > 32768 || fileCount > ( m_LoadBuffer.TellPut() - m_LoadBuffer.TellGet() ) / 6 )
		return false;
	for ( i = 0; i < fileCount; ++i )
	{
		FileInfo_t kvf;
		short fileNameString = m_LoadBuffer.GetShort();
		if ( fileNameString < 0 || fileNameString >= header.numStrings )
			return false;

		kvf.hFile		= m_pFileSystem->FindOrAddFileName( m_StringTable.Lookup( fileNameString ) );
		kvf.nFirstIndex = m_LoadBuffer.GetShort();
		kvf.nCount		= m_LoadBuffer.GetShort();

		if ( !kvf.nCount )
			continue;
		if ( !kvf.hFile || kvf.nFirstIndex < 0 || kvf.nCount < 0 || kvf.nFirstIndex + kvf.nCount > dataCount )
			return false;
		for ( int n = kvf.nFirstIndex; n < kvf.nFirstIndex + kvf.nCount; ++n )
		{
			int parent = m_Data[n].GetParent();
			if ( parent != -1 && parent < kvf.nFirstIndex )
				return false;
		}
		m_Dict.Insert( kvf );
	}

	return true;
}

struct CreateHelper_t
{
	int			index;
	KeyValues	*kv;
	KeyValues	*tail;

	static bool Less( const CreateHelper_t& lhs, const CreateHelper_t& rhs )
	{
		return lhs.index < rhs.index;
	}
};

KeyValues *CCompiledKeyValuesReader::CreateFromData( const FileInfo_t& info )
{
	KeyValues *head = new KeyValues( "" );
	if ( CreateInPlaceFromData( *head, info ) )
	{
		return head;
	}
	else
	{
		head->deleteThis();
		return NULL;
	}
}

bool CCompiledKeyValuesReader::CreateInPlaceFromData( KeyValues& head, const FileInfo_t& info )
{
	int first = info.nFirstIndex;
	int num = info.nCount;

	KeyValues *root = NULL;
	KeyValues *tail = NULL;

	CUtlRBTree< CreateHelper_t, int >	helper( 0, 0, CreateHelper_t::Less );

	for ( int i = 0; i < num; ++i )
	{
		int offset = first + i;
		KVInfo_t& info = m_Data[ offset ];

		if ( info.GetParent() != -1 )
		{
			CreateHelper_t search;
			search.index = info.GetParent();
			int idx = helper.Find( search );
			if ( idx == helper.InvalidIndex() )
			{
				return NULL;
			}

			KeyValues *parent = helper[ idx ].kv;
			Assert( parent );

			KeyValues *sub = parent->CreateNewKey();
			sub->SetName( m_StringTable.Lookup( info.key ) );
			if ( !info.IsSubTree() )
			{
				sub->SetString( NULL, m_StringTable.Lookup( info.value ) );
			}

			CreateHelper_t insert;
			insert.index = offset;
			insert.kv = sub;

			helper.Insert( insert );
		}
		else
		{
			if ( !root )
			{
				root = &head;
				root->SetName( m_StringTable.Lookup( info.key ) );
				tail = root;

				CreateHelper_t insert;
				insert.index = offset;
				insert.kv = root;

				helper.Insert( insert );
			}
			else
			{
				CreateHelper_t insert;
				insert.index = offset;
				insert.kv = new KeyValues( m_StringTable.Lookup( info.key ) );

				helper.Insert( insert );

				tail->SetNextKey( insert.kv );
				tail = insert.kv;
			}
		}
	}
	return true;
}


bool CCompiledKeyValuesReader::InstanceInPlace( KeyValues& head, char const *kvfilename )
{
	char sz[ 512 ];
	Q_strncpy( sz, kvfilename, sizeof( sz ) );
	V_FixSlashes( sz );

	FileInfo_t search;
	search.hFile = m_pFileSystem->FindOrAddFileName( sz );

	int idx = m_Dict.Find( search );
	if ( idx == m_Dict.InvalidIndex() )
	{
		return false;
	}

	const FileInfo_t& info = m_Dict[ idx ];

	return CreateInPlaceFromData( head, info );
}

KeyValues *CCompiledKeyValuesReader::Instance( char const *kvfilename )
{
	char sz[ 512 ];
	Q_strncpy( sz, kvfilename, sizeof( sz ) );
	V_FixSlashes( sz );

	FileInfo_t search;
	search.hFile = m_pFileSystem->FindOrAddFileName( sz );

	int idx = m_Dict.Find( search );
	if ( idx == m_Dict.InvalidIndex() )
	{
		return NULL;
	}

	const FileInfo_t& info = m_Dict[ idx ];

	return CreateFromData( info );
}

bool CCompiledKeyValuesReader::LookupKeyValuesRootKeyName( char const *kvfilename, char *outbuf, size_t bufsize )
{
	char sz[ 512 ];
	Q_strncpy( sz, kvfilename, sizeof( sz ) );
	V_FixSlashes( sz );

	FileInfo_t search;
	search.hFile = m_pFileSystem->FindOrAddFileName( sz );

	int idx = m_Dict.Find( search );
	if ( idx == m_Dict.InvalidIndex() )
	{
		return false;
	}

	const FileInfo_t& info = m_Dict[ idx ];

	Q_strncpy( outbuf, m_StringTable.Lookup( m_Data[ info.nFirstIndex ].key ), bufsize );
	return true;
}
