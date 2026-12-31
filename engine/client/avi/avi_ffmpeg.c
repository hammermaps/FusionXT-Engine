/*
avi_ffmpreg.c - playing AVI files (ffmpeg backend)
Copyright (C) FTEQW developers (for plugins/avplug/avdecode.c)
Copyright (C) Sam Lantinga (for tests/testffmpeg.c)
Copyright (C) 2023-2024 Alibek Omarov

This program is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.
*/

#include "defaults.h"
#include "common.h"
#include "client.h"

static qboolean avi_initialized;
static poolhandle_t avi_mempool;

#if XASH_AVI == AVI_FFMPEG
#include "avi_ffmpeg.h"

// pictures are converted to the format of the textures in a thread of their own per movie
#if XASH_SDL == 3
#include <SDL3/SDL.h>
#define AVI_THREADS 1
typedef SDL_Mutex avi_mutex_t;
typedef SDL_Condition avi_cond_t;
#elif XASH_SDL == 2
#include <SDL.h>
#define AVI_THREADS 1
typedef SDL_mutex avi_mutex_t;
typedef SDL_cond avi_cond_t;
#define SDL_CreateCondition    SDL_CreateCond
#define SDL_DestroyCondition   SDL_DestroyCond
#define SDL_WaitCondition      SDL_CondWait
#define SDL_BroadcastCondition SDL_CondBroadcast
#endif

#if AVI_THREADS
typedef enum
{
	CONVERT_IDLE = 0,
	CONVERT_BUSY, // the thread owns job and target
	CONVERT_DONE, // target holds a new picture
} avi_convert_t;

typedef struct
{
	SDL_Thread *thread;
	avi_mutex_t *lock;
	avi_cond_t *changed;
	AVFrame *job;
	byte *back;
	byte *target;           // where the thread writes: back or the mapped buffer
	unsigned int buffer;    // of the graphics card
	avi_convert_t state;
	qboolean quit;
} avi_converter_t;
#endif // AVI_THREADS

struct movie_state_s
{
	// ffmpeg contexts
	AVFormatContext *fmt_ctx;
	AVCodecContext *video_ctx;
	AVCodecContext *audio_ctx;
	struct SwsContext *sws_ctx;
	struct SwsContext *color_ctx; // scales a picture to its average colour
	struct SwrContext *swr_ctx;

	AVPacket *pkt;
	AVFrame *aframe;
	AVFrame *vframe;
	AVFrame *vframe_copy;

	int64_t first_time;
	int64_t last_time;
	int64_t think_time; // when the movie was asked for last

#if AVI_THREADS
	avi_converter_t convert;
#endif

	// video stream
	byte *dst;
	double duration;
	int video_stream;
	int xres;
	int yres;
	int dst_linesize;
	enum AVPixelFormat pix_fmt;

	// rendering video parameters
	int x, y, w, h; // passed to R_DrawStretchRaw
	int texture; // passed to R_UploadStretchRaw

	// audio stream
	int audio_stream;
	int channels;
	int rate;
	enum AVSampleFormat s_fmt;
	int in_channels;
	int in_fmt;

	byte *cached_audio;
	size_t cached_audio_buf_len; // absolute size of cached_audio array
	size_t cached_audio_len; // how many data in bytes we have in cached_audio array
	size_t cached_audio_pos; // how far we've read into cached_audio array

	// rendering audio parameters
	float attn;
	int16_t entnum; // MAX_ENTITY_BITS is 13
	byte volume;
	byte active : 1;
	byte quiet  : 1;
	byte paused : 1;
	byte has_picture : 1;
	byte color[3];      // average of the shown picture
	byte next_color[3]; // of the converted one, written with it
};

qboolean AVI_SetParm( movie_state_t *Avi, enum movie_parms_e parm, ... )
{
	qboolean ret = true;
	va_list va;
	va_start( va, parm );

	while( parm != AVI_PARM_LAST )
	{
		float fval;
		int val;

		switch( parm )
		{
		case AVI_RENDER_TEXNUM:
			Avi->texture = va_arg( va, int );
			break;
		case AVI_RENDER_X:
			Avi->x = va_arg( va, int );
			break;
		case AVI_RENDER_Y:
			Avi->y = va_arg( va, int );
			break;
		case AVI_RENDER_W:
			Avi->w = va_arg( va, int );
			break;
		case AVI_RENDER_H:
			Avi->h = va_arg( va, int );
			break;
		case AVI_REWIND:
			if( Avi->audio_ctx )
				pavcodec_flush_buffers( Avi->audio_ctx );
			pavcodec_flush_buffers( Avi->video_ctx );
			Avi->cached_audio_len = Avi->cached_audio_pos = 0;
			Avi->last_time = -1;
			Avi->first_time = 0;
			pav_seek_frame( Avi->fmt_ctx, -1, 0, AVSEEK_FLAG_FRAME | AVSEEK_FLAG_BACKWARD );
			break;
		case AVI_ENTNUM:
			val = va_arg( va, int );
			Avi->entnum = bound( 0, val, MAX_EDICTS );
			break;
		case AVI_VOLUME:
			val = va_arg( va, int );
			Avi->volume = bound( 0, val, 255 );
			break;
		case AVI_ATTN:
			fval = va_arg( va, double );
			Avi->attn = Q_max( 0.0f, fval );
			break;
		case AVI_GET_COLOR:
		{
			byte *color = va_arg( va, byte * );
			memcpy( color, Avi->color, sizeof( Avi->color ));
			break;
		}
		case AVI_PAUSE:
			Avi->paused = true;
			break;
		case AVI_RESUME:
			Avi->paused = false;
			break;
		default:
			ret = false;
		}

		parm = va_arg( va, enum movie_parms_e );
	}

	va_end( va );

	return ret;
}

