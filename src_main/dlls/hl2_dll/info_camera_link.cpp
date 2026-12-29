#include "cbase.h"
#include "Point_Camera.h"
#include "mapentities.h"
#include "entitymapdata.h"
#include "tier0/memdbgon.h"

// A monitor surface may be a prop or a script_intro, not just a func_monitor.
class CInfoCameraLink : public CLogicalEntity
{
	DECLARE_CLASS( CInfoCameraLink, CLogicalEntity );
	DECLARE_DATADESC();
public:
	void Activate()
	{
		BaseClass::Activate();
		if ( !m_camera )
			m_camera = gEntList.FindEntityByName( NULL, STRING( m_cameraName ), NULL );
		if ( !m_surface )
			m_surface = gEntList.FindEntityByName( NULL, STRING( m_target ), NULL );
	}

	void InputSetCamera( inputdata_t &data )
	{
		CBaseEntity *camera = gEntList.FindEntityByName( NULL, data.value.String(), NULL );
		if ( dynamic_cast<CPointCamera *>( camera ) )
		{
			m_camera = camera;
			m_cameraName = camera->GetEntityName();
		}
	}

	void IncludeView( edict_t *player, const void *pvs )
	{
		CPointCamera *camera = dynamic_cast<CPointCamera *>( m_camera.Get() );
		if ( !camera || !m_surface || ( m_surface->m_fEffects & EF_NODRAW ) )
			return;
		if ( m_surface->IsInPVS( player, pvs ) && m_surface->edict() &&
			engine->CheckAreasConnected( player->areanum, m_surface->edict()->areanum ) )
		{
			engine->AddOriginToPVS( camera->GetAbsOrigin() );
			camera->SetActive( true );
		}
	}
private:
	string_t m_cameraName;
	EHANDLE m_camera, m_surface;
};

LINK_ENTITY_TO_CLASS( info_camera_link, CInfoCameraLink );
BEGIN_DATADESC( CInfoCameraLink )
	DEFINE_KEYFIELD( CInfoCameraLink, m_cameraName, FIELD_STRING, "PointCamera" ),
	DEFINE_FIELD( CInfoCameraLink, m_camera, FIELD_EHANDLE ),
	DEFINE_FIELD( CInfoCameraLink, m_surface, FIELD_EHANDLE ),
	DEFINE_INPUTFUNC( CInfoCameraLink, FIELD_STRING, "SetCamera", InputSetCamera ),
END_DATADESC()

void IncludeLinkedCameraViews( edict_t *player, const void *pvs )
{
	CInfoCameraLink *link = NULL;
	while ( ( link = gEntList.NextEntByClass( link ) ) != NULL )
		link->IncludeView( player, pvs );
}

// Older saves contain no instances of these previously unknown point classes.
// Do not replay map outputs or recreate entities deliberately removed in newer saves.
void RestoreLegacyFinaleEntities()
{
	if ( Q_stricmp( STRING( gpGlobals->mapname ), "d3_breen_01" ) )
		return;

	const char *classes[] = { "info_camera_link", "logic_measure_movement", "player_speedmod",
		"info_teleporter_countdown", "env_starfield", "point_tesla" };
	bool missing[ARRAYSIZE( classes )];
	for ( int i = 0; i < ARRAYSIZE( classes ); ++i )
		missing[i] = !gEntList.FindEntityByClassname( NULL, classes[i] );

	const char *data = engine->GetMapEntitiesString();
	char token[MAPKEY_MAXLENGTH];
	while ( data && ( data = engine->COM_ParseFile( const_cast<char *>( data ), token ) ) && token[0] == '{' )
	{
		CEntityMapData block( const_cast<char *>( data ) );
		char classname[MAPKEY_MAXLENGTH];
		if ( block.ExtractValue( "classname", classname ) )
		{
			if ( !Q_stricmp( classname, "point_camera" ) )
			{
				char name[MAPKEY_MAXLENGTH], aspect[MAPKEY_MAXLENGTH];
				if ( block.ExtractValue( "targetname", name ) && block.ExtractValue( "UseScreenAspectRatio", aspect ) )
				{
					CPointCamera *camera = dynamic_cast<CPointCamera *>( gEntList.FindEntityByName( NULL, name, NULL ) );
					if ( camera )
						camera->UseScreenAspectRatio( atoi( aspect ) != 0 );
				}
			}
			for ( int i = 0; i < ARRAYSIZE( classes ); ++i )
			{
				if ( !missing[i] || Q_stricmp( classname, classes[i] ) )
					continue;
				CBaseEntity *entity = NULL;
				MapEntity_ParseEntity( entity, data, NULL );
				if ( entity && DispatchSpawn( entity ) >= 0 )
				{
					DevMsg( 1, "Restored %s from map\n", classname );
				}
				break;
			}
		}
		data = MapEntity_SkipToNextEntity( data );
	}
}
