//========= Copyright © 1996-2001, Valve LLC, All rights reserved. ============
//
// Purpose: 
//
// $NoKeywords: $
//=============================================================================

#include "NewGameDialog.h"

#include "EngineInterface.h"
#include <vgui_controls/Button.h>
#include <vgui_controls/CheckButton.h>
#include <KeyValues.h>
#include <vgui_controls/Label.h>
#include <vgui/ISurface.h>
#include <vgui/ISystem.h>
#include <vgui/IScheme.h>
#include <vgui/ILocalize.h>
#include <vgui/IInput.h>
#include <vgui_controls/Controls.h>
#include <FileSystem.h>
#include <stdlib.h>
#include <string.h>
#include <vgui_controls/RadioButton.h>
#include <stdio.h>
#include "ModInfo.h"

using namespace vgui;

#include "GameUI_Interface.h"
#include "taskframe.h"

// memdbgon must be the last include file in a .cpp file!!!
#include <tier0/memdbgon.h>

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

// SE2007 fades a black backdrop in over 0.5 s and out over 2 s.
class CChapterBackdrop : public Panel
{
public:
 CChapterBackdrop( VPANEL parent ) : Panel( NULL, "ChapterBackdrop" ), m_alpha( 0.0 ), m_startAlpha( 0.0 ), m_targetAlpha( 0.0 ), m_startTime( 0.0 ), m_duration( 0.0 )
 {
  SetParent( parent );
  MakePopup( false );
  SetMouseInputEnabled( false );
  SetKeyBoardInputEnabled( false );
  SetPaintBackgroundEnabled( true );
  SetPaintEnabled( false );
  SetPaintBorderEnabled( false );
  SetVisible( true );
 }
 void FadeTo( double target, double duration )
 {
  UpdateAlpha();
  m_startAlpha = m_alpha;
  m_targetAlpha = target;
  m_startTime = vgui::system()->GetCurrentTime();
  m_duration = duration;
  if ( target > 0.0 ) MoveToFront();
 }
 virtual void OnThink()
 {
  Panel::OnThink();
  int wide, tall; surface()->GetScreenSize( wide, tall );
  SetBounds( 0, 0, wide, tall );
  UpdateAlpha();
  Repaint();
  if ( m_targetAlpha == 0.0 && m_alpha <= 0.0 ) MarkForDeletion();
 }
 virtual void PaintBackground()
 {
  int wide, tall; GetSize( wide, tall );
  surface()->DrawSetColor( 0, 0, 0, static_cast<int>( m_alpha ) );
  surface()->DrawFilledRect( 0, 0, wide, tall );
 }
private:
 void UpdateAlpha()
 {
  if ( m_duration <= 0.0 ) return;
  double t = (vgui::system()->GetCurrentTime() - m_startTime) / m_duration;
  if ( t < 0.0 ) t = 0.0;
  if ( t > 1.0 ) t = 1.0;
  m_alpha = m_startAlpha + (m_targetAlpha - m_startAlpha) * t;
 }
 double m_alpha, m_startAlpha, m_targetAlpha, m_startTime, m_duration;
};
static vgui::DHANDLE<CChapterBackdrop> g_hChapterBackdrop;
// PC chapter cards adapted from SE2007's NewGameDialog.
class CChapterCard : public vgui::Panel
{
public:
 CChapterCard( vgui::Panel *parent, CNewGameDialog *owner ) : Panel( parent, "ChapterCard" ), m_owner( owner ), m_index( -1 ), m_texture( -1 ), m_selected( false ), m_unlocked( false ), m_alpha( 255 ),
  m_textColor(255,255,255,255), m_fillColor(0,0,0,255), m_selectedColor(255,155,0,255), m_disabledColor(128,128,128,196)
 {
  SetSize( 172, 146 );
  m_number = new Label( this, "ChapterLabel", "" ); m_number->SetBounds( 0, 4, 172, 20 ); m_number->SetPaintBackgroundEnabled( false ); m_number->SetMouseInputEnabled( false );
  m_name = new Label( this, "ChapterNameLabel", "" ); m_name->SetBounds( 0, 20, 172, 20 ); m_name->SetPaintBackgroundEnabled( false ); m_name->SetMouseInputEnabled( false );
 }
 void SetCardAlpha( int alpha ) { m_alpha = alpha; UpdateColors(); Repaint(); }
 void SetChapter( int index, const char *file, bool unlocked, bool selected )
 {
  m_index = index; m_unlocked = unlocked; m_selected = selected;
  char id[32]; strncpy( id, file + 7, sizeof(id)-1 ); id[sizeof(id)-1]=0; char *ext = strrchr( id, '.' ); if ( ext ) *ext = 0;
  wchar_t number[32], text[96]; localize()->ConvertANSIToUnicode( id, number, sizeof(number) );
  const wchar_t *chapter = localize()->Find( "#NewGameUI_Chapter" );
  _snwprintf( text, ARRAYSIZE(text)-1, L"%s %s", chapter ? chapter : L"CHAPTER", number ); text[ARRAYSIZE(text)-1]=0; m_number->SetText( text );
  char token[80]; _snprintf( token, sizeof(token), "#ChapterUI_%s", id ); token[sizeof(token)-1]=0; m_name->SetText( unlocked ? token : "" );
  UpdateColors();
  if ( m_texture < 0 ) m_texture = surface()->CreateNewTextureID();
  char material[128]; _snprintf( material, sizeof(material), "vgui/chapters/chapter%s", id ); material[sizeof(material)-1]=0;
  surface()->DrawSetTextureFile( m_texture, material, true, false ); Repaint();
 }
 virtual void ApplySchemeSettings( IScheme *scheme )
 {
  Panel::ApplySchemeSettings( scheme );
  HFont chapterFont = scheme->GetFont( "UiBold", IsProportional() );
  m_number->SetFont( chapterFont ); m_name->SetFont( chapterFont );
  m_textColor = scheme->GetColor( "NewGame.TextColor", Color(255,255,255,255) );
  m_fillColor = scheme->GetColor( "NewGame.FillColor", Color(0,0,0,255) );
  m_selectedColor = scheme->GetColor( "NewGame.SelectionColor", Color(255,155,0,255) );
  m_disabledColor = scheme->GetColor( "NewGame.DisabledColor", Color(128,128,128,196) );
  UpdateColors();
 }
 virtual void PaintBackground()
 {
  // Child labels may have just reapplied their scheme after the card did.
  UpdateColors();
  Color background = !m_unlocked ? m_disabledColor : (m_selected ? m_selectedColor : m_fillColor);
  background[3] = background[3] * m_alpha / 255;
  surface()->DrawSetColor( background ); surface()->DrawFilledRect( 0, 40, 168, 146 );
  surface()->DrawSetColor( 255,255,255,(m_unlocked ? 255 : 128) * m_alpha / 255 ); surface()->DrawSetTexture( m_texture ); surface()->DrawTexturedSubRect( 10, 50, 162, 136, 0.0f, 0.0f, 152.0f / 256.0f, 86.0f / 128.0f );
 }
 virtual void OnMousePressed( MouseCode code ) { if ( m_unlocked ) m_owner->SelectChapter( m_index, false ); }
 virtual void OnMouseDoublePressed( MouseCode code ) { if ( m_unlocked ) m_owner->SelectChapter( m_index, true ); }
private:
 void UpdateColors()
 {
  Color color = !m_unlocked ? m_disabledColor : (m_selected ? m_selectedColor : m_textColor);
  color[3] = color[3] * m_alpha / 255;
  m_number->SetFgColor( color ); m_name->SetFgColor( color );
 }
 CNewGameDialog *m_owner; Label *m_number, *m_name; int m_index, m_texture; bool m_selected, m_unlocked; int m_alpha;
 Color m_textColor, m_fillColor, m_selectedColor, m_disabledColor;
};
static int __cdecl CompareChapterFiles( const void *left, const void *right )
{
 const char *a = (const char *)left, *b = (const char *)right; int x = atoi( a + 7 ), y = atoi( b + 7 );
 if ( x != y ) return x < y ? -1 : 1; return _stricmp( a, b );
}
void CNewGameDialog::CreateChapterDialog()
{
 m_nChapterCount = 0; m_nSelectedChapter = 0; m_nChapterPage = 0;
 // The old base panel already darkens a running level; avoid darkening it twice.
 const char *level = engine->GetLevelName();
 const ConVar *background = cvar->FindVar( "map_background_active" );
 if ( !level || !*level || (background && background->GetBool()) )
 {
  if ( !g_hChapterBackdrop.Get() )
   g_hChapterBackdrop = new CChapterBackdrop( GetParent()->GetParent()->GetVPanel() );
  m_hChapterBackdrop = g_hChapterBackdrop.Get();
  m_hChapterBackdrop->FadeTo( 128.0, 0.5 );
 }
 m_bChapterScrolling = false; m_nChapterScrollDirection = 0; m_flChapterScrollStart = 0.0;
 FileFindHandle_t handle = FILESYSTEM_INVALID_FIND_HANDLE;
 const char *file = filesystem()->FindFirst( "cfg/chapter*.cfg", &handle );
 while ( file && m_nChapterCount < ARRAYSIZE(m_chapters) )
 {
  char path[80]; _snprintf( path, sizeof(path), "cfg/%s", file ); path[sizeof(path)-1]=0;
  FileHandle_t f = filesystem()->Open( path, "rb", "MOD" );
  if ( f ) { if ( filesystem()->Size( f ) > 0 ) { strncpy( m_chapters[m_nChapterCount], file, 31 ); m_chapters[m_nChapterCount++][31]=0; } filesystem()->Close( f ); }
  file = filesystem()->FindNext( handle );
 }
 if ( handle != FILESYSTEM_INVALID_FIND_HANDLE ) filesystem()->FindClose( handle );
 qsort( m_chapters, m_nChapterCount, sizeof(m_chapters[0]), CompareChapterFiles );
 SetBounds( 0, 0, 600, 296 );
 m_pChapterNext = new Button( this, "Next", "#NewGameUI_Next" ); m_pChapterNext->SetCommand( "Next" );
 m_pChapterPrev = new Button( this, "Prev", "#NewGameUI_Prev" ); m_pChapterPrev->SetCommand( "Prev" );
 m_pChapterPlay = new Button( this, "Play", "#NewGameUI_Start" ); m_pChapterPlay->SetCommand( "Play" );
 Button *cancel = new Button( this, "Cancel", "#GameUI_Cancel" ); cancel->SetCommand( "Close" );
 LoadControlSettings( "Resource/NewGameChapters.res" );
 // Match the plain title and close button in Orange Box.
 SetMenuButtonVisible( false );
 SetCloseButtonVisible( true );
 SetTitle( "#NewGameUI_Title", true );
 // Clip the outgoing and incoming cards to the same viewport.
 m_pChapterViewport = new Panel( this, "ChapterViewport" );
 m_pChapterViewport->SetBounds( 24, 42, 548, 146 );
 m_pChapterViewport->SetPaintBackgroundEnabled( false );
 m_pChapterViewport->SetPaintEnabled( false );
 for ( int i=0; i<6; ++i )
 {
  m_cards[i] = new CChapterCard( m_pChapterViewport, this );
  m_cards[i]->SetPos( (i % 3) * 188, 0 );
  if ( i >= 3 ) m_cards[i]->SetVisible( false );
 }
 RefreshChapters();
}
void CNewGameDialog::RefreshChapters()
{
 const ConVar *unlock = cvar->FindVar( "sv_unlockedchapters" );
 // This branch predates chapter progress tracking; keep chapters usable when the variable is absent.
 int unlocked = unlock ? max( 1, unlock->GetInt() ) : m_nChapterCount;
 for ( int i=0; i<3; ++i ) { m_cards[i]->SetPos( i * 188, 0 ); m_cards[i]->SetCardAlpha( 255 ); m_cards[i+3]->SetVisible( false ); int index = m_nChapterPage * 3 + i; m_cards[i]->SetVisible( index < m_nChapterCount ); if ( index < m_nChapterCount ) m_cards[i]->SetChapter( index, m_chapters[index], index < unlocked, index == m_nSelectedChapter ); }
 m_pChapterPrev->SetVisible( m_nChapterPage > 0 ); m_pChapterNext->SetVisible( (m_nChapterPage + 1) * 3 < m_nChapterCount );
 m_pChapterPlay->SetEnabled( m_nSelectedChapter >= 0 && m_nSelectedChapter < m_nChapterCount && m_nSelectedChapter < unlocked );
}
void CNewGameDialog::SelectChapter( int index, bool play )
{
 const ConVar *unlock = cvar->FindVar( "sv_unlockedchapters" );
 if ( m_bChapterScrolling || index < 0 || index >= m_nChapterCount || (unlock && index >= max( 1, unlock->GetInt() )) ) return;
 m_nSelectedChapter = index; RefreshChapters(); if ( play ) OnCommand( "Play" );
}

