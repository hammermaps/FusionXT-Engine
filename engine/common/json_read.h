/*
json_read.h - small reader for the JSON data files of the engine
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

#ifndef JSON_READ_H
#define JSON_READ_H

#include "common.h"

// what JSON_Next returns besides the characters { } [ ] :
#define JSON_END    0	// the file ends, or it is broken
#define JSON_STRING 's'
#define JSON_VALUE  'v'	// number, true, false or null

typedef struct
{
	const char *data;
	int        line;
} json_reader_t;

// The next token; commas are skipped, "//" and "/* */" are comments. The text of strings and values is put into "out".
int JSON_Next( json_reader_t *json, char *out, size_t size );
// the next string in an object as "key": false at its end
qboolean JSON_Key( json_reader_t *json, char *key, size_t size );
// skips the value which follows
qboolean JSON_Skip( json_reader_t *json );
// reads [ n, n, ... ] or one number into "values", returns their count
int JSON_Numbers( json_reader_t *json, float *values, int count );

#endif // JSON_READ_H
