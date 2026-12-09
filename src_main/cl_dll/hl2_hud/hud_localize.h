#ifndef HUD_LOCALIZE_H
#define HUD_LOCALIZE_H
#include <vgui/ILocalize.h>
#include <vgui_controls/Controls.h>

inline const wchar_t *HudLocalize( const char *token, const wchar_t *fallback )
{
	const wchar_t *text = vgui::localize()->Find( token );
	return text ? text : fallback;
}
#endif