// The original controller moves and fades the chapter panels linearly.
// This VGUI branch lacks its RunAnimationCommand API, so advance the same
// transition in OnThink while retaining the existing three-card paging.
void CNewGameDialog::ScrollChapters( int direction )
{
 if ( m_bChapterScrolling ) return;
 const int page = m_nChapterPage + direction;
 if ( page < 0 || page * 3 >= m_nChapterCount ) return;
 const ConVar *unlock = cvar->FindVar( "sv_unlockedchapters" );
 const int unlocked = unlock ? max( 1, unlock->GetInt() ) : m_nChapterCount;
 m_nChapterPage = page;
 // PC Orange Box requires an explicit selection on the new page.
 m_nSelectedChapter = -1;
 m_nChapterScrollDirection = direction;
 m_flChapterScrollStart = vgui::system()->GetCurrentTime();
 m_bChapterScrolling = true;
 for ( int i=0; i<3; ++i )
 {
  int index = page * 3 + i;
  m_cards[i+3]->SetVisible( index < m_nChapterCount );
  if ( index < m_nChapterCount )
   m_cards[i+3]->SetChapter( index, m_chapters[index], index < unlocked, index == m_nSelectedChapter );
  m_cards[i+3]->SetPos( i * 188 + direction * 564, 0 );
  m_cards[i+3]->SetCardAlpha( 0 );
 }
 m_pChapterPrev->SetEnabled( false );
 m_pChapterNext->SetEnabled( false );
 m_pChapterPlay->SetEnabled( false );
}