static void AVI_SpewError( qboolean quiet, const char *fmt, ... ) FORMAT_CHECK( 2 );
static void AVI_SpewError( qboolean quiet, const char *fmt, ... )
{
	char buf[MAX_VA_STRING];
	va_list va;

	if( quiet )
		return;

	va_start( va, fmt );
	Q_vsnprintf( buf, sizeof( buf ), fmt, va );
	va_end( va );

	Con_Printf( S_ERROR "%s", buf );
}

static void AVI_SpewAvError( qboolean quiet, const char *func, int numerr )
{
	if( !quiet )
	{
		char errstr[AV_ERROR_MAX_STRING_SIZE];
		pav_strerror( numerr, errstr, sizeof( errstr ));
		Con_Printf( S_ERROR "%s: %s (%d)\n", func, errstr, numerr );
	}
}

static int AVI_OpenCodecContext( AVCodecContext **dst_dec_ctx, AVFormatContext *fmt_ctx, enum AVMediaType type, qboolean quiet )
{
	const AVCodec *dec;
	AVCodecContext *dec_ctx;
	AVStream *st;
	int idx, ret;

	if(( ret = pav_find_best_stream( fmt_ctx, type, -1, -1, NULL, 0 )) < 0 )
	{
		AVI_SpewAvError( quiet, "av_find_best_stream", ret );
		return ret;
	}

	idx = ret;
	st = fmt_ctx->streams[idx];

	if( !( dec = pavcodec_find_decoder( st->codecpar->codec_id )))
	{
		AVI_SpewError( quiet, S_ERROR "Failed to find %s codec\n", pav_get_media_type_string( type ));
		return AVERROR( EINVAL );
	}

	if( !( dec_ctx = pavcodec_alloc_context3( dec )))
	{
		AVI_SpewError( quiet, S_ERROR "Failed to allocate %s codec context", dec->name );
		return AVERROR( ENOMEM );
	}
	if(( ret = pavcodec_parameters_to_context( dec_ctx, st->codecpar )) < 0 )
	{
		AVI_SpewAvError( quiet, "avcodec_parameters_to_context", ret );
		pavcodec_free_context( &dec_ctx );
		return ret;
	}

	dec_ctx->pkt_timebase = st->time_base;

	// pictures are decoded in the background, the frame of the game only waits for the next one
	if( type == AVMEDIA_TYPE_VIDEO )
		dec_ctx->thread_count = 4;

	if(( ret = pavcodec_open2( dec_ctx, dec, NULL )) < 0 )
	{
		AVI_SpewAvError( quiet, "avcodec_open2", ret );
		pavcodec_free_context( &dec_ctx );
		return ret;
	}

	*dst_dec_ctx = dec_ctx;
	return idx; // always positive
}

int AVI_GetVideoFrameNumber( movie_state_t *Avi, float time )
{
	return 0;
}

qboolean AVI_GetVideoInfo( movie_state_t *Avi, int *xres, int *yres, float *duration )
{
	if( !Avi->active )
		return false;

	if( xres )
		*xres = Avi->xres;

	if( yres )
		*yres = Avi->yres;

	if( duration )
		*duration = Avi->duration;

	return true;
}

qboolean AVI_HaveAudioTrack( const movie_state_t *Avi )
{
	return Avi ? Avi->active && Avi->audio_ctx : false;
}

// just let it compile, bruh!
// not available: pictures go straight to the card
byte *AVI_GetVideoFrame( movie_state_t *Avi, int target )
{
	return NULL;
}

static void AVI_StreamAudio( movie_state_t *Avi )
{
	rawchan_t *ch;

	// keep the same semantics, when S_RAW_SOUND_SOUNDTRACK doesn't play if S_StartStreaming wasn't enabled
	qboolean disable_stream = Avi->entnum == S_RAW_SOUND_SOUNDTRACK ? !snd.streaming : false;

	if( !snd.initialized || disable_stream || cl.paused || !Avi->cached_audio )
		return;

	ch = S_FindRawChannel( Avi->entnum, true );

	if( !ch )
		return;

	ch->master_vol = Avi->volume;
	ch->dist_mult = (Avi->attn / SND_CLIP_DISTANCE);

	if( ch->s_rawend < snd.soundtime )
		ch->s_rawend = snd.soundtime;

	while( ch->s_rawend < snd.soundtime + ch->max_samples )
	{
		int buffer_samples = ch->max_samples - (ch->s_rawend - snd.soundtime);
		int file_samples = buffer_samples * ((float)Avi->rate / SOUND_DMA_SPEED);
		int file_bytes;
		size_t copy;

		if( file_samples <= 1 ) return; // no more samples need

		file_bytes = file_samples * pav_get_bytes_per_sample( Avi->s_fmt ) * Avi->channels;

		if( file_bytes > ch->max_samples )
		{
			file_bytes = ch->max_samples;
			file_samples = file_bytes / ( pav_get_bytes_per_sample( Avi->s_fmt ) * Avi->channels );
		}

		copy = Q_min( file_bytes, Q_max( Avi->cached_audio_len - Avi->cached_audio_pos, 0 ));

		if( !copy )
			break;

		if( file_bytes > copy )
		{
			file_bytes = copy;
			file_samples = file_bytes / ( pav_get_bytes_per_sample( Avi->s_fmt ) * Avi->channels );
		}

		S_RawSamplesStereo( ch, file_samples, Avi->rate, pav_get_bytes_per_sample( Avi->s_fmt ), Avi->channels, Avi->cached_audio + Avi->cached_audio_pos );
		Avi->cached_audio_pos += copy;
	}
}

