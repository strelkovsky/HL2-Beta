#pragma once
enum EP3StreamType { STREAM_FIRE, STREAM_FUEL, STREAM_WATER };
void PrecacheEP3Streams(CBaseEntity *gun);
void FireEP3Stream(CBasePlayer *owner, CBaseEntity *gun, EP3StreamType kind);
