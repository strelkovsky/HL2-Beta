// PC VTF 7.3+ sprite sheets. Read just the resource dictionary and sheet,
// leaving image data and the texture lifetime to the material system.
#pragma once
#include "filesystem.h"

struct ParticleUV
{
	float u0, v0, u1, v1;
};

class CParticleSheet
{
public:
	struct Sequence
	{
		int count;
		ParticleUV frames[16];
	};

	const Sequence *Get( int n ) const
	{
		return n >= 0 && n < ARRAYSIZE( m_sequences ) && m_sequences[n].count ? &m_sequences[n] : NULL;
	}

	bool Load( const char *path )
	{
		memset( m_sequences, 0, sizeof( m_sequences ) );
		FileHandle_t file = filesystem->Open( path, "rb", "GAME" );
		if ( !file ) return false;
		bool ok = ReadSheet( file );
		filesystem->Close( file );
		if ( !ok ) memset( m_sequences, 0, sizeof( m_sequences ) );
		return ok;
	}

private:
	Sequence m_sequences[16];

	bool ReadSheet( FileHandle_t file )
	{
		unsigned int header[20];
		if ( filesystem->Read( header, sizeof( header ), file ) != sizeof( header ) ||
			memcmp( header, "VTF\0", 4 ) || header[1] != 7 || header[2] < 3 ||
			header[17] > 32 || header[3] < 80 + header[17] * 8 ) return false;
		for ( unsigned int i = 0; i < header[17]; ++i )
		{
			unsigned int resource[2];
			if ( filesystem->Read( resource, sizeof( resource ), file ) != sizeof( resource ) ) return false;
			if ( resource[0] != 0x10 ) continue; // VTF_RSRC_SHEET
			const unsigned int offset = resource[1], length = filesystem->Size( file );
			if ( offset < header[3] || offset > 0x7fffffff || offset > length || length-offset < 12 ) return false;
			filesystem->Seek( file, offset, FILESYSTEM_SEEK_HEAD );
			unsigned int sheet[3]; // byte length, version, sequence count
			if ( filesystem->Read( sheet, sizeof( sheet ), file ) != sizeof( sheet ) ||
				sheet[0] < 8 || sheet[0] > length-offset-4 || sheet[1] != 1 || sheet[2] > ARRAYSIZE( m_sequences ) ) return false;
			unsigned int remaining = sheet[0]-8;
			for ( unsigned int j = 0; j < sheet[2]; ++j )
			{
				unsigned int seq[4]; // sequence number, clamp, frames, total duration
				if ( remaining < sizeof( seq ) || filesystem->Read( seq, sizeof( seq ), file ) != sizeof( seq ) ||
					seq[0] >= ARRAYSIZE( m_sequences ) ) return false;
				remaining -= sizeof( seq );
				Sequence &out = m_sequences[seq[0]];
				if ( !seq[2] || seq[2] > ARRAYSIZE( out.frames ) || out.count ) return false;
				out.count = seq[2];
				for ( int k = 0; k < out.count; ++k )
				{
					// These effects use uniform frames and the first UV channel.
					struct { float duration; ParticleUV uv[4]; } frame;
					if ( remaining < sizeof( frame ) || filesystem->Read( &frame, sizeof( frame ), file ) != sizeof( frame ) ) return false;
					remaining -= sizeof( frame );
					out.frames[k] = frame.uv[0];
				}
			}
			return true;
		}
		return false;
	}
};