static void AVI_HandleAudio( movie_state_t *Avi, const AVFrame *frame )
{
	int samples = frame->nb_samples;
	size_t len = samples * pav_get_bytes_per_sample( Avi->s_fmt ) * Avi->channels;

	// resampler was set up for the format stream had when it was opened
	if( samples <= 0 || frame->ch_layout.nb_channels != Avi->in_channels || frame->format != Avi->in_fmt )
		return;

	// allocate data
	if( !Avi->cached_audio )
	{
		Avi->cached_audio_buf_len = len;
		Avi->cached_audio_pos = 0;
		Avi->cached_audio_len = 0;
		Avi->cached_audio = Mem_Malloc( avi_mempool, len );
	}
	else
	{
		if( Avi->cached_audio_pos )
		{
			// Con_Printf( "%s: erasing old data of size %d\n", __func__, Avi->cached_audio_pos );
			Avi->cached_audio_len -= Avi->cached_audio_pos;
			memmove( Avi->cached_audio, Avi->cached_audio + Avi->cached_audio_pos, Avi->cached_audio_len );
			Avi->cached_audio_pos = 0;
		}

		if( len + Avi->cached_audio_len > Avi->cached_audio_buf_len )
		{
			// Con_Printf( "%s: resizing old buffer of size %d to size %d\n", __func__, Avi->cached_audio_buf_len, len + Avi->cached_audio_buf_len );
			Avi->cached_audio_buf_len = len + Avi->cached_audio_len;
			Avi->cached_audio = Mem_Realloc( avi_mempool, Avi->cached_audio, Avi->cached_audio_buf_len );
		}
	}

	uint8_t *ptr = Avi->cached_audio + Avi->cached_audio_len;
	int outsamples = pswr_convert( Avi->swr_ctx, &ptr, samples, (void *)frame->data, samples );

	if( outsamples > 0 )
		Avi->cached_audio_len += outsamples * pav_get_bytes_per_sample( Avi->s_fmt ) * Avi->channels;

	// Con_Printf( "%s: got audio chunk of size %d samples\n", __func__, outsamples );
}

static void AVI_Convert( movie_state_t *Avi, AVFrame *frame, byte *dst )
{
	psws_scale( Avi->sws_ctx, (void*)frame->data, frame->linesize, 0, Avi->video_ctx->height, &dst, &Avi->dst_linesize );

	if( Avi->color_ctx )
	{
		byte pixel[16] = { 0 };
		byte *out[4] = { pixel };
		const int linesize[4] = { sizeof( pixel ) };

		psws_scale( Avi->color_ctx, (void*)frame->data, frame->linesize, 0, Avi->video_ctx->height, out, linesize );
		Avi->next_color[0] = pixel[2]; // BGR0
		Avi->next_color[1] = pixel[1];
		Avi->next_color[2] = pixel[0];
	}
	pav_frame_unref( frame );
}

#if AVI_THREADS
static int SDLCALL AVI_ConvertThread( void *data )
{
	movie_state_t *Avi = data;
	avi_converter_t *c = &Avi->convert;

	SDL_LockMutex( c->lock );
	while( !c->quit )
	{
		if( c->state != CONVERT_BUSY )
		{
			SDL_WaitCondition( c->changed, c->lock );
			continue;
		}

		SDL_UnlockMutex( c->lock );
		AVI_Convert( Avi, c->job, c->target );
		SDL_LockMutex( c->lock );

		c->state = CONVERT_DONE;
		SDL_BroadcastCondition( c->changed );
	}
	SDL_UnlockMutex( c->lock );

	return 0;
}

static void AVI_StopConverter( movie_state_t *Avi )
{
	avi_converter_t *c = &Avi->convert;

	if( c->thread )
	{
		SDL_LockMutex( c->lock );
		c->quit = true;
		SDL_BroadcastCondition( c->changed );
		SDL_UnlockMutex( c->lock );
		SDL_WaitThread( c->thread, NULL );
	}

	if( c->changed )
		SDL_DestroyCondition( c->changed );
	if( c->lock )
		SDL_DestroyMutex( c->lock );
	pav_frame_free( &c->job );
	pav_free( c->back );
	if( c->buffer && ref.initialized && ref.dllFuncs.GL_FreePictureBuffer )
		ref.dllFuncs.GL_FreePictureBuffer( &c->buffer );
	memset( c, 0, sizeof( *c ));
}

