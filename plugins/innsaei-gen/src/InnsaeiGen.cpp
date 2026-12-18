#include "InnsaeiGen.h"
#include "Platform.h"
#include "Util.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>

using namespace ig;

static CFFGLPluginInfo PluginInfo(
	PluginFactory< InnsaeiGen >,
	"IGEN",
	"Innsaei Gen",
	2, 1,// FFGL API
	1, 0,// plugin version
	FF_SOURCE,
	"Type a prompt, generate on Higgsfield with your own API key, play it here as a keyed seamless loop.",
	"INNSAEI STUDIOS" );

static const char* kAspects[]     = { "16:9", "9:16", "1:1", "4:3", "3:4", "21:9" };
static const char* kResolutions[] = { "480p", "720p", "1080p", "2k", "4k" };
static const char* kResLabels[]   = { "480p", "720p", "1080p", "2K", "4K" };
static const char* kFits[]        = { "Fit", "Fill", "Stretch" };

static const char vertexShader[] = R"(#version 410 core
layout( location = 0 ) in vec4 vPosition;
layout( location = 1 ) in vec2 vUV;
out vec2 uv;
void main()
{
	gl_Position = vPosition;
	uv = vUV;
}
)";

// The cache is stored top row first, GL samples bottom row first: flip v.
// Output is premultiplied alpha. Outside the clip (fit letterbox) is transparent.
static const char fragmentShader[] = R"(#version 410 core
uniform sampler2D clip;
uniform vec2 scale;      // clip size relative to the output, per axis
uniform float hasClip;
uniform float key;       // 1 = luma key black
uniform float threshold;
uniform float softness;
uniform float progress;  // <0 hides the progress bar
in vec2 uv;
out vec4 fragColor;
void main()
{
	vec4 o = vec4( 0.0 );
	vec2 p = ( uv - 0.5 ) / scale + 0.5;
	if( hasClip > 0.5 && p.x >= 0.0 && p.x <= 1.0 && p.y >= 0.0 && p.y <= 1.0 )
	{
		vec3 c = texture( clip, vec2( p.x, 1.0 - p.y ) ).rgb;
		float a = 1.0;
		if( key > 0.5 )
		{
			float l = dot( c, vec3( 0.2126, 0.7152, 0.0722 ) );
			a = smoothstep( threshold, threshold + max( softness, 0.0001 ), l );
		}
		o = vec4( c * a, a );
	}
	if( progress >= 0.0 && uv.y < 0.008 )
		o = uv.x < progress ? vec4( 0.9, 0.9, 0.9, 0.9 ) : mix( o, vec4( 0.0, 0.0, 0.0, 0.6 ), 0.6 );
	fragColor = o;
}
)";

static double Now()
{
	using namespace std::chrono;
	return duration< double >( steady_clock::now().time_since_epoch() ).count();
}

static std::string Money( double usd )
{
	char b[ 32 ];
	snprintf( b, sizeof b, usd < 1 ? "$%.3f" : "$%.2f", usd );
	return b;
}

