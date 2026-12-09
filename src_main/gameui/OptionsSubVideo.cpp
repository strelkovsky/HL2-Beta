#include "OptionsSubVideo.h"
#include "CvarSlider.h"
#include "EngineInterface.h"
#include "igameuifuncs.h"
#include "modes.h"

#include <vgui_controls/CheckButton.h>
#include <vgui_controls/ComboBox.h>
#include <KeyValues.h>
#include <vgui/ILocalize.h>
#include <vgui_controls/Label.h>
#include <vstdlib/ICommandLine.h>
#include <math.h>
#include <string>
#include <ctype.h>
// memdbgon must be the last include file in a .cpp file!!!
#include <tier0/memdbgon.h>

using namespace vgui;
	
inline bool IsWideScreen ( int width, int height )
{
	// 16:9 or 16:10 is widescreen :)
	if ( (width * 9) == ( height * 16.0f ) || (width * 5.0) == ( height * 8.0 ))
		return true;

	return false;
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
// Preserve unrelated switches, including quoted paths. The old RemoveParm uses
// substring matching, so removing "-w" could also remove "-windowed".
static void RemoveVideoModeOverrides( bool resolutionChanged, bool displayChanged )
{
 const char *cursor = CommandLine()->GetCmdLine();
 if ( !cursor ) return;
 std::string result;
 while ( *cursor )
 {
  const char *segment = cursor;
  while ( *cursor && isspace( (unsigned char)*cursor ) ) ++cursor;
  const char *start = cursor;
  bool quoted = false;
  while ( *cursor && (quoted || !isspace( (unsigned char)*cursor )) )
  {
   if ( *cursor == '"' ) quoted = !quoted;
   ++cursor;
  }
  std::string token( start, cursor - start );
  bool hasValue = resolutionChanged &&
   ( !_stricmp(token.c_str(), "-w") || !_stricmp(token.c_str(), "-width") ||
     !_stricmp(token.c_str(), "-h") || !_stricmp(token.c_str(), "-height") );
  bool isDisplay = displayChanged &&
   ( !_stricmp(token.c_str(), "-sw") || !_stricmp(token.c_str(), "-startwindowed") ||
     !_stricmp(token.c_str(), "-windowed") || !_stricmp(token.c_str(), "-window") ||
     !_stricmp(token.c_str(), "-full") || !_stricmp(token.c_str(), "-fullscreen") );
  if ( !hasValue && !isDisplay ) result.append( segment, cursor - segment );
  else if ( hasValue )
  {
   while ( *cursor && isspace( (unsigned char)*cursor ) ) ++cursor;
   while ( *cursor && !isspace( (unsigned char)*cursor ) ) ++cursor;
  }
 }
 CommandLine()->CreateCmdLine( result.c_str() );
}

static int GetVideoAspectMode( int width, int height )
{
 if ( width <= 0 || height <= 0 ) return 0;
 const float ratio = (float)width / (float)height;
 const float ratios[3] = { 4.0f / 3.0f, 16.0f / 9.0f, 16.0f / 10.0f };
 int best = 0;
 float distance = (float)fabs( ratio - ratios[0] );
 for ( int i = 1; i < 3; ++i )
 {
  const float candidate = (float)fabs( ratio - ratios[i] );
  if ( candidate < distance ) { best = i; distance = candidate; }
 }
 return best;
}

COptionsSubVideo::COptionsSubVideo(vgui::Panel *parent, bool useHalfLife2Layout)
 : PropertyPage(parent, NULL), m_pDisplayMode( NULL ), m_useHalfLife2Layout( useHalfLife2Layout ), m_iAspectMode( 0 )
{
	memset( &m_OrigSettings, 0, sizeof( m_OrigSettings ) );
	memset( &m_CurrentSettings, 0, sizeof( m_CurrentSettings ) );

	m_pBrightnessSlider = new CCvarSlider( this, "Brightness", "#GameUI_Brightness",
		0.0f, 2.0f, "brightness" );

	m_pGammaSlider = new CCvarSlider( this, "Gamma", "#GameUI_Gamma",
		1.0f, 3.0f, "gamma" );

	GetVidSettings();

	m_pMode = new ComboBox(this, "Resolution", 6, false);

	m_pAspectRatio = new ComboBox( this, "AspectRatio", m_useHalfLife2Layout ? 6 : 2, false );

	wchar_t *unicodeText = localize()->Find(m_useHalfLife2Layout ? "#OptionsUI_AspectNormal" : "#GameUI_AspectNormal");
    localize()->ConvertUnicodeToANSI(unicodeText, m_pszAspectName[0], sizeof(m_pszAspectName[0]));
    unicodeText = localize()->Find(m_useHalfLife2Layout ? "#OptionsUI_AspectWide169" : "#GameUI_AspectWide");
    localize()->ConvertUnicodeToANSI(unicodeText, m_pszAspectName[1], sizeof(m_pszAspectName[1]));
    if ( m_useHalfLife2Layout )
    {
        unicodeText = localize()->Find("#OptionsUI_AspectWide1610");
        localize()->ConvertUnicodeToANSI(unicodeText, m_pszAspectName[2], sizeof(m_pszAspectName[2]));
    }

	int iNormalItemID = m_pAspectRatio->AddItem( m_pszAspectName[0], NULL );
	int iWideItemID = m_pAspectRatio->AddItem( m_pszAspectName[1], NULL );
    if ( m_useHalfLife2Layout ) m_pAspectRatio->AddItem( m_pszAspectName[2], NULL );
    m_iAspectMode = GetVideoAspectMode( m_CurrentSettings.w, m_CurrentSettings.h );
		
	m_bStartWidescreen = IsWideScreen( m_CurrentSettings.w, m_CurrentSettings.h );
	if ( m_useHalfLife2Layout )
    {
        m_pAspectRatio->ActivateItemByRow( m_iAspectMode );
    }
    else if ( m_bStartWidescreen )
	{
		m_pAspectRatio->ActivateItem( iWideItemID );
	}
	else
	{
		m_pAspectRatio->ActivateItem( iNormalItemID );
	}

	PrepareResolutionList();

    // load up the renderer display names
    unicodeText = localize()->Find("#GameUI_Software");
    localize()->ConvertUnicodeToANSI(unicodeText, m_pszRenderNames[0], 32);
    unicodeText = localize()->Find("#GameUI_OpenGL");
    localize()->ConvertUnicodeToANSI(unicodeText, m_pszRenderNames[1], 32);
    unicodeText = localize()->Find("#GameUI_D3D");
    localize()->ConvertUnicodeToANSI(unicodeText, m_pszRenderNames[2], 32);

	m_pRenderer = new ComboBox( this, "Renderer", 3, false ); // "#GameUI_Renderer"
	int i;
    for ( i = 0; i < 3; i++)
    {
        m_pRenderer->AddItem( m_pszRenderNames[i], NULL );
    }

	m_pColorDepth = new ComboBox( this, "ColorDepth", 2, false );
	m_pColorDepth->AddItem("Medium (16 bit)", NULL);
	m_pColorDepth->AddItem("Highest (32 bit)", NULL);

    SetCurrentRendererComboItem();

	m_pWindowed = new vgui::CheckButton( this, "Windowed", "#GameUI_Windowed" );
	m_pWindowed->SetSelected( m_CurrentSettings.windowed ? true : false);

	if ( m_useHalfLife2Layout )
    {
        m_pDisplayMode = new ComboBox( this, "DisplayModeCombo", 2, false );
        m_pDisplayMode->AddItem( "#OptionsUI_Fullscreen", NULL );
        m_pDisplayMode->AddItem( "#OptionsUI_Windowed", NULL );
        m_pDisplayMode->ActivateItemByRow( m_CurrentSettings.windowed ? 1 : 0 );
        new Label( this, "ResolutionLabel", "#OptionsUI_Resolution" );
        new Label( this, "DisplayModeLabel", "#OptionsUI_DisplayMode" );
        new Label( this, "AspectLabel", "#OptionsUI_Aspect" );
        m_pRenderer->SetVisible( false );
        m_pColorDepth->SetVisible( false );
        m_pWindowed->SetVisible( false );
        new Label( this, "BrightnessLabel", "#GameUI_Brightness" );
        new Label( this, "GammaLabel", "#GameUI_Gamma" );
        LoadControlSettings( "Resource/OptionsSubVideoHL2.res" );
    }
    else LoadControlSettings("Resource\\OptionsSubVideo.res");
}

void COptionsSubVideo::PrepareResolutionList( void )
{
	vmode_t *plist = NULL;
	int count = 0;

	gameuifuncs->GetVideoModes( &plist, &count );

	// Clean up before filling the info again.
	m_pMode->DeleteAllItems();

	int selectedItemID = -1;
	for (int i = 0; i < count; i++, plist++)
	{
		char sz[ 256 ];
		sprintf( sz, "%i x %i", plist->width, plist->height );

		int itemID = -1;
		if ( m_useHalfLife2Layout )
        {
            if ( GetVideoAspectMode( plist->width, plist->height ) == m_iAspectMode )
                itemID = m_pMode->AddItem( sz, NULL );
        }
        else if ( IsWideScreen( plist->width, plist->height ) )
		{
			if ( m_bStartWidescreen == true )
			{
				 itemID = m_pMode->AddItem( sz, NULL );
			}
		}
		else
		{
			if ( m_bStartWidescreen == false )
			{
				 itemID = m_pMode->AddItem( sz, NULL);
			}
		}
		if ( plist->width == m_CurrentSettings.w && 
			 plist->height == m_CurrentSettings.h )
		{
			selectedItemID = itemID;
		}
	}

	if ( selectedItemID != -1 )
	{
		m_pMode->ActivateItem( selectedItemID );
	}
	else
	{
		if ( m_useHalfLife2Layout )
        {
            char current[64]; _snprintf( current, sizeof(current), "%i x %i", m_CurrentSettings.w, m_CurrentSettings.h );
            current[sizeof(current)-1] = 0;
            m_pMode->SetText( current );
        }
        else m_pMode->ActivateItem( 0 );
	}
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
COptionsSubVideo::~COptionsSubVideo()
{
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void COptionsSubVideo::OnResetData()
{
    // reset data
	RevertVidSettings();

    // reset UI elements
	m_pBrightnessSlider->Reset();
	m_pGammaSlider->Reset();
    m_pWindowed->SetSelected(m_CurrentSettings.windowed);
    if ( m_useHalfLife2Layout )
    {
        m_iAspectMode = GetVideoAspectMode( m_CurrentSettings.w, m_CurrentSettings.h );
        m_pAspectRatio->ActivateItemByRow( m_iAspectMode );
        m_pDisplayMode->ActivateItemByRow( m_CurrentSettings.windowed ? 1 : 0 );
        PrepareResolutionList();
    }

    SetCurrentRendererComboItem();
    SetCurrentResolutionComboItem();
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void COptionsSubVideo::SetCurrentRendererComboItem()
{
	if ( !stricmp( m_CurrentSettings.renderer, "software" ) )
	{
        m_iStartRenderer = 0;
	}
	else if ( !stricmp( m_CurrentSettings.renderer, "gl" ) )
	{
        m_iStartRenderer = 1;
	}
	else if ( !stricmp( m_CurrentSettings.renderer, "d3d" ) )
	{
        m_iStartRenderer = 2;
	}
	else
	{
		// opengl by default
        m_iStartRenderer = 1;
	}
    m_pRenderer->ActivateItemByRow( m_iStartRenderer );
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void COptionsSubVideo::SetCurrentResolutionComboItem()
{
	vmode_t *plist = NULL;
	int count = 0;
	gameuifuncs->GetVideoModes( &plist, &count );

    int resolution = -1;
    for ( int i = 0; i < count; i++, plist++ )
	{
		if ( plist->width == m_CurrentSettings.w && 
			 plist->height == m_CurrentSettings.h )
		{
            resolution = i;
			break;
		}
	}

    if (resolution != -1)
	{
		char sz[256];
		sprintf(sz, "%i x %i", plist->width, plist->height);
        m_pMode->SetText(sz);
	}

	if (m_CurrentSettings.bpp > 16)
	{
		m_pColorDepth->ActivateItemByRow(1);
	}
	else
	{
		m_pColorDepth->ActivateItemByRow(0);
	}
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void COptionsSubVideo::OnApplyChanges()
{
    if ( m_useHalfLife2Layout )
    {
        char text[256]; m_pMode->GetText( text, sizeof(text) );
        int width = 0, height = 0;
        if ( sscanf( text, "%i x %i", &width, &height ) != 2 || width <= 0 || height <= 0 ) return;
        const int windowed = m_pDisplayMode->GetActiveItem() == 1 ? 1 : 0;
        const bool resolutionChanged = width != m_OrigSettings.w || height != m_OrigSettings.h;
        const bool displayChanged = windowed != m_OrigSettings.windowed;
        const bool gammaChanged = m_pBrightnessSlider->HasBeenModified() || m_pGammaSlider->HasBeenModified();
        m_pBrightnessSlider->ApplyChanges();
        m_pGammaSlider->ApplyChanges();
        if ( !resolutionChanged && !displayChanged )
        {
            if ( gammaChanged ) engine->ClientCmd( "_restart\n" );
            return;
        }
        // Startup switches override saved values on the in-process restart.
        RemoveVideoModeOverrides( resolutionChanged, displayChanged );
        char command[128];
        _snprintf( command, sizeof(command), "_setvideomode %i %i %i\n", width, height, m_OrigSettings.bpp > 0 ? m_OrigSettings.bpp : 32 );
        command[sizeof(command)-1] = 0; engine->ClientCmd( command );
        engine->ClientCmd( windowed ? "_setrenderer windowed\n" : "_setrenderer fullscreen\n" );
        engine->ClientCmd( "_restart\n" );
        return;
    }
    bool bChanged = m_pBrightnessSlider->HasBeenModified() || m_pGammaSlider->HasBeenModified();

	m_pBrightnessSlider->ApplyChanges();
	m_pGammaSlider->ApplyChanges();

	ApplyVidSettings(bChanged);
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void COptionsSubVideo::GetVidSettings()
{
	// Get original settings
	CVidSettings *p = &m_OrigSettings;

	gameuifuncs->GetCurrentVideoMode( &p->w, &p->h, &p->bpp );
	gameuifuncs->GetCurrentRenderer( p->renderer, 128, &p->windowed );
	strlwr( p->renderer );

	m_CurrentSettings = m_OrigSettings;
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void COptionsSubVideo::RevertVidSettings()
{
	m_CurrentSettings = m_OrigSettings;
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void COptionsSubVideo::ApplyVidSettings(bool bForceRefresh)
{
	// Retrieve text from active controls and parse out strings
	if ( m_pMode )
	{
		char sz[256], colorDepth[256];
		m_pMode->GetText(sz, 256);
		m_pColorDepth->GetText(colorDepth, sizeof(colorDepth));

		int w, h;
		sscanf( sz, "%i x %i", &w, &h );
		m_CurrentSettings.w = w;
		m_CurrentSettings.h = h;
		if (strstr(colorDepth, "32"))
		{
			m_CurrentSettings.bpp = 32;
		}
		else
		{
			m_CurrentSettings.bpp = 16;
		}
	}

	if ( m_pRenderer )
	{
		char sz[ 256 ];
		m_pRenderer->GetText(sz, sizeof(sz));

		if ( !stricmp( sz, m_pszRenderNames[0] ) )
		{
			strcpy( m_CurrentSettings.renderer, "software" );
		}
		else if ( !stricmp( sz, m_pszRenderNames[1] ) )
		{
			strcpy( m_CurrentSettings.renderer, "gl" );
		}
		else if ( !stricmp( sz, m_pszRenderNames[2] ) )
		{
			strcpy( m_CurrentSettings.renderer, "d3d" );
		}
	}

	if ( m_pWindowed )
	{
		bool checked = m_pWindowed->IsSelected();
		m_CurrentSettings.windowed = checked ? 1 : 0;
	}

	if ( memcmp( &m_OrigSettings, &m_CurrentSettings, sizeof( CVidSettings ) ) == 0 && !bForceRefresh)
	{
		return;
	}

	CVidSettings *p = &m_CurrentSettings;

	char szCmd[ 256 ];
	// Set mode
	sprintf( szCmd, "_setvideomode %i %i %i\n", p->w, p->h, p->bpp );
	engine->ClientCmd( szCmd );

	// Set renderer
	sprintf( szCmd, "_setrenderer %s %s\n", p->renderer, p->windowed ? "windowed" : "fullscreen" ); // GoldSrc string
	//sprintf( szCmd, "_setrenderer %s\n", /*p->renderer, */p->windowed ? "windowed" : "fullscreen" ); // SRC string

	engine->ClientCmd( szCmd );

	// Force restart of entire engine
	engine->ClientCmd( "_restart\n" );
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void COptionsSubVideo::OnButtonChecked(KeyValues *data)
{
	int state = data->GetInt("state");
	Panel* pPanel = (Panel*) data->GetPtr("panel", NULL);

	if (pPanel == m_pWindowed)
	{
		if (state != m_CurrentSettings.windowed)
		{
            OnDataChanged();
		}
	}
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void COptionsSubVideo::OnTextChanged(Panel *pPanel, const char *pszText)
{
	if (pPanel == m_pMode)
    {
		char sz[ 256 ];
		sprintf(sz, "%i x %i", m_CurrentSettings.w, m_CurrentSettings.h);

        if (strcmp(pszText, sz))
        {
            OnDataChanged();
        }
    }
    else if (pPanel == m_pRenderer)
    {
        if (strcmp(pszText, m_pszRenderNames[m_iStartRenderer]))
        {
            OnDataChanged();
        }
    }
    else if ( m_useHalfLife2Layout && pPanel == m_pDisplayMode )
    {
        if ( m_pDisplayMode->GetActiveItem() != (m_CurrentSettings.windowed ? 1 : 0) ) OnDataChanged();
    }
	else if (pPanel == m_pAspectRatio )
    {
        if ( m_useHalfLife2Layout )
        {
            int aspect = m_pAspectRatio->GetActiveItem();
            if ( aspect >= 0 && aspect < 3 && aspect != m_iAspectMode )
            {
                m_iAspectMode = aspect;
                PrepareResolutionList();
            }
            return;
        }
		if ( strcmp(pszText, m_pszAspectName[m_bStartWidescreen] ) )
		{
			m_bStartWidescreen = !m_bStartWidescreen;
			PrepareResolutionList();
		}
    }
}

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
void COptionsSubVideo::OnDataChanged()
{
	PostActionSignal(new KeyValues("ApplyButtonEnable"));
}

//-----------------------------------------------------------------------------
// Purpose: Message map
//-----------------------------------------------------------------------------
MessageMapItem_t COptionsSubVideo::m_MessageMap[] =
{
	MAP_MESSAGE_PTR_CONSTCHARPTR( COptionsSubVideo, "TextChanged", OnTextChanged, "panel", "text" ),
	//MAP_MESSAGE( COptionsSubVideo, "SliderMoved", OnDataChanged),
	MAP_MESSAGE_PARAMS( COptionsSubVideo, "CheckButtonChecked", OnButtonChecked),
	MAP_MESSAGE( COptionsSubVideo, "ControlModified", OnDataChanged),
};

IMPLEMENT_PANELMAP(COptionsSubVideo, BaseClass);