static qboolean AVI_StartConverter( movie_state_t *Avi )
{
	avi_converter_t *c = &Avi->convert;
	byte *back[4];
	int linesize[4];

	if( c->thread )
		return true;

	if( pav_image_alloc( back, linesize, Avi->xres, Avi->yres, AV_PIX_FMT_BGR0, 1 ) < 0 )
		return false;

	c->back = back[0];
	c->job = pav_frame_alloc();
	c->lock = SDL_CreateMutex();
	c->changed = SDL_CreateCondition();

	if( c->job && c->lock && c->changed )
		c->thread = SDL_CreateThread( AVI_ConvertThread, "movie converter", Avi );

	if( !c->thread )
	{
		AVI_StopConverter( Avi );
		return false;
	}

	return true;
}
#endif // AVI_THREADS

#if AVI_THREADS
// where the thread shall write the next picture
static byte *AVI_PictureTarget( movie_state_t *Avi, int texnum )
{
	avi_converter_t *c = &Avi->convert;

	// only if the texture takes the picture as it is
	const qboolean direct = texnum > 0 && ref.dllFuncs.GL_MapPictureBuffer && ref.dllFuncs.GL_UploadPictureBuffer
		&& ( Avi->texture == 0 || ( Avi->w == Avi->xres && Avi->h == Avi->yres ));

	if( direct )
	{
		// scalers may write a little beyond the end of the last line
		byte *mapped = ref.dllFuncs.GL_MapPictureBuffer( &c->buffer, (size_t)Avi->dst_linesize * Avi->yres + 256 );

		if( mapped )
			return mapped;
	}

	return c->back;
}
#endif // AVI_THREADS

static void AVI_UploadPicture( movie_state_t *Avi, int texnum )
{
	if( texnum <= 0 )
		return;

	// the screen has a texture of the size of the movie, others get what they ask for
	const int width = Avi->texture ? Avi->w : Avi->xres;
	const int height = Avi->texture ? Avi->h : Avi->yres;

	ref.dllFuncs.GL_UpdateTexture( texnum, Avi->xres, Avi->yres, width, height, Avi->dst, PF_BGRA_32 );
}

/*
================
AVI_UpdatePicture

hands the newest decoded frame (in vframe_copy) to the converter and puts what it has finished
into the texture. Returns true if the texture got a new picture. With wait it gets the newest one.
================
*/
static qboolean AVI_UpdatePicture( movie_state_t *Avi, int texnum, qboolean wait )
{
	qboolean pending = Avi->vframe_copy->data[0] != NULL;
	qboolean fresh = false;

#if AVI_THREADS
	if(( pending || Avi->convert.thread ) && AVI_StartConverter( Avi ))
	{
		avi_converter_t *c = &Avi->convert;

		SDL_LockMutex( c->lock );
		while( 1 )
		{
			if( c->state == CONVERT_DONE )
			{
				// the thread is idle, the lock isn't needed for the card
				if( c->target != c->back )
				{
					if( ref.dllFuncs.GL_UploadPictureBuffer( c->buffer, texnum, Avi->xres, Avi->yres ))
						fresh = true;
				}
				else
				{
					byte *picture = Avi->dst;
					Avi->dst = c->back;
					c->back = picture;
					AVI_UploadPicture( Avi, texnum );
					fresh = true;
				}
				memcpy( Avi->color, Avi->next_color, sizeof( Avi->color ));
				c->state = CONVERT_IDLE;
			}

			// a frame which finds the thread busy waits and is replaced by a newer one
			if( c->state == CONVERT_IDLE && pending )
			{
				AVFrame *free_frame = c->job;
				c->job = Avi->vframe_copy;
				Avi->vframe_copy = free_frame;
				c->target = AVI_PictureTarget( Avi, texnum );
				c->state = CONVERT_BUSY;
				pending = false;
				SDL_BroadcastCondition( c->changed );
			}

			if( !wait || ( c->state == CONVERT_IDLE && !pending ))
				break;

			if( c->state == CONVERT_BUSY )
				SDL_WaitCondition( c->changed, c->lock );
		}
		SDL_UnlockMutex( c->lock );

		return fresh;
	}
#endif // AVI_THREADS

	if( pending )
	{
		AVI_Convert( Avi, Avi->vframe_copy, Avi->dst );
		memcpy( Avi->color, Avi->next_color, sizeof( Avi->color ));
		AVI_UploadPicture( Avi, texnum );
		fresh = true;
	}

	return fresh;
}