void CNewGameDialog::Paint()
{
 CTaskFrame::Paint();
 if ( m_bChapterMode )
 {
  // The legacy Frame button remains responsible for input and closing.
  int wide, tall; GetSize( wide, tall );
  surface()->DrawSetColor( 200, 200, 200, 255 );
  surface()->DrawLine( wide - 20, 13, wide - 13, 20 );
  surface()->DrawLine( wide - 13, 13, wide - 20, 20 );
 }
}
void CNewGameDialog::OnThink()
{
 CTaskFrame::OnThink();
 if ( !m_bChapterMode || !m_bChapterScrolling ) return;
 const double duration = 0.30;
 double fraction = (vgui::system()->GetCurrentTime() - m_flChapterScrollStart) / duration;
 if ( fraction < 0.0 ) fraction = 0.0;
 if ( fraction >= 1.0 )
 {
  m_bChapterScrolling = false;
  m_pChapterPrev->SetEnabled( true );
  m_pChapterNext->SetEnabled( true );
  RefreshChapters();
  return;
 }
 const int offset = static_cast<int>( 564.0 * fraction );
 for ( int i=0; i<3; ++i )
 {
  m_cards[i]->SetPos( i * 188 - m_nChapterScrollDirection * offset, 0 );
  m_cards[i]->SetCardAlpha( static_cast<int>( 255.0 * (1.0 - fraction) ) );
  m_cards[i+3]->SetPos( i * 188 + m_nChapterScrollDirection * (564 - offset), 0 );
  m_cards[i+3]->SetCardAlpha( static_cast<int>( 255.0 * fraction ) );
 }
}