InnsaeiGen::InnsaeiGen()
{
	SetMinInputs( 0 );
	SetMaxInputs( 0 );
	SetTimeSupported( true );

	config = LoadConfig();
	key    = plat::Unprotect( config.sealedKey );

	const auto& models = Models();
	SetParamInfo( P_PROMPT, "Prompt", FF_TYPE_TEXT, "" );
	SetOptionParamInfo( P_MODEL, "Model", (unsigned)models.size(), 0.0f );
	for( unsigned i = 0; i < models.size(); i++ ) SetParamElementInfo( P_MODEL, i, models[ i ].name.c_str(), (float)i );
	SetOptionParamInfo( P_ASPECT, "Aspect", 6, 0.0f );
	for( unsigned i = 0; i < 6; i++ ) SetParamElementInfo( P_ASPECT, i, kAspects[ i ], (float)i );
	SetParamInfo( P_DURATION, "Seconds", FF_TYPE_INTEGER, 5.0f );
	SetParamRange( P_DURATION, 2, 15 );
	SetOptionParamInfo( P_RESOLUTION, "Quality", 5, 2.0f );
	for( unsigned i = 0; i < 5; i++ ) SetParamElementInfo( P_RESOLUTION, i, kResLabels[ i ], (float)i );
	SetParamInfo( P_BLACK_BG, "Black background", FF_TYPE_BOOLEAN, true );
	SetParamInfo( P_PRICE, "Check price", FF_TYPE_EVENT, false );
	SetParamInfo( P_GENERATE, "Generate", FF_TYPE_EVENT, false );
	SetParamInfo( P_CANCEL, "Cancel", FF_TYPE_EVENT, false );
	SetParamInfo( P_STATUS, "Status", FF_TYPE_TEXT, "" );
	for( unsigned p = P_PROMPT; p <= P_STATUS; p++ ) SetParamGroup( p, "Generate" );

	SetParamInfo( P_SPEED, "Speed", FF_TYPE_STANDARD, 1.0f );
	SetParamRange( P_SPEED, 0, 2 );
	SetParamInfo( P_REVERSE, "Reverse", FF_TYPE_BOOLEAN, false );
	SetParamInfo( P_RESTART, "Restart", FF_TYPE_EVENT, false );
	SetParamInfo( P_KEY, "Key out black", FF_TYPE_BOOLEAN, true );
	SetParamInfo( P_KEY_THRESHOLD, "Key threshold", FF_TYPE_STANDARD, 0.06f );
	SetParamRange( P_KEY_THRESHOLD, 0, 0.5f );
	SetParamInfo( P_KEY_SOFTNESS, "Key softness", FF_TYPE_STANDARD, 0.08f );
	SetParamRange( P_KEY_SOFTNESS, 0, 0.5f );
	SetOptionParamInfo( P_FIT, "Fit", 3, 0.0f );
	for( unsigned i = 0; i < 3; i++ ) SetParamElementInfo( P_FIT, i, kFits[ i ], (float)i );
	for( unsigned p = P_SPEED; p <= P_FIT; p++ ) SetParamGroup( p, "Playback" );

	SetParamInfo( P_WIDTH, "Width", FF_TYPE_INTEGER, 1920.0f );
	SetParamRange( P_WIDTH, 64, 7680 );
	SetParamInfo( P_HEIGHT, "Height", FF_TYPE_INTEGER, 1080.0f );
	SetParamRange( P_HEIGHT, 64, 4320 );
	SetParamInfo( P_FADE, "Loop fade (s)", FF_TYPE_STANDARD, 0.5f );
	SetParamRange( P_FADE, 0, 2 );
	for( unsigned p = P_WIDTH; p <= P_FADE; p++ ) SetParamGroup( p, "Render" );

	SetFileParamInfo( P_CLIP, "Clip", { "ihap" }, "" );
	SetParamInfo( P_OPEN_FOLDER, "Open clips folder", FF_TYPE_EVENT, false );
	SetParamGroup( P_CLIP, "Clip" );
	SetParamGroup( P_OPEN_FOLDER, "Clip" );

	SetParamInfo( P_API_KEY, "API key", FF_TYPE_TEXT, "" );// the name is how the composition stores it: keep it fixed
	if( !key.empty() ) SetParamDisplayName( P_API_KEY, "API key OK " + KeyHint( key ), false );
	saveFolderField = SaveFolder( config );
	SetParamInfo( P_SAVE_FOLDER, "Save folder", FF_TYPE_TEXT, saveFolderField.c_str() );
	SetParamGroup( P_API_KEY, "Account" );
	SetParamGroup( P_SAVE_FOLDER, "Account" );

	status = key.empty() ? "Paste your Higgsfield API key (KEY_ID:KEY_SECRET) under Account"
	                     : "Type a prompt, then press Generate";
}

InnsaeiGen::~InnsaeiGen()
{
	job.Cancel();// the Job destructor joins the thread
}

FFResult InnsaeiGen::InitGL( const FFGLViewportStruct* vp )
{
	if( !shader.Compile( vertexShader, fragmentShader ) || !quad.Initialise() )
	{
		DeInitGL();
		return FF_FAIL;
	}
	uploadedFrame = -1;
	if( !clipPath.empty() ) pendingClip = clipPath;// reload textures after a context change
	return CFFGLPlugin::InitGL( vp );
}

FFResult InnsaeiGen::DeInitGL()
{
	shader.FreeGLResources();
	quad.Release();
	if( texture ) glDeleteTextures( 1, &texture );
	texture   = 0;
	texFormat = Dxt::None;
	return FF_SUCCESS;
}

