/*
mouth_curve.c - how far a mouth is open during a recording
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

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "mouth_curve.h"

#define PI		3.14159265358979323846
#define VOICE_LOW	150.0	// Hz. Vowels are between these limits. Below is noise of the room,
#define VOICE_HIGH	1300.0	// above are sounds like "s", which are spoken with closed teeth
#define QUIET		0.01f	// recordings below this loudness do not open the mouth completely
#define GATE		0.12f	// breathing and noise between the words
#define OPEN_TIME	0.040f	// seconds
#define CLOSE_TIME	0.060f
#define AHEAD		2	// values. A mouth starts to open shortly before the sound

typedef struct
{
	double b0, b1, b2, a1, a2;
	double x1, x2, y1, y2;
} biquad_t;

static void Biquad_Init( biquad_t *f, int highpass, double freq, double rate )
{
	const double w = 2.0 * PI * freq / rate;
	const double alpha = sin( w ) * 0.70710678, c = cos( w ), a0 = 1.0 + alpha;

	memset( f, 0, sizeof( *f ));
	f->b1 = ( highpass ? -( 1.0 + c ) : 1.0 - c ) / a0;
	f->b0 = f->b2 = fabs( f->b1 ) * 0.5;
	f->a1 = -2.0 * c / a0;
	f->a2 = ( 1.0 - alpha ) / a0;
}

static double Biquad_Run( biquad_t *f, double x )
{
	const double y = f->b0 * x + f->b1 * f->x1 + f->b2 * f->x2 - f->a1 * f->y1 - f->a2 * f->y2;

	f->x2 = f->x1;
	f->x1 = x;
	f->y2 = f->y1;
	f->y1 = y;
	return y;
}

static float Clamp01( float value )
{
	return value < 0.0f ? 0.0f : value > 1.0f ? 1.0f : value;
}

// the lips: little to hear above 1600 Hz and most below 600 Hz are round vowels, much above is a wide mouth
static void MouthCurve_Shapes( int length, const float *bands, const unsigned char *curve, unsigned char *wide, unsigned char *round_ )
{
	const float step = 1.0f - expf( -1.0f / ( CLOSE_TIME * MOUTH_CURVE_RATE ));
	float shown_wide = 0.0f, shown_round = 0.0f;

	for( int i = 0; i < length; i++ )
	{
		const int at = i + AHEAD < length ? i + AHEAD : length - 1;
		const float low = sqrtf( bands[at] ), middle = sqrtf( bands[length + at] ), high = sqrtf( bands[length * 2 + at] );
		const float open = Clamp01( curve[i] / 128.0f );
		float w = 0.0f, r = 0.0f;

		if( low + middle + high > 0.0f )
		{
			w = Clamp01(( high / ( low + middle + high ) - 0.10f ) / 0.20f );
			r = Clamp01(( low / ( low + middle + 1e-9f ) - 0.55f ) / 0.25f ) * ( 1.0f - w );
		}

		shown_wide += ( w * open - shown_wide ) * step;
		shown_round += ( r * open - shown_round ) * step;
		if( wide )
			wide[i] = (unsigned char)( shown_wide * 255.0f + 0.5f );
		if( round_ )
			round_[i] = (unsigned char)( shown_round * 255.0f + 0.5f );
	}
}

static int CompareFloats( const void *a, const void *b )
{
	const float x = *(const float *)a, y = *(const float *)b;
	return ( x > y ) - ( x < y );
}

int MouthCurve_Length( int samples, int rate )
{
	if( samples <= 0 || rate <= 0 )
		return 0;
	return (int)(( (long long)samples * MOUTH_CURVE_RATE + rate - 1 ) / rate );
}

void MouthCurve_Build( const void *data, int width, int channels, int rate, int samples, float *work, unsigned char *curve,
	unsigned char *wide, unsigned char *round_ )
{
	const int length = MouthCurve_Length( samples, rate );
	float *energy = work, *sorted = work + length, *bands = work + length * 2;
	const double high = rate * 0.45 < VOICE_HIGH ? rate * 0.45 : VOICE_HIGH;
	biquad_t low_cut, high_cut[2];
	static const double limits[3][2] = { { VOICE_LOW, 600.0 }, { 600.0, 1400.0 }, { 1600.0, 3200.0 } };
	biquad_t band[3][4];	// two of each, a formant beside a band would count in it

	if( length <= 0 )
		return;

	Biquad_Init( &low_cut, 1, VOICE_LOW, rate );
	Biquad_Init( &high_cut[0], 0, high, rate );
	high_cut[1] = high_cut[0];
	memset( energy, 0, sizeof( *energy ) * length );
	memset( bands, 0, sizeof( *bands ) * length * 3 );
	for( int b = 0; b < 3; b++ )
	{
		Biquad_Init( &band[b][0], 1, limits[b][0], rate );
		Biquad_Init( &band[b][1], 0, rate * 0.45 < limits[b][1] ? rate * 0.45 : limits[b][1], rate );
		band[b][2] = band[b][0];
		band[b][3] = band[b][1];
	}

	for( int i = 0; i < samples; i++ )
	{
		double x = 0.0;

		for( int c = 0; c < channels; c++ )
			x += width == 1 ? ((const signed char *)data)[i * channels + c] / 128.0 : ((const short *)data)[i * channels + c] / 32768.0;

		for( int b = 0; b < 3; b++ )
		{
			double part = x / channels;
			for( int f = 0; f < 4; f++ )
				part = Biquad_Run( &band[b][f], part );
			bands[length * b + (long long)i * MOUTH_CURVE_RATE / rate] += (float)( part * part );
		}
		x = Biquad_Run( &high_cut[1], Biquad_Run( &high_cut[0], Biquad_Run( &low_cut, x / channels )));
		energy[(long long)i * MOUTH_CURVE_RATE / rate] += (float)( x * x * MOUTH_CURVE_RATE / rate );
	}

	// loudness in windows of 20 ms, which overlap
	float before = 0.0f;
	for( int i = 0; i < length; i++ )
	{
		const float current = energy[i];
		const float after = i + 1 < length ? energy[i + 1] : 0.0f;

		energy[i] = sorted[i] = sqrtf( before * 0.25f + current * 0.5f + after * 0.25f );
		before = current;
	}

	// the loud vowels of this recording open the mouth completely
	qsort( sorted, length, sizeof( *sorted ), CompareFloats );
	float loud = sorted[(int)(( length - 1 ) * 0.95f )];
	if( loud < QUIET )
		loud = QUIET;

	const float open_step = 1.0f - expf( -1.0f / ( OPEN_TIME * MOUTH_CURVE_RATE ));
	const float close_step = 1.0f - expf( -1.0f / ( CLOSE_TIME * MOUTH_CURVE_RATE ));
	float value = 0.0f;

	for( int i = 0; i < length; i++ )
	{
		float target = ( powf( energy[i + AHEAD < length ? i + AHEAD : length - 1] / loud, 0.7f ) - GATE ) / ( 1.0f - GATE );

		target = target < 0.0f ? 0.0f : target > 1.0f ? 1.0f : target;
		value += ( target - value ) * ( target > value ? open_step : close_step );
		curve[i] = (unsigned char)( value * 255.0f + 0.5f );
	}

	if( wide || round_ )
		MouthCurve_Shapes( length, bands, curve, wide, round_ );
}
