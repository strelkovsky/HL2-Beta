//
// vgui_int.h
//
// BILLY: 10-04-99
// Interface for engine interaction with vgui
//

#ifndef VGUI_INT_H
#define VGUI_INT_H

#ifdef _WIN32
#pragma once
#endif

void	VGui_Paint();


void	VGui_ClearConsole( void );
void	VGui_ShowConsole( void );
void	VGui_HideConsole( void );
int		VGui_IsConsoleVisible( void );
int		VGui_IsGameUIVisible( void );

int		VGui_IsDebugSystemVisible( void );

int		VGui_NeedSteamPassword(char *szAccountName, char *szUserName);
void	VGui_NotifyOfServerConnect(const char *game, int IP, int port);
void	VGui_NotifyOfServerDisconnect( void );
void	VGui_HideGameUI( void );
void	VGui_ConPrintf( const char *fmt, ...);
void	VGui_ConDPrintf( const char *fmt, ...);
void	VGui_ColorPrintf( Color& clr, const char *fmt, ...);


#endif