// ------------------------------------------------------------------ parameters

FFResult InnsaeiGen::SetFloatParameter( unsigned int i, float v )
{
	if( i >= P_COUNT ) return FF_FAIL;
	bool edge = v > 0.5f && pressed[ i ] <= 0.5f;
	pressed[ i ] = v;
	switch( i )
	{
	case P_MODEL: model = v; break;
	case P_ASPECT: aspect = v; break;
	case P_DURATION: duration = v; break;
	case P_RESOLUTION: resolution = v; break;
	case P_BLACK_BG: blackBg = v > 0.5f; break;
	case P_PRICE: if( edge ) OnPrice(); break;
	case P_GENERATE: if( edge ) OnGenerate(); break;
	case P_CANCEL:
		if( edge && job.Running() ) { job.Cancel(); SetStatus( "Cancelling..." ); }
		break;
	case P_SPEED: speed = v; break;
	case P_REVERSE: reverse = v > 0.5f; break;
	case P_RESTART: if( edge ) playhead = 0; break;
	case P_KEY: lumaKey = v > 0.5f; break;
	case P_KEY_THRESHOLD: keyThreshold = v; break;
	case P_KEY_SOFTNESS: keySoftness = v; break;
	case P_FIT: fit = v; break;
	case P_WIDTH: width = v; break;
	case P_HEIGHT: height = v; break;
	case P_FADE: fade = v; break;
	case P_OPEN_FOLDER:
		if( edge ) { MakeDirs( SaveFolder( config ) ); plat::OpenFolder( SaveFolder( config ) ); }
		break;
	default: return FF_FAIL;
	}
	return FF_SUCCESS;
}

float InnsaeiGen::GetFloatParameter( unsigned int i )
{
	switch( i )
	{
	case P_MODEL: return model;
	case P_ASPECT: return aspect;
	case P_DURATION: return duration;
	case P_RESOLUTION: return resolution;
	case P_BLACK_BG: return blackBg ? 1.f : 0.f;
	case P_SPEED: return speed;
	case P_REVERSE: return reverse ? 1.f : 0.f;
	case P_KEY: return lumaKey ? 1.f : 0.f;
	case P_KEY_THRESHOLD: return keyThreshold;
	case P_KEY_SOFTNESS: return keySoftness;
	case P_FIT: return fit;
	case P_WIDTH: return width;
	case P_HEIGHT: return height;
	case P_FADE: return fade;
	default: return i < P_COUNT ? pressed[ i ] : 0.f;
	}
}

FFResult InnsaeiGen::SetTextParameter( unsigned int i, const char* value )
{
	std::string v = value ? value : "";
	switch( i )
	{
	case P_PROMPT: prompt = v; return FF_SUCCESS;
	case P_STATUS: pendingStatusEvent = true; return FF_SUCCESS;// read-only: put our text back
	case P_CLIP:
		pendingClip = v.empty() ? std::string( "\x01" ) : v;// \x01 = unload
		return FF_SUCCESS;
	case P_API_KEY:
	{
		// The key never stays in the parameter, so it is never written into the .avc composition.
		if( v.empty() ) return FF_SUCCESS;
		pendingKeyEvent = true;
		std::string k = NormalizeKey( v );
		if( k.empty() ) { SetStatus( "That isn't a Higgsfield key - paste KEY_ID:KEY_SECRET from console.higgsfield.ai" ); return FF_SUCCESS; }
		std::string sealed = plat::Protect( k );
		if( sealed.empty() ) { SetStatus( "Could not encrypt the key on this PC" ); return FF_SUCCESS; }
		config = LoadConfig();
		config.sealedKey = sealed;
		key = k;
		SetStatus( SaveConfig( config ) ? "API key saved (encrypted for this Windows user). Type a prompt, then Generate"
		                                : "Key works for now, but could not save " + ConfigPath() );
		return FF_SUCCESS;
	}
	case P_SAVE_FOLDER:
	{
		if( v.empty() || v == saveFolderField ) return FF_SUCCESS;
		config = LoadConfig();
		config.saveFolder = ( v == "default" ) ? "" : v;
		saveFolderField = SaveFolder( config );
		pendingFolderEvent = true;
		if( !MakeDirs( saveFolderField ) ) SetStatus( "Cannot create " + saveFolderField );
		else SetStatus( SaveConfig( config ) ? "Clips will be saved in " + saveFolderField : "Could not save settings" );
		return FF_SUCCESS;
	}
	default: return FF_FAIL;
	}
}

