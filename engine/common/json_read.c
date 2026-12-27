/*
json_read.c - small reader for the JSON data files of the engine
Copyright (C) 2026 PrimeXT contributors

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/

#include "json_read.h"

static void JSON_Space( json_reader_t *json )
{
	for( const char *p = json->data;; )
	{
		if( *p == '\n' )
			json->line++;

		if( *p == ' ' || *p == '\t' || *p == '\r' || *p == '\n' || *p == ',' )
			p++;
		else if( p[0] == '/' && p[1] == '/' )
		{
			while( *p && *p != '\n' )
				p++;
		}
		else if( p[0] == '/' && p[1] == '*' )
		{
			for( p += 2; *p && !( p[0] == '*' && p[1] == '/' ); p++ )
				json->line += *p == '\n';
			if( *p )
				p += 2;
		}
		else
		{
			json->data = p;
			return;
		}
	}
}

static qboolean JSON_Hex( const char *p, uint *code )
{
	*code = 0;
	for( int i = 0; i < 4; i++ )
	{
		const int c = Q_tolower( p[i] );
		if( c >= '0' && c <= '9' )
			*code = *code * 16 + c - '0';
		else if( c >= 'a' && c <= 'f' )
			*code = *code * 16 + c - 'a' + 10;
		else return false;
	}
	return true;
}

int JSON_Next( json_reader_t *json, char *out, size_t size )
{
	size_t len = 0;

	if( size )
		out[0] = 0;

	// UTF-8 byte order mark
	if( !Q_strncmp( json->data, "\xEF\xBB\xBF", 3 ))
		json->data += 3;

	JSON_Space( json );
	const char *p = json->data;
	const char c = *p;

	if( !c )
		return JSON_END;

	if( Q_strchr( "{}[]:", c ))
	{
		json->data = p + 1;
		return c;
	}

#define PUT( x ) do { if( len + 1 < size ) out[len++] = (x); } while( 0 )
	if( c != '"' )
	{
		while( *p && !Q_strchr( " \t\r\n,{}[]:\"", *p ))
			PUT( *p++ );
		if( size )
			out[len] = 0;
		json->data = p;
		return JSON_VALUE;
	}

	for( p++; *p != '"'; p++ )
	{
		if( !*p )
			return JSON_END;

		if( *p != '\\' )
		{
			PUT( *p );
			continue;
		}

		uint code;
		switch( *++p )
		{
		case 'n': PUT( '\n' ); break;
		case 't': PUT( '\t' ); break;
		case 'r': PUT( '\r' ); break;
		case 'b': PUT( '\b' ); break;
		case 'f': PUT( '\f' ); break;
		case 'u':
			if( !JSON_Hex( p + 1, &code ))
				return JSON_END;
			p += 4;
			// as UTF-8; pairs for characters above the basic plane are not needed here
			if( code < 0x80 )
				PUT( code );
			else if( code < 0x800 )
			{
				PUT( 0xC0 | code >> 6 );
				PUT( 0x80 | ( code & 0x3F ));
			}
			else
			{
				PUT( 0xE0 | code >> 12 );
				PUT( 0x80 | ( code >> 6 & 0x3F ));
				PUT( 0x80 | ( code & 0x3F ));
			}
			break;
		case 0:
			return JSON_END;
		default:
			PUT( *p );
			break;
		}
	}
#undef PUT

	if( size )
		out[len] = 0;
	json->data = p + 1;
	return JSON_STRING;
}

qboolean JSON_Key( json_reader_t *json, char *key, size_t size )
{
	char colon[4];

	if( JSON_Next( json, key, size ) != JSON_STRING )
		return false;
	return JSON_Next( json, colon, sizeof( colon )) == ':';
}

qboolean JSON_Skip( json_reader_t *json )
{
	char token[4];
	int  depth = 0;

	do
	{
		const int type = JSON_Next( json, token, sizeof( token ));
		if( type == JSON_END )
			return false;
		if( type == '{' || type == '[' )
			depth++;
		else if( type == '}' || type == ']' )
			depth--;
	} while( depth > 0 || ( depth == 0 && *json->data == ':' ));

	return depth == 0;
}

int JSON_Numbers( json_reader_t *json, float *values, int count )
{
	char token[32];
	int  found = 0, type = JSON_Next( json, token, sizeof( token ));

	if( type == JSON_VALUE )
	{
		values[0] = Q_atof( token );
		return 1;
	}

	if( type != '[' )
		return 0;

	while(( type = JSON_Next( json, token, sizeof( token ))) == JSON_VALUE )
	{
		if( found < count )
			values[found++] = Q_atof( token );
	}
	return type == ']' ? found : 0;
}
