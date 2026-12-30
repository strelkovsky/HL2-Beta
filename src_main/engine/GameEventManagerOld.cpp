//========= Copyright © 1996-2005, Valve Corporation, All rights reserved. ============//
//
// Purpose: wrapper for GameEvent manager legacy support
//
// $NoKeywords: $
//
//=============================================================================//
// GameEventManager.cpp: implementation of the CGameEventManager class.
//
//////////////////////////////////////////////////////////////////////

#include "GameEventManager.h"

// memdbgon must be the last include file in a .cpp file!!!
#include "tier0/memdbgon.h"

static CGameEventManagerOld s_GameEventManagerOld;
CGameEventManagerOld *g_pGameEventManager = &s_GameEventManagerOld;

EXPOSE_SINGLE_INTERFACE_GLOBALVAR( CGameEventManagerOld, IGameEventManager, INTERFACEVERSION_GAMEEVENTSMANAGER, s_GameEventManagerOld );


bool CGameEventManagerOld::AddListener( IGameEventListener * listener, const char * event	)
{
	if ( !listener )
		return false;
	CGameEventDescriptor *descriptor = g_GameEventManager.GetEventDescriptor( event );

	if ( !descriptor )
		return false;

	if ( listener->IsLocalListener() )
	{
		return g_GameEventManager.AddListener( listener, descriptor, CGameEventManager::SERVERSIDE_OLD );
	}
	else
	{
		return g_GameEventManager.AddListener( listener, descriptor, CGameEventManager::CLIENTSIDE_OLD );
	}
}

bool CGameEventManagerOld::AddListener( IGameEventListener * listener )
{
	if ( !listener )
		return false;
	if ( listener->IsLocalListener() )
	{
		return g_GameEventManager.AddListenerAll( listener, CGameEventManager::SERVERSIDE_OLD );
	}
	else
	{
		return g_GameEventManager.AddListenerAll( listener, CGameEventManager::CLIENTSIDE_OLD );
	}
}

void CGameEventManagerOld::RemoveListener(IGameEventListener * listener)
{
	g_GameEventManager.RemoveListenerOld( listener );
}

KeyValues *CGameEventManagerOld::GetEvent(const char * name)
{
	CGameEventDescriptor *event = g_GameEventManager.GetEventDescriptor( name );

	if ( !event )
		return NULL;

	return event->legacyKeys;
}

bool CGameEventManagerOld::FireEvent( KeyValues *event, IRecipientFilter *filter )
{
	return FireEventIntern( event, false, filter );
}

bool CGameEventManagerOld::FireRemoteEvent( KeyValues *event )
{
	return FireEventIntern( event, true, NULL );
}

bool CGameEventManagerOld::FireEventIntern( KeyValues *keys, bool bClientSideOnly, IRecipientFilter *filter )
{
	if ( !keys )
		return false;
	if ( !GetEventNumber() )
	{
		keys->deleteThis();
		return false;
	}

	CGameEvent *event = (CGameEvent*)g_GameEventManager.CreateEvent( keys->GetName(), true );
	if ( !event )
	{
		keys->deleteThis();
		return false;
	}

	event->m_pDataKeys->deleteThis();
	event->m_pDataKeys = keys;
	event->SetInt( "eventid", event->m_pDescriptor->eventid );
	event->SetInt( "time", ( bClientSideOnly ? cl.gettime() : sv.gettime() ) * 1000 );
	if ( bClientSideOnly )
		return g_GameEventManager.FireEventClientSide( event );

	DevMsg( 1, "Firing local event '%s' (%i).\n", event->GetName(), event->m_pDescriptor->eventid );
	return g_GameEventManager.FireEventIntern( event, !filter, false, filter );
}

void CGameEventManagerOld::SendGameEventToClients(KeyValues * event, CGameEventDescriptor * eventtype, IRecipientFilter * filter)
{
	if ( filter == NULL || filter->GetRecipientCount() == 0 )
	{
		return;	// no filter or empty client filter
	}

	if ( eventtype->legacyKeys == NULL )
	{
		DevMsg(1, "SendGameEvent: data description for event key '%s'.\n", event->GetName() );
		return;	// ups, we have no data definition for this event
	}

	char	 buffer_data[256];
	bf_write buffer;	// binary buffer we write the keyvalues to

	buffer.StartWriting(buffer_data, sizeof(buffer_data));
	buffer.SetDebugName( "gameeventkey" );

	SerializeKeyValues( event, &buffer, eventtype );	// create bytestream from KeyValues

	if ( buffer.IsOverflowed() )
	{
		Msg( "CGameEventManager: event key '%s' serialization overflowed\n", eventtype->name );
		return;
	}

	// following code is much copy & past of CVEngineServer::MessageEnd

	if ( filter->IsInitMessage() || filter->IsBroadcastMessage() )	// put in servers sigon on buffer, so everybody gets it during connect
	{
		bf_write * pBuffer = &sv.datagram;  // assume unreliable message

		if ( filter->IsInitMessage() )
		{
			pBuffer = &sv.signon;
		}
		else if ( filter->IsReliable() )
		{
			pBuffer = &sv.reliable_datagram;
		}

		if ( buffer.GetNumBitsWritten() > pBuffer->GetNumBitsLeft() )
		{
			if ( filter->IsInitMessage() )
			{
				Sys_Error( "CGameEventManager: Init event would overflow signon buffer!\n" );
			}
			else if ( filter->IsReliable() )
			{
				Msg( "CGameEventManager: Reliable broadcast event would overflow server reliable datagram! Ignoring event\n" );
			}
			return;
		}

		pBuffer->WriteBytes( buffer.m_pData, buffer.GetNumBytesWritten() );
	}
	else
	{
		// Now iterate the recipients and write the data into the appropriate buffer if possible
		int c = filter->GetRecipientCount();

		for ( int i = 0; i < c; i++ )
		{
			int clientindex = filter->GetRecipientIndex( i );
			if ( clientindex < 1 || clientindex > svs.maxclients )
			{
				Msg( "CGameEventManager: bogus client index (%i) in list of %i clients\n", clientindex,	c );
				continue;
			}

			client_t *cl = &svs.clients[ clientindex - 1 ];
			// Never output to bots
			if ( cl->fakeclient )
				continue;

			if ( !cl->active && !cl->spawned )
				continue;

			bf_write *pBuffer = NULL;

			if ( filter->IsReliable() )
			{
				pBuffer = &cl->netchan.message;
			}
			else
			{
				pBuffer = &cl->datagram;
			}

			if ( !pBuffer->m_pData )
			{
				Con_DPrintf("Game event sent to uninitialized buffer\n");
				continue;
			}

			if ( buffer.GetNumBitsWritten() > pBuffer->GetNumBitsLeft() )
			{
				if ( filter->IsReliable() )
				{
					SV_DropClient( cl, false, "CGameEventManager: %s for reliable event with no room in reliable buffer\n",
						cl->name );
				}
				continue;
			}

			pBuffer->WriteBytes( buffer.m_pData, buffer.GetNumBytesWritten() );
		}
	}
}