char* InnsaeiGen::GetTextParameter( unsigned int i )
{
	static std::string empty;
	switch( i )
	{
	case P_PROMPT: return const_cast< char* >( prompt.c_str() );
	case P_STATUS: return const_cast< char* >( status.c_str() );
	case P_CLIP: return const_cast< char* >( clipPath.c_str() );
	case P_API_KEY: return const_cast< char* >( empty.c_str() );
	case P_SAVE_FOLDER: return const_cast< char* >( saveFolderField.c_str() );
	default: return CFFGLPlugin::GetTextParameter( i );
	}
}

char* InnsaeiGen::GetParameterDisplay( unsigned int i )
{
	static char buf[ 64 ];
	auto opt = [ & ]( const char* const* names, int n, float v ) {
		int k = std::max( 0, std::min( n - 1, (int)std::lround( v ) ) );
		snprintf( buf, sizeof buf, "%s", names[ k ] );
		return buf;
	};
	switch( i )
	{
	case P_MODEL:
	{
		const auto& m = Models();
		int k = std::max( 0, std::min( (int)m.size() - 1, (int)std::lround( model ) ) );
		snprintf( buf, sizeof buf, "%s", m[ k ].name.c_str() );
		return buf;
	}
	case P_ASPECT: return opt( kAspects, 6, aspect );
	case P_RESOLUTION: return opt( kResLabels, 5, resolution );
	case P_FIT: return opt( kFits, 3, fit );
	case P_DURATION: snprintf( buf, sizeof buf, "%d s", (int)std::lround( duration ) ); return buf;
	case P_SPEED: snprintf( buf, sizeof buf, "%.2fx", speed ); return buf;
	case P_FADE: snprintf( buf, sizeof buf, "%.2f s", fade ); return buf;
	case P_WIDTH: case P_HEIGHT:
		snprintf( buf, sizeof buf, "%d", RoundTo4( (int)std::lround( i == P_WIDTH ? width : height ) ) );
		return buf;
	default: return CFFGLPlugin::GetParameterDisplay( i );
	}
}

FFResult InnsaeiGen::SetTime( double t )
{
	if( lastHostTime >= 0 )
	{
		double dt = std::max( 0.0, std::min( 0.25, t - lastHostTime ) );// no jumps after a pause or seek
		playhead += ( reverse ? -dt : dt ) * speed;
	}
	lastHostTime = t;
	hostTimeThisFrame = true;
	return CFFGLPlugin::SetTime( t );
}

// ------------------------------------------------------------------ generation

std::string InnsaeiGen::SettingsFingerprint()
{
	return prompt + "|" + std::to_string( std::lround( model ) ) + "|" + std::to_string( std::lround( aspect ) ) + "|" +
	       std::to_string( std::lround( duration ) ) + "|" + std::to_string( std::lround( resolution ) ) + "|" + ( blackBg ? "1" : "0" );
}

JobInput InnsaeiGen::MakeJobInput( JobKind kind )
{
	config = LoadConfig();// pick up edits to InnsaeiGen.json without restarting Resolume
	const auto& models = Models();
	JobInput in;
	in.kind    = kind;
	in.apiBase = config.apiBase;
	in.key     = key;
	in.model   = models[ std::max( 0, std::min( (int)models.size() - 1, (int)std::lround( model ) ) ) ];
	in.request.prompt          = prompt;
	in.request.aspect          = kAspects[ std::max( 0, std::min( 5, (int)std::lround( aspect ) ) ) ];
	in.request.duration        = (int)std::lround( duration );
	in.request.resolution      = kResolutions[ std::max( 0, std::min( 4, (int)std::lround( resolution ) ) ) ];
	in.request.blackBackground = blackBg;
	in.conform.ffmpeg       = ResolveTool( config.ffmpeg, "ffmpeg" );
	in.conform.ffprobe      = ResolveTool( config.ffprobe, "ffprobe" );
	in.conform.width        = RoundTo4( (int)std::lround( width ) );
	in.conform.height       = RoundTo4( (int)std::lround( height ) );
	in.conform.fps          = std::max( 1, config.fps );
	in.conform.fade         = fade;
	in.conform.stillSeconds = config.stillSeconds;
	in.conform.fit          = (Fit)std::max( 0, std::min( 2, (int)std::lround( fit ) ) );
	in.conform.keyThreshold = keyThreshold;
	in.conform.keySoftness  = keySoftness;
	in.saveFolder = SaveFolder( config );
	in.maxUsd     = config.maxUsdPerClip;
	return in;
}

