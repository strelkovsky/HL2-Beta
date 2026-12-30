//========= Copyright © 1996-2000, Valve LLC, All rights reserved. ============
//
// Purpose: Defines the interface that the GameUI dll exports
//
// $NoKeywords: $
//=============================================================================

#ifndef GAMEUI_INTERFACE_H
#define GAMEUI_INTERFACE_H
#pragma once

#include "GameUI/IGameUI.h"

#include <vgui_controls/Panel.h>
#include <vgui_controls/PHandle.h>

class IGameClientExports;

//-----------------------------------------------------------------------------
// Purpose: Implementation of GameUI's exposed interface 
//-----------------------------------------------------------------------------
class CGameUI : public IGameUI
{
public:
	CGameUI();
	~CGameUI();

	virtual void Initialize( CreateInterfaceFn appFactory );
	virtual void Connect( CreateInterfaceFn gameFactory );
	virtual void Start();
	virtual void Shutdown();
	virtual void RunFrame();
	virtual void PostInit();

	// Engine wrappers for activating / hiding the gameUI
	void ActivateGameUI();
	void HideGameUI();
	bool IsGameUIActive();

	virtual void SetLoadingBackgroundDialog( vgui::VPANEL panel );

	// Bonus maps interfaces
	virtual void BonusMapUnlock( const char *pchFileName = NULL, const char *pchMapName = NULL ) {}
	virtual void BonusMapComplete( const char *pchFileName = NULL, const char *pchMapName = NULL ) {}
	virtual void BonusMapChallengeUpdate( const char *pchFileName, const char *pchMapName, const char *pchChallengeName, int iBest ) {}
	virtual void BonusMapChallengeNames( char *pchFileName, char *pchMapName, char *pchChallengeName )
	{
		if ( pchFileName ) *pchFileName = 0;
		if ( pchMapName ) *pchMapName = 0;
		if ( pchChallengeName ) *pchChallengeName = 0;
	}
	virtual void BonusMapChallengeObjectives( int &iBronze, int &iSilver, int &iGold ) { iBronze = iSilver = iGold = 0; }
	virtual void BonusMapDatabaseSave( void ) {}
	virtual int BonusMapNumAdvancedCompleted( void ) { return 0; }
	virtual void BonusMapNumMedals( int piNumMedals[ 3 ] ) { if ( piNumMedals ) piNumMedals[0] = piNumMedals[1] = piNumMedals[2] = 0; }

	// notifications
	virtual void OnGameUIActivated();
	virtual void OnGameUIHidden();
	virtual void OLD_OnConnectToServer( const char *game, int IP, int port );	// OLD: use OnConnectToServer2
	virtual void OnConnectToServer2( const char *game, int IP, int connectionPort, int queryPort );
	virtual void OnDisconnectFromServer( uint8 eSteamLoginFailure );
	virtual void OnLevelLoadingStarted( bool bShowProgressDialog );
	virtual void OnLevelLoadingFinished( bool bError, const char *failureReason, const char *extendedReason );
	virtual void OnDisconnectFromServer_OLD( uint8 eSteamLoginFailure, const char *username ) { OnDisconnectFromServer( eSteamLoginFailure ); }

	// progress
	virtual bool UpdateProgressBar(float progress, const char *statusText);
	// Shows progress desc, returns previous setting... (used with custom progress bars )
	virtual bool SetShowProgressText( bool show );

	// brings up the new game dialog
	virtual void ShowNewGameDialog( int chapter );

	// Xbox 360
	virtual void SessionNotification( const int notification, const int param = 0 ) {}
	virtual void SystemNotification( const int notification ) {}
	virtual void ShowMessageDialog( const uint nType, vgui::Panel *pOwner = NULL ) {}
	virtual void UpdatePlayerInfo( uint64 nPlayerId, const char *pName, int nTeam, byte cVoiceState, int nPlayersNeeded, bool bHost ) {}
	virtual void SessionSearchResult( int searchIdx, void *pHostData, XSESSION_SEARCHRESULT *pResult, int ping ) {}
	virtual void OnCreditsFinished( void ) {}

	virtual bool ValidateStorageDevice( int *pStorageDeviceValidated ) { return true; }

	virtual void SetProgressOnStart();

	void ShowLoadingBackgroundDialog();
	void HideLoadingBackgroundDialog();
	bool HasLoadingBackgroundDialog();

private:
	void SendConnectedToGameMessage();
	bool FindPlatformDirectory(char *platformDir, int bufferSize);

	void StartProgressBar();
	bool ContinueProgressBar(float progressFraction);
	void StopProgressBar(bool bError, const char *failureReason, const char *extendedReason = NULL);
	bool SetProgressBarStatusText(const char *statusText);

	CreateInterfaceFn m_GameFactory;

	bool m_bTryingToLoadFriends : 1;
	bool m_bActivatedUI : 1;
	bool m_bOpenProgressOnStart : 1;

	int m_iGameIP;
	int m_iGameConnectionPort;
	int m_iGameQueryPort;

	char m_szPreviousStatusText[128];
	char m_szPlatformDir[260];
};

// Purpose: singleton accessor
extern CGameUI &GameUI();

// expose client interface
extern IGameClientExports *GameClientExports();


#endif // GAMEUI_INTERFACE_H