bool CGameEventManagerOld::ParseGameEvent(bf_read * msg)
{
	// read KeyValues name number
	// unseri

	KeyValues * event = UnserializeKeyValue( msg );

	if ( !event )
	{
		DevMsg(1, "CGameEventManagerOld:: UnserializeKeyValue failed.\n" );
		return false;
	}

	FireRemoteEvent( event );

	return true;
}

bool CGameEventManagerOld::SerializeKeyValues( KeyValues* event, bf_write* buf, CGameEventDescriptor* eventtype )
{
	if ( eventtype == NULL )
	{
		eventtype = g_GameEventManager.GetEventDescriptor( event->GetName() );

		if ( eventtype == NULL )
		{
			DevMsg(1, "CGameEventManagerOld:: SerializeKeyValue failed, unkown event '%s'.\n", event->GetName() );
			return false;
		}
	}

	buf->WriteByte( svc_gameevent );	// hey, here comes an game event
	buf->WriteByte( eventtype->eventid ); // and it's me

	// now iterate trough all fields descripted in gameevents.res and put them in the buffer

	KeyValues * key = eventtype->legacyKeys->GetFirstSubKey();

	while ( key )
	{
		const char * keyName = key->GetName();

		if ( Q_strcmp(keyName,"eventid") == 0 ||
			 Q_strcmp(keyName,"priority") == 0 ||
			 Q_strcmp(keyName,"time") == 0 )
		{
			key = key->GetNextKey();	// ignore standard keys
			continue;
		}

		int type = key->GetInt();

		switch ( type )
		{
			case 0 : buf->WriteString( event->GetString( keyName, "") ); break;
			case 1 : buf->WriteFloat( event->GetFloat( keyName, 0.0f) ); break;
			case 2 : buf->WriteLong( event->GetInt( keyName, 0) ); break;
			case 3 : buf->WriteShort( event->GetInt( keyName, 0) ); break;
			case 4 : buf->WriteByte( event->GetInt( keyName, 0) ); break;
			case 5 : buf->WriteByte( event->GetInt( keyName, 0) ); break;
			default: DevMsg(1, "CGameEventManagerOld:: unkown type %i in key '%s'.\n", type, key->GetName() ); break;
		}

		key = key->GetNextKey();
	}

	return true;
}

KeyValues * CGameEventManagerOld::UnserializeKeyValue(bf_read * buf)
{
	static char stringbuf[1024];

	// read event id

	int eventid = buf->ReadByte();

	CGameEventDescriptor * eventtype = g_GameEventManager.GetEventDescriptor( eventid );

	if ( eventtype == NULL || !eventtype->legacyKeys )
	{
		DevMsg(1, "CGameEventManagerOld:: NULL event type for index %i.\n", eventid );
		return NULL;
	}

	KeyValues * event = new KeyValues( eventtype->name );

	KeyValues * key = eventtype->legacyKeys->GetFirstSubKey();

	while ( key )
	{
		const char * keyName = key->GetName();

		if ( Q_strcmp(keyName,"eventid") == 0 ||
			 Q_strcmp(keyName,"priority") == 0 ||
			 Q_strcmp(keyName,"time") == 0 )
		{
			key = key->GetNextKey();	// ignore standard keys
			continue;
		}

		int type = key->GetInt();

		switch ( type )
		{
			case 0 : if ( buf->ReadString( stringbuf, 1024) )
						event->SetString( keyName, stringbuf );
					 break;
			case 1 : event->SetFloat( keyName, buf->ReadFloat() ); break;
			case 2 : event->SetInt( keyName, buf->ReadLong() ); break;
			case 3 : event->SetInt( keyName, buf->ReadShort() ); break;
			case 4 : event->SetInt( keyName, buf->ReadByte() ); break;
			case 5 : event->SetInt( keyName, buf->ReadByte() ); break;
			default: DevMsg(1, "CGameEventManagerOld:: unkown type %i in key '%s'.\n", type, key->GetName() ); break;

		}

		key = key->GetNextKey();
	}

	if ( buf->IsOverflowed() )
	{
		event->deleteThis();
		return NULL;
	}
	return event;
}