void InnsaeiGen::OnPrice()
{
	if( job.Running() ) { SetStatus( "Busy - press Cancel first" ); return; }
	if( key.empty() ) { SetStatus( "Paste your Higgsfield API key under Account first" ); return; }
	jobKind = JobKind::Estimate;
	jobSeen = false;
	job.Start( MakeJobInput( JobKind::Estimate ) );
	SetStatus( "Checking price..." );
}

void InnsaeiGen::OnGenerate()
{
	if( job.Running() ) { SetStatus( "Already working - press Cancel to stop it" ); return; }
	if( key.empty() ) { SetStatus( "Paste your Higgsfield API key under Account first" ); return; }
	if( prompt.find_first_not_of( " \t\r\n" ) == std::string::npos ) { SetStatus( "Type a prompt first" ); return; }
	config = LoadConfig();
	bool confirmed = !config.confirmCost || ( confirmFingerprint == SettingsFingerprint() && Now() < confirmUntil );
	if( !confirmed ) { OnPrice(); return; }// the finished price check asks for a second press
	confirmFingerprint.clear();
	jobKind = JobKind::Generate;
	jobSeen = false;
	job.Start( MakeJobInput( JobKind::Generate ) );
	SetStatus( "Starting..." );
	SetParamDisplayName( P_GENERATE, "Generating...", true );
}

void InnsaeiGen::PollJob()
{
	JobState st = job.State();
	if( st.running )
	{
		if( st.phase != status ) SetStatus( st.phase );
		return;
	}
	if( jobSeen || !st.finished ) return;
	jobSeen = true;
	if( jobKind == JobKind::Estimate )
	{
		if( st.ok )
		{
			confirmFingerprint = SettingsFingerprint();
			confirmUsd         = st.usd;
			confirmUntil       = Now() + 60;
			bool over = st.usd > config.maxUsdPerClip;
			SetStatus( over ? "Costs " + Money( st.usd ) + " - over your " + Money( config.maxUsdPerClip ) + " cap"
			                : "Costs " + Money( st.usd ) + " - press Generate to spend it (60 s)" );
			SetParamDisplayName( P_GENERATE, over ? "Generate" : "Generate " + Money( st.usd ) + "?", true );
		}
		else
			SetStatus( st.phase );
		return;
	}
	SetParamDisplayName( P_GENERATE, "Generate", true );
	if( !st.ok ) { SetStatus( st.phase ); return; }
	LoadClip( st.cachePath, true );
	SetStatus( "Ready - saved " + st.savedPath );
}

void InnsaeiGen::SetStatus( const std::string& s )
{
	status = s;
	pendingStatusEvent = true;
}

void InnsaeiGen::ApplyPendingUi()
{
	if( pendingStatusEvent ) { RaiseParamEvent( P_STATUS, FF_EVENT_FLAG_VALUE ); pendingStatusEvent = false; }
	if( pendingClipEvent ) { RaiseParamEvent( P_CLIP, FF_EVENT_FLAG_VALUE ); pendingClipEvent = false; }
	if( pendingFolderEvent ) { RaiseParamEvent( P_SAVE_FOLDER, FF_EVENT_FLAG_VALUE ); pendingFolderEvent = false; }
	if( pendingKeyEvent )
	{
		SetParamDisplayName( P_API_KEY, key.empty() ? "API key" : "API key OK " + KeyHint( key ), true );
		RaiseParamEvent( P_API_KEY, FF_EVENT_FLAG_VALUE );
		pendingKeyEvent = false;
	}
}

// ------------------------------------------------------------------ playback