//-----------------------------------------------------------------------------
// Purpose: Basic help dialog
//-----------------------------------------------------------------------------
CNewGameDialog::CNewGameDialog(vgui::Panel *parent) : CTaskFrame(parent, "NewGameDialog")
{
	SetBounds(0, 0, 372, 160);
	SetSizeable( false );

	MakePopup();
	g_pTaskbar->AddTask(GetVPanel());

	//vgui::surface()->CreatePopup( GetVPanel(), false );

	SetTitle("#GameUI_NewGame", true);
 const char *path = engine->GetGameDirectory(); const char *name = strrchr( path, '/' ); const char *backslash = strrchr( path, '\\' );
 if ( !name || (backslash && backslash > name) ) name = backslash;
 m_bChapterMode = !_stricmp( name ? name + 1 : path, "hl2" );
 if ( m_bChapterMode ) { CreateChapterDialog(); return; }
	new vgui::Label( this, "HelpText", "#GameUI_NewGameHelpText" );

	// radio buttons to tab between controls
	m_pTraining = new vgui::RadioButton(this, "Training", "#GameUI_TrainingRoom");
	m_pTraining->SetSelected( true );
	m_nPlayMode = 0;
	m_pEasy = new vgui::RadioButton(this, "Easy", "#GameUI_Easy");
	m_pMedium = new vgui::RadioButton(this, "Medium", "#GameUI_Medium");
	m_pHard = new vgui::RadioButton(this, "Hard", "#GameUI_Hard");

	vgui::Button *play = new vgui::Button( this, "Play", "#GameUI_Play" );
	play->SetCommand( "Play" );

	vgui::Button *cancel = new vgui::Button( this, "Cancel", "#GameUI_Cancel" );
	cancel->SetCommand( "Close" );

	LoadControlSettings("Resource\\NewGameDialog.res");
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
CNewGameDialog::~CNewGameDialog()
{
 if ( m_hChapterBackdrop.Get() ) m_hChapterBackdrop->FadeTo( 0.0, 2.0 );
}

//-----------------------------------------------------------------------------
// Purpose: 
// Input  : *command - 
//-----------------------------------------------------------------------------
void CNewGameDialog::OnCommand( const char *command )
{
	if ( m_bChapterMode )
 {
  if ( !stricmp( command, "Next" ) ) { ScrollChapters( 1 ); return; }
  if ( !stricmp( command, "Prev" ) ) { ScrollChapters( -1 ); return; }
  if ( !stricmp( command, "Play" ) )
  {
   if ( m_bChapterScrolling ) return;
   const ConVar *unlock = cvar->FindVar( "sv_unlockedchapters" );
   if ( m_nSelectedChapter >= 0 && m_nSelectedChapter < m_nChapterCount && (!unlock || m_nSelectedChapter < max(1, unlock->GetInt())) )
   { char cmd[256]; _snprintf( cmd, sizeof(cmd), "disconnect\nmaxplayers 1\ndeathmatch 0\nexec %s\n", m_chapters[m_nSelectedChapter] ); cmd[sizeof(cmd)-1]=0; OnClose(); engine->ClientCmd( cmd ); }
   return;
  }
 }
 if ( !stricmp( command, "Play" ) )
	{
		// Determine mode
		m_nPlayMode = 0;

		if ( m_pEasy->IsSelected() )
		{
			m_nPlayMode = 1;
		}
		else if ( m_pMedium->IsSelected() )
		{
			m_nPlayMode = 2;
		}
		else if ( m_pHard->IsSelected() )
		{
			m_nPlayMode = 3;
		}

		char mapcommand[ 512 ];
		mapcommand[ 0 ] = 0;

		// Find appropriate key
		if ( m_nPlayMode == 0 )
		{
			sprintf(mapcommand, "disconnect\nmaxplayers 1\ndeathmatch 0\nmap %s\n", ModInfo().GetTrainMap() );
		}
		else
		{
			sprintf(mapcommand, "disconnect\nmaxplayers 1\ndeathmatch 0\nskill %i\nmap %s\n", m_nPlayMode, ModInfo().GetStartMap() );
		}

		OnClose();
		engine->ClientCmd( mapcommand );
	}
	else
	{
		BaseClass::OnCommand( command );
	}
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void CNewGameDialog::OnClose()
{
 if ( m_hChapterBackdrop.Get() ) { m_hChapterBackdrop->FadeTo( 0.0, 2.0 ); m_hChapterBackdrop = NULL; }
	BaseClass::OnClose();
	MarkForDeletion();
}

