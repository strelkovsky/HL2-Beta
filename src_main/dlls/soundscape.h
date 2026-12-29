//====== Copyright © 1996-2003, Valve Corporation, All rights reserved. =======
//
// Purpose: 
//
//=============================================================================

#ifndef SOUNDSCAPE_H
#define SOUNDSCAPE_H
#ifdef _WIN32
#pragma once
#endif


class CEnvSoundscape : public CPointEntity
{
public:
	DECLARE_CLASS( CEnvSoundscape, CPointEntity );

	CEnvSoundscape();

	bool KeyValue( const char *szKeyName, const char *szValue );
	void Spawn( void );
	void Precache( void );
	void Think( void );
	void WriteAudioParamsTo( audioparams_t &audio );
	bool InRangeOfPlayer( CBasePlayer *pPlayer );
	void DrawDebugGeometryOverlays( void );
	void InputEnable( inputdata_t &data ) { SetDisabled( false ); }
	void InputDisable( inputdata_t &data ) { SetDisabled( true ); }
	void InputToggleEnabled( inputdata_t &data ) { SetDisabled( !m_bDisabled ); }
	void SetDisabled( bool disabled );

	DECLARE_DATADESC();

	float	m_flRadius;
	float	m_flRange;
	string_t m_soundscapeName;
	int		m_soundscapeIndex;
	bool m_bDisabled;
	string_t m_positionNames[4];	
};


#endif // SOUNDSCAPE_H