void InnsaeiGen::LoadClip( const std::string& path, bool announce )
{
	std::string err;
	if( path == "\x01" || path.empty() )
	{
		cache.Close();
		clipPath.clear();
		uploadedFrame = -1;
		return;
	}
	if( announce || clipPath != path ) { clipPath = path; pendingClipEvent = true; }// kept even if it fails, so the composition remembers it
	if( !cache.Open( path, err ) )
	{
		uploadedFrame = -1;
		SetStatus( "Can't play clip: " + err );
		return;
	}
	playhead      = 0;
	uploadedFrame = -1;
	if( !announce && status.rfind( "Can't play", 0 ) == 0 ) SetStatus( "Loaded " + Stem( path ) );
}

void InnsaeiGen::UploadFrame( int f )
{
	size_t size = 0;
	const uint8_t* data = cache.Frame( f, size );
	if( !data ) return;
	GLenum fmt = cache.format == Dxt::DXT5 ? GL_COMPRESSED_RGBA_S3TC_DXT5_EXT : GL_COMPRESSED_RGB_S3TC_DXT1_EXT;
	int w = cache.info.width, h = cache.info.height;
	ffglex::Scoped2DTextureBinding bind( texture );
	if( texW != w || texH != h || texFormat != cache.format )
	{
		glCompressedTexImage2D( GL_TEXTURE_2D, 0, fmt, w, h, 0, (GLsizei)size, data );
		texW = w; texH = h; texFormat = cache.format;
	}
	else
		glCompressedTexSubImage2D( GL_TEXTURE_2D, 0, 0, 0, w, h, fmt, (GLsizei)size, data );
	uploadedFrame = f;
}

FFResult InnsaeiGen::ProcessOpenGL( ProcessOpenGLStruct* )
{
	if( !pendingClip.empty() )
	{
		std::string p = pendingClip;
		pendingClip.clear();
		LoadClip( p, false );
	}
	PollJob();
	ApplyPendingUi();

	// Hosts that never send time still play: fall back to the wall clock.
	double now = Now();
	if( !hostTimeThisFrame && wallClock > 0 )
	{
		double dt = std::max( 0.0, std::min( 0.25, now - wallClock ) );
		playhead += ( reverse ? -dt : dt ) * speed;
	}
	wallClock         = now;
	hostTimeThisFrame = false;

	bool has = cache.IsOpen();
	if( has && !texture )
	{
		glGenTextures( 1, &texture );
		ffglex::Scoped2DTextureBinding bind( texture );
		glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR );
		glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR );
		glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE );
		glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE );
		texW = texH = 0;
		uploadedFrame = -1;
	}
	if( has )
	{
		int n = cache.FrameCount();
		double frames = playhead * cache.info.fps;
		int f = (int)std::floor( std::fmod( frames, (double)n ) );
		if( f < 0 ) f += n;
		if( f != uploadedFrame ) UploadFrame( f );
	}

	glClearColor( 0, 0, 0, 0 );
	glClear( GL_COLOR_BUFFER_BIT );

	float sx = 1, sy = 1;
	if( has && currentViewport.width > 0 && currentViewport.height > 0 )
	{
		double ca = (double)cache.info.width / cache.info.height;
		double va = (double)currentViewport.width / currentViewport.height;
		int mode  = (int)std::lround( fit );
		if( mode == 0 ) { if( ca > va ) sy = (float)( va / ca ); else sx = (float)( ca / va ); }
		else if( mode == 1 ) { if( ca > va ) sx = (float)( ca / va ); else sy = (float)( va / ca ); }
	}
	JobState st = job.State();
	float progress = st.running && jobKind == JobKind::Generate ? std::max( 0.02f, st.progress ) : -1.f;

	ffglex::ScopedShaderBinding shaderBinding( shader.GetGLID() );
	ffglex::ScopedSamplerActivation sampler( 0 );
	ffglex::Scoped2DTextureBinding texBinding( has ? texture : 0 );
	shader.Set( "clip", 0 );
	shader.Set( "scale", sx, sy );
	shader.Set( "hasClip", has && texture ? 1.f : 0.f );
	shader.Set( "key", lumaKey ? 1.f : 0.f );
	shader.Set( "threshold", keyThreshold );
	shader.Set( "softness", keySoftness );
	shader.Set( "progress", progress );
	quad.Draw();
	return FF_SUCCESS;
}