qboolean AVI_Think( movie_state_t *Avi )
{
	qboolean ended = false;

	if( !Avi->video_ctx )
		return false;

	const double timebase = (double)Avi->video_ctx->pkt_timebase.den / Avi->video_ctx->pkt_timebase.num;
	int64_t curtime = round( Platform_DoubleTime() * timebase );

	// movies of the world stand while a single player game does, those of menus keep the soundtrack number
	const qboolean game_stands = Avi->entnum != S_RAW_SOUND_SOUNDTRACK && cls.state == ca_active && !cl.background
		&& ( cl.paused || ( cl.maxclients == 1 && cls.key_dest != key_game ));
	const qboolean stands = Avi->paused || game_stands;

	if( !Avi->first_time ) // always remember at which timestamp we started playing
		Avi->first_time = curtime;
	else if( stands || curtime - Avi->think_time > timebase / 2 )
	{
		// time in which nobody asked, like for a screen out of sight, doesn't count either
		Avi->first_time += curtime - Avi->think_time;
		Avi->last_time += curtime - Avi->think_time;
	}
	Avi->think_time = curtime;

	// Con_NPrintf( 1, "cached_audio_buf_len = %zu", Avi->cached_audio_buf_len );

	while( !stands ) // try to get multiple decoded frames to keep up when we're running at low fps
	{
		int res;

		AVI_StreamAudio( Avi ); // always flush audio buffers

		// recalc time so we always play last possible frame
		curtime = round( Platform_DoubleTime() * timebase );

		if( Avi->last_time > curtime )
			break;

		// one frame at a time: the decoder threads hold back some, at the end too
		res = pavcodec_receive_frame( Avi->video_ctx, Avi->vframe );

		if( res == 0 )
		{
			Avi->last_time = Avi->first_time + Avi->vframe->best_effort_timestamp;

			if( FBitSet( Avi->vframe->flags, AV_FRAME_FLAG_CORRUPT|AV_FRAME_FLAG_DISCARD ))
				continue;

			if( Avi->vframe->decode_error_flags != 0 )
				continue;

			pav_frame_unref( Avi->vframe_copy );
			pav_frame_ref( Avi->vframe_copy, Avi->vframe );
			continue;
		}

		if( res != AVERROR( EAGAIN ))
		{
			if( res != AVERROR_EOF )
				AVI_SpewAvError( Avi->quiet, "avcodec_receive_frame (video)", res );
			ended = true;
			break;
		}

		// the decoder wants more
		if(( res = pav_read_frame( Avi->fmt_ctx, Avi->pkt )) < 0 )
		{
			if( res != AVERROR_EOF )
				AVI_SpewAvError( Avi->quiet, "av_read_frame", res );

			// hand out what is left
			if( pavcodec_send_packet( Avi->video_ctx, NULL ) < 0 )
			{
				ended = true;
				break;
			}
			continue;
		}

		if( Avi->pkt->stream_index == Avi->audio_stream && Avi->audio_ctx )
		{
			res = pavcodec_send_packet( Avi->audio_ctx, Avi->pkt );
			if( res < 0 )
				AVI_SpewAvError( Avi->quiet, "avcodec_send_packet (audio)", res );

			while( pavcodec_receive_frame( Avi->audio_ctx, Avi->aframe ) == 0 )
				AVI_HandleAudio( Avi, Avi->aframe );
		}
		else if( Avi->pkt->stream_index == Avi->video_stream )
		{
			res = pavcodec_send_packet( Avi->video_ctx, Avi->pkt );
			if( res < 0 )
				AVI_SpewAvError( Avi->quiet, "avcodec_send_packet (video)", res );
		}
		pav_packet_unref( Avi->pkt );
	}

	// the first picture has to be there at once, the last one too: a finished movie isn't asked again
	const int texnum = Avi->texture == 0 ? SCR_GetCinematicTexture() : Avi->texture;

	if( AVI_UpdatePicture( Avi, texnum, !Avi->has_picture || ended ))
		Avi->has_picture = true;

	if( Avi->texture == 0 )
	{
		int w = Avi->w >= 0 ? Avi->w : refState.width;
		int h = Avi->h >= 0 ? Avi->h : refState.height;

		ref.dllFuncs.R_DrawStretchPic( Avi->x, Avi->y, w, h, 0, 0, 1, 1, texnum );
	}

	if( ended )
		return false;

	return true;
}

