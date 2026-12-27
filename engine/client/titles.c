/*
titles.c - titles.json parser
Copyright (C) 2010 Uncle Mike

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/

#include "common.h"
#include "client.h"
#include "json_read.h"
#include "tests.h"

/*
{ "messages": { "NAME": { "text": "...", "position": [x, y], "effect": 2, "color": [r, g, b], "color2": [r, g, b],
  "fadein": 0.1, "fadeout": 0.5, "holdtime": 3, "fxtime": 0.25 } } }
A value which is left out is 0.
*/
static qboolean TitleParseValue( json_reader_t *json, const char *key, client_textmessage_t *msg )
{
	float v[3] = { 0 };

	if( !Q_stricmp( key, "position" ))
	{
		if( JSON_Numbers( json, v, 2 ) != 2 )
			return false;
		msg->x = v[0];
		msg->y = v[1];
	}
	else if( !Q_stricmp( key, "color" ) || !Q_stricmp( key, "color2" ))
	{
		if( JSON_Numbers( json, v, 3 ) != 3 )
			return false;
		byte *color = !Q_stricmp( key, "color" ) ? &msg->r1 : &msg->r2;
		for( int i = 0; i < 3; i++ )
			color[i] = v[i];
	}
	else if( !Q_stricmp( key, "effect" ) || !Q_stricmp( key, "fadein" ) || !Q_stricmp( key, "fadeout" )
		|| !Q_stricmp( key, "holdtime" ) || !Q_stricmp( key, "fxtime" ))
	{
		if( JSON_Numbers( json, v, 1 ) != 1 )
			return false;
		if( !Q_stricmp( key, "effect" )) msg->effect = v[0];
		else if( !Q_stricmp( key, "fadein" )) msg->fadein = v[0];
		else if( !Q_stricmp( key, "fadeout" )) msg->fadeout = v[0];
		else if( !Q_stricmp( key, "holdtime" )) msg->holdtime = v[0];
		else msg->fxtime = v[0];
	}
	else return JSON_Skip( json );

	return true;
}

client_textmessage_t *CL_TextMessageParse( poolhandle_t mempool, char *pfile, int fileSize, int *numTitles )
{
	json_reader_t json = { pfile, 1 };
	client_textmessage_t *list = NULL;
	char *strings = NULL, key[512], name[512], text[8192];
	size_t used = 0, allocated = 0;
	int count = 0, max = 0;
	qboolean ok = false;

	*numTitles = 0;

	if( JSON_Next( &json, key, sizeof( key )) != '{' || !JSON_Key( &json, key, sizeof( key ))
		|| Q_stricmp( key, "messages" ) || JSON_Next( &json, key, sizeof( key )) != '{' )
		goto done;

	while( 1 )
	{
		int type = JSON_Next( &json, name, sizeof( name ));
		if( type == '}' )
		{
			ok = true;
			break;
		}

		if( type != JSON_STRING || JSON_Next( &json, key, sizeof( key )) != ':' || JSON_Next( &json, key, sizeof( key )) != '{' )
			break;

		client_textmessage_t msg = { 0 };
		text[0] = 0;
		qboolean good = true;

		while( good && ( type = JSON_Next( &json, key, sizeof( key ))) == JSON_STRING )
		{
			char colon[4];
			good = JSON_Next( &json, colon, sizeof( colon )) == ':';
			if( good && !Q_stricmp( key, "text" ))
				good = JSON_Next( &json, text, sizeof( text )) == JSON_STRING;
			else if( good )
				good = TitleParseValue( &json, key, &msg );
		}

		if( !good || type != '}' )
			break;

		// names and texts are moved behind the list at the end, keep their places until then
		const size_t namelen = Q_strlen( name ) + 1, textlen = Q_strlen( text ) + 1;
		if( used + namelen + textlen > allocated )
		{
			allocated = ( used + namelen + textlen ) * 2;
			strings = Mem_Realloc( mempool, strings, allocated );
		}
		if( count == max )
		{
			max = max ? max * 2 : 256;
			list = Mem_Realloc( mempool, list, max * sizeof( *list ));
		}
		msg.pName = (char *)used;
		memcpy( strings + used, name, namelen );
		used += namelen;
		msg.pMessage = (char *)used;
		memcpy( strings + used, text, textlen );
		used += textlen;
		list[count++] = msg;
	}

done:
	if( !ok )
		Con_Printf( S_ERROR "%s: broken file at line %d\n", __func__, json.line );

	client_textmessage_t *out = NULL;
	if( ok && count )
	{
		out = Mem_Malloc( mempool, count * sizeof( *out ) + used );
		memcpy( out, list, count * sizeof( *out ));
		char *base = (char *)( out + count );
		memcpy( base, strings, used );
		for( int i = 0; i < count; i++ )
		{
			out[i].pName = base + (uintptr_t)out[i].pName;
			out[i].pMessage = base + (uintptr_t)out[i].pMessage;
		}
		*numTitles = count;
		Con_Reportf( "%s: parsed %d text messages\n", __func__, count );
	}

	if( list )
		Mem_Free( list );
	if( strings )
		Mem_Free( strings );
	return out;
}

#if XASH_ENGINE_TESTS

void Test_RunTitles( void )
{
	poolhandle_t mempool = Mem_AllocPool( __func__ );
	int num_titles = 0;
	char titles[] =
	"// comment\n"
	"{ \"messages\": {\n"
	"\"TITLE\": { \"text\": \"Hello\\nworld \\\"q\\\"\", \"color\": [1, 2, 3], \"position\": [7, -1], \"holdtime\": 321 },\n"
	"\"TITLE2\": { \"unknown\": { \"a\": [1] }, \"text\": \"x\", \"effect\": 2, },\n"
	"} }\n";
	char broken[] = "{ \"messages\": { \"A\": { \"text\": ";

	TASSERT_EQp( CL_TextMessageParse( mempool, broken, Q_strlen( broken ), &num_titles ), NULL );
	TASSERT_EQi( num_titles, 0 );

	client_textmessage_t *m = CL_TextMessageParse( mempool, titles, Q_strlen( titles ), &num_titles );
	TASSERT_EQi( num_titles, 2 );
	TASSERT_NEQp( m, NULL );
	TASSERT_STR( m[0].pName, "TITLE" );
	TASSERT_STR( m[0].pMessage, "Hello\nworld \"q\"" );
	TASSERT_EQi( m[0].b1, 3 );
	TASSERT_EQi( m[0].x, 7 );
	TASSERT_EQi( m[0].holdtime, 321 );
	TASSERT_STR( m[1].pName, "TITLE2" );
	TASSERT_EQi( m[1].effect, 2 );

	Mem_Free( m );
	Mem_FreePool( &mempool );
}

#endif // XASH_ENGINE_TESTS
