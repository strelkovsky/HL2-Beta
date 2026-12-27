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
	void InputEnable( inputdata_t & ) { m_bDisabled = false; }
	void InputDisable( inputdata_t & ) { m_bDisabled = true; m_flRange = 0; }
	void InputToggleEnabled( inputdata_t &data )
	{
		if ( m_bDisabled ) InputEnable(data);
		else InputDisable(data);
	}
	bool m_bDisabled;
	COutputEvent m_OnPlay;
	bool InRangeOfPlayer( CBasePlayer *pPlayer );
	void DrawDebugGeometryOverlays( void );

	DECLARE_DATADESC();

	float	m_flRadius;
	float	m_flRange;
	string_t m_soundscapeName;
	int		m_soundscapeIndex;
	string_t m_positionNames[4];	
};


#endif // SOUNDSCAPE_H