void AVI_OpenVideo( movie_state_t *Avi, const char *filename, qboolean load_audio, int quiet )
{
	int ret;

	if( Avi->active )
		AVI_CloseVideo( Avi );

	if( !filename || !avi_initialized )
		return;

	Avi->active = false;
	Avi->quiet = quiet;
	Avi->video_ctx = Avi->audio_ctx = NULL;
	Avi->fmt_ctx = NULL;

	if(( ret = pavformat_open_input( &Avi->fmt_ctx, filename, NULL, NULL )) < 0 )
	{
		AVI_SpewAvError( quiet, "avformat_open_input", ret );
		return;
	}

	if(( ret = pavformat_find_stream_info( Avi->fmt_ctx, NULL )) < 0 )
	{
		AVI_SpewAvError( quiet, "avformat_find_stream_info", ret );
		return;
	}

	if( !( Avi->pkt = pav_packet_alloc( )))
	{
		AVI_SpewAvError( quiet, "av_packet_alloc", 0 );
		return;
	}

	if( !( Avi->vframe = pav_frame_alloc( )))
	{
		AVI_SpewAvError( quiet, "av_frame_alloc (video)", 0 );
		return;
	}

	if( !( Avi->vframe_copy = pav_frame_alloc( )))
	{
		AVI_SpewAvError( quiet, "av_frame_alloc (video)", 0 );
		return;
	}


	Avi->video_stream = AVI_OpenCodecContext( &Avi->video_ctx, Avi->fmt_ctx, AVMEDIA_TYPE_VIDEO, quiet );

	if( Avi->video_stream < 0 )
		return;

	Avi->xres     = Avi->video_ctx->width;
	Avi->yres     = Avi->video_ctx->height;
	Avi->pix_fmt  = Avi->video_ctx->pix_fmt;
	Avi->duration = Avi->fmt_ctx->duration / (double)AV_TIME_BASE;
	Avi->entnum   = S_RAW_SOUND_SOUNDTRACK;
	Avi->attn     = ATTN_NONE;
	Avi->volume   = 255;

	if( !( Avi->sws_ctx = psws_getContext( Avi->xres, Avi->yres, Avi->pix_fmt,
		Avi->xres, Avi->yres, AV_PIX_FMT_BGR0, SWS_POINT, NULL, NULL, NULL )))
	{
		AVI_SpewAvError( quiet, "sws_getContext", 0 );
		return;
	}

	// only for the light of screens, a movie plays without it too
	Avi->color_ctx = psws_getContext( Avi->xres, Avi->yres, Avi->pix_fmt, 1, 1, AV_PIX_FMT_BGR0, SWS_AREA, NULL, NULL, NULL );

	byte *dst[4];
	int dst_linesize[4];
	if(( ret = pav_image_alloc( dst, dst_linesize, Avi->xres, Avi->yres, AV_PIX_FMT_BGR0, 1 )) < 0 )
	{
		AVI_SpewAvError( quiet, "av_image_alloc", ret );
		return;
	}

	Avi->dst = dst[0];
	Avi->dst_linesize = dst_linesize[0];

	// a movie without sound plays silently
	Avi->audio_stream = -1;
	if( load_audio )
		Avi->audio_stream = AVI_OpenCodecContext( &Avi->audio_ctx, Avi->fmt_ctx, AVMEDIA_TYPE_AUDIO, true );

	if( Avi->audio_stream >= 0 )
	{
		if( !( Avi->aframe = pav_frame_alloc( )))
		{
			AVI_SpewAvError( quiet, "av_frame_alloc (audio)", 0 );
			return;
		}

		const AVChannelLayout mono = AV_CHANNEL_LAYOUT_MONO;
		const AVChannelLayout stereo = AV_CHANNEL_LAYOUT_STEREO;
		const AVChannelLayout *out_layout = Avi->audio_ctx->ch_layout.nb_channels == 1 ? &mono : &stereo;

		if( Avi->audio_ctx->ch_layout.nb_channels < 1 )
		{
			AVI_SpewError( quiet, "Invalid audio channels count\n" );
			return;
		}

		Avi->in_channels = Avi->audio_ctx->ch_layout.nb_channels;
		Avi->in_fmt = Avi->audio_ctx->sample_fmt;
		Avi->channels = out_layout->nb_channels;
		if( Avi->audio_ctx->sample_fmt == AV_SAMPLE_FMT_U8 || Avi->audio_ctx->sample_fmt == AV_SAMPLE_FMT_U8P )
			Avi->s_fmt = AV_SAMPLE_FMT_U8;
		else Avi->s_fmt = AV_SAMPLE_FMT_S16;
		Avi->rate = Avi->audio_ctx->sample_rate;

		if(( ret = pswr_alloc_set_opts2( &Avi->swr_ctx, out_layout, Avi->s_fmt, Avi->rate,
			&Avi->audio_ctx->ch_layout, Avi->audio_ctx->sample_fmt, Avi->audio_ctx->sample_rate, 0, 0 )) < 0 )
		{
			AVI_SpewAvError( quiet, "swr_alloc_set_opts2", ret );
			return;
		}

		if(( ret = pswr_init( Avi->swr_ctx )) < 0 )
		{
			AVI_SpewAvError( quiet, "swr_init", ret );
			return;
		}
	}

	Avi->active = true;
}

void AVI_CloseVideo( movie_state_t *Avi )
{
	if( Avi->active )
	{
		if( Avi->cached_audio )
			Mem_Free( Avi->cached_audio );

		pswr_free( &Avi->swr_ctx );
		pavcodec_free_context( &Avi->audio_ctx );
		pav_frame_free( &Avi->aframe );

#if AVI_THREADS
		AVI_StopConverter( Avi ); // before anything it works with goes
#endif
		pav_free( Avi->dst );
		psws_freeContext( Avi->sws_ctx );
		psws_freeContext( Avi->color_ctx );
		pavcodec_free_context( &Avi->video_ctx );
		pav_frame_free( &Avi->vframe );
		pav_frame_free( &Avi->vframe_copy );

		pav_packet_free( &Avi->pkt );

		pavformat_close_input( &Avi->fmt_ctx );
	}

	memset( Avi, 0, sizeof( *Avi ));
}

#if XASH_FFMPEG_DLOPEN
#define F( x ) #x, (void **)&p##x
static const dllfunc_t libavutil_funcs[] =
{
	{ F( avutil_version ) },
	{ F( av_frame_alloc ) },
	{ F( av_frame_free ) },
	{ F( av_frame_ref ) },
	{ F( av_frame_unref ) },
	{ F( av_strerror ) },
	{ F( av_free ) },
	{ F( av_get_bytes_per_sample ) },
	{ F( av_get_media_type_string ) },
	{ F( av_image_alloc ) },
};

