//========= Copyright © 1996-2001, Valve LLC, All rights reserved. ============
//
// Purpose: 
//
// $NoKeywords: $
//=============================================================================

#ifndef NEWGAMEDIALOG_H
#define NEWGAMEDIALOG_H
#ifdef _WIN32
#pragma once
#endif

#include "taskframe.h"
#include <vgui_controls/PHandle.h>

//-----------------------------------------------------------------------------
// Purpose: 
//-----------------------------------------------------------------------------
class CChapterCard;
class CChapterBackdrop;

class CNewGameDialog : public CTaskFrame
{
public:
	CNewGameDialog(vgui::Panel *parent);
	~CNewGameDialog();

	virtual void OnCommand( const char *command );
	virtual void OnClose();
	virtual void OnThink();
	virtual void Paint();
	void SelectChapter( int index, bool play );
protected:
	typedef vgui::Frame BaseClass;

	bool m_bChapterMode;
	int m_nChapterCount, m_nSelectedChapter, m_nChapterPage;
	char m_chapters[32][32];
	CChapterCard *m_cards[6];
	vgui::Panel *m_pChapterViewport;
	vgui::DHANDLE<CChapterBackdrop> m_hChapterBackdrop;
	bool m_bChapterScrolling;
	int m_nChapterScrollDirection;
	double m_flChapterScrollStart;
	vgui::Button *m_pChapterPlay, *m_pChapterNext, *m_pChapterPrev;
	void CreateChapterDialog();
	void RefreshChapters();
	void ScrollChapters( int direction );
	int				m_nPlayMode;

	vgui::RadioButton	*m_pTraining;
	vgui::RadioButton	*m_pEasy;
	vgui::RadioButton	*m_pMedium;
	vgui::RadioButton	*m_pHard;
};


#endif // NEWGAMEDIALOG_H