static const dllfunc_t libavformat_funcs[] =
{
	{ F( avformat_version ) },
	{ F( av_find_best_stream ) },
	{ F( av_read_frame ) },
	{ F( av_seek_frame ) },
	{ F( avformat_close_input ) },
	{ F( avformat_find_stream_info ) },
	{ F( avformat_open_input ) },
};

static const dllfunc_t libavcodec_funcs[] =
{
	{ F( avcodec_version ) },
	{ F( av_packet_alloc ) },
	{ F( av_packet_free ) },
	{ F( av_packet_unref ) },
	{ F( avcodec_alloc_context3 ) },
	{ F( avcodec_find_decoder ) },
	{ F( avcodec_flush_buffers ) },
	{ F( avcodec_free_context ) },
	{ F( avcodec_open2 ) },
	{ F( avcodec_parameters_to_context ) },
	{ F( avcodec_receive_frame ) },
	{ F( avcodec_send_packet ) },
};

static const dllfunc_t libswresample_funcs[] =
{
	{ F( swresample_version ) },
	{ F( swr_alloc_set_opts2 ) },
	{ F( swr_convert ) },
	{ F( swr_free ) },
	{ F( swr_init ) },
};

static const dllfunc_t libswscale_funcs[] =
{
	{ F( swscale_version ) },
	{ F( sws_freeContext ) },
	{ F( sws_getContext ) },
	{ F( sws_scale ) },
};
#undef F

#define SS( x ) #x
#define S( x ) SS( x )

static dll_info_t libavutil_info =
{
#if XASH_WIN32
	.name = "avutil-" S( SUPPORTED_AVU_VERSION_MAJOR ) ".dll",
#else
	.name = "libavutil.so." S( SUPPORTED_AVU_VERSION_MAJOR ),
#endif
	.fcts = libavutil_funcs,
	.num_fcts = ARRAYSIZE( libavutil_funcs ),
};

static dll_info_t libavformat_info =
{
#if XASH_WIN32
	.name = "avformat-" S( SUPPORTED_AVF_VERSION_MAJOR ) ".dll",
#else
	.name = "libavformat.so." S( SUPPORTED_AVF_VERSION_MAJOR ),
#endif
	.fcts = libavformat_funcs,
	.num_fcts = ARRAYSIZE( libavformat_funcs ),
};

static dll_info_t libavcodec_info =
{
#if XASH_WIN32
	.name = "avcodec-" S( SUPPORTED_AVC_VERSION_MAJOR ) ".dll",
#else
	.name = "libavcodec.so." S( SUPPORTED_AVC_VERSION_MAJOR ),
#endif
	.fcts = libavcodec_funcs,
	.num_fcts = ARRAYSIZE( libavcodec_funcs ),
};

static dll_info_t libswresample_info =
{
#if XASH_WIN32
	.name = "swresample-" S( SUPPORTED_SWR_VERSION_MAJOR ) ".dll",
#else
	.name = "libswresample.so." S( SUPPORTED_SWR_VERSION_MAJOR ),
#endif
	.fcts = libswresample_funcs,
	.num_fcts = ARRAYSIZE( libswresample_funcs ),
};

static dll_info_t libswscale_info =
{
#if XASH_WIN32
	.name = "swscale-" S( SUPPORTED_SWS_VERSION_MAJOR ) ".dll",
#else
	.name = "libswscale.so." S( SUPPORTED_SWS_VERSION_MAJOR ),
#endif
	.fcts = libswscale_funcs,
	.num_fcts = ARRAYSIZE( libswscale_funcs ),
};

static qboolean AVI_LoadFFmpeg( void )
{
	// keep in dependency order, bundled libraries can't find each other on their own
	if( !Sys_LoadLibrary( &libavutil_info ))
		return false;

	if( !Sys_LoadLibrary( &libswresample_info ))
		return false;

	if( !Sys_LoadLibrary( &libavcodec_info ))
		return false;

	if( !Sys_LoadLibrary( &libavformat_info ))
		return false;

	if( !Sys_LoadLibrary( &libswscale_info ))
		return false;

	return true;
}

static void AVI_UnloadFFmpeg( void )
{
	Sys_FreeLibrary( &libavutil_info );
	Sys_FreeLibrary( &libavformat_info );
	Sys_FreeLibrary( &libavcodec_info );
	Sys_FreeLibrary( &libswresample_info );
	Sys_FreeLibrary( &libswscale_info );
}

#else
static qboolean AVI_LoadFFmpeg( void )
{
	return true;
}

static void AVI_UnloadFFmpeg( void )
{

}
#endif

static qboolean AVI_ValidateFFmpegVersion( void )
{
	uint ver;

	// print version we're compiled with and which version we're running with
	ver = pavutil_version();
	Con_Reportf( "AVI: %s (runtime %d.%d.%d)\n", LIBAVUTIL_IDENT, AV_VERSION_MAJOR( ver ), AV_VERSION_MINOR( ver ), AV_VERSION_MICRO( ver ));

	if( AV_VERSION_MAJOR( ver ) != SUPPORTED_AVU_VERSION_MAJOR )
	{
		Con_Printf( S_ERROR "AVI: Unsupported libavutil version.\n" );
		return false;
	}

	ver = pavformat_version();
	Con_Reportf( "AVI: %s (runtime %d.%d.%d)\n", LIBAVFORMAT_IDENT, AV_VERSION_MAJOR( ver ), AV_VERSION_MINOR( ver ), AV_VERSION_MICRO( ver ));

	if( AV_VERSION_MAJOR( ver ) != SUPPORTED_AVF_VERSION_MAJOR )
	{
		Con_Printf( S_ERROR "AVI: Unsupported libavformat version.\n" );
		return false;
	}

	ver = pavcodec_version();
	Con_Reportf( "AVI: %s (runtime %d.%d.%d)\n", LIBAVCODEC_IDENT, AV_VERSION_MAJOR( ver ), AV_VERSION_MINOR( ver ), AV_VERSION_MICRO( ver ));

	if( AV_VERSION_MAJOR( ver ) != SUPPORTED_AVC_VERSION_MAJOR )
	{
		Con_Printf( S_ERROR "AVI: Unsupported libavcodec version.\n" );
		return false;
	}

	ver = pswscale_version();
	Con_Reportf( "AVI: %s (runtime %d.%d.%d)\n", LIBSWSCALE_IDENT, AV_VERSION_MAJOR( ver ), AV_VERSION_MINOR( ver ), AV_VERSION_MICRO( ver ));

	if( AV_VERSION_MAJOR( ver ) != SUPPORTED_SWS_VERSION_MAJOR )
	{
		Con_Printf( S_ERROR "AVI: Unsupported libswscale version.\n" );
		return false;
	}

	ver = pswresample_version();
	Con_Reportf( "AVI: %s (runtime %d.%d.%d)\n", LIBSWRESAMPLE_IDENT, AV_VERSION_MAJOR( ver ), AV_VERSION_MINOR( ver ), AV_VERSION_MICRO( ver ));

	if( AV_VERSION_MAJOR( ver ) != SUPPORTED_SWR_VERSION_MAJOR )
	{
		Con_Printf( S_ERROR "AVI: Unsupported libswresample version.\n" );
		return false;
	}

	return true;
}
#else
struct movie_state_s
{
	qboolean active;
};

int AVI_GetVideoFrameNumber( movie_state_t *Avi, float time )
{
	return 0;
}

byte *AVI_GetVideoFrame( movie_state_t *Avi, int frame )
{
	return NULL;
}

qboolean AVI_GetVideoInfo( movie_state_t *Avi, int *xres, int *yres, float *duration )
{
	return false;
}

qboolean AVI_HaveAudioTrack( const movie_state_t *Avi )
{
	return false;
}

void AVI_OpenVideo( movie_state_t *Avi, const char *filename, qboolean load_audio, int quiet )
{
	;
}

void AVI_CloseVideo( movie_state_t *Avi )
{
	;
}

qboolean AVI_Think( movie_state_t *Avi )
{
	return false;
}

qboolean AVI_SetParm( movie_state_t *Avi, enum movie_parms_e parm, ... )
{
	return false;
}

static qboolean AVI_ValidateFFmpegVersion( void )
{
	return false;
}

static qboolean AVI_LoadFFmpeg( void )
{
	return false;
}

static void AVI_UnloadFFmpeg( void )
{

}
#endif // XASH_AVI == AVI_NULL

static movie_state_t avi[2];
movie_state_t *AVI_GetState( int num )
{
	return &avi[num];
}

qboolean AVI_IsActive( movie_state_t *Avi )
{
	return Avi ? Avi->active : false;
}

qboolean AVI_Initailize( void )
{
	if( XASH_AVI == AVI_NULL )
	{
		Con_Printf( "AVI: Not supported\n" );
		return false;
	}

	if( Sys_CheckParm( "-noavi" ))
	{
		Con_Printf( "AVI: Disabled\n" );
		return false;
	}

	if( !AVI_LoadFFmpeg( ))
		return false;

	if( !AVI_ValidateFFmpegVersion( ))
		return false;

	avi_initialized = true;
	avi_mempool = Mem_AllocPool( "AVI Zone" );

	return false;
}

void AVI_Shutdown( void )
{
	Mem_FreePool( &avi_mempool );
	avi_initialized = false;

	AVI_UnloadFFmpeg();
}

movie_state_t *AVI_LoadVideo( const char *filename, qboolean load_audio )
{
	movie_state_t	*Avi;
	string		path;
	const char	*fullpath;

	// fast reject
	if( !avi_initialized )
		return NULL;

	// open cinematic
	Q_snprintf( path, sizeof( path ), "media/%s", filename );
	COM_DefaultExtension( path, ".avi", sizeof( path ));
	fullpath = FS_GetDiskPath( path, false );

	if( FS_FileExists( path, false ) && !fullpath )
	{
		Con_Printf( "Couldn't load %s from packfile. Please extract it\n", path );
		return NULL;
	}

	Avi = Mem_Calloc( avi_mempool, sizeof( movie_state_t ));
	AVI_OpenVideo( Avi, fullpath, load_audio, false );

	if( !AVI_IsActive( Avi ))
	{
		AVI_FreeVideo( Avi ); // something bad happens
		return NULL;
	}

	// all done
	return Avi;
}

void AVI_FreeVideo( movie_state_t *Avi )
{
	if( !Avi )
		return;

	AVI_CloseVideo( Avi );

	if( Mem_IsAllocatedExt( avi_mempool, Avi ))
		Mem_Free( Avi );
}
