// Linux tests for everything except the GL/Resolume layer.
#include "../src/Config.h"
#include "../src/Conform.h"
#include "../src/HapCache.h"
#include "../src/Job.h"
#include "../src/Models.h"
#include "../src/Platform.h"
#include "../src/Util.h"
#include "../third_party/json.hpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>

using json = nlohmann::json;
using namespace ig;

static int failures = 0, checks = 0;
#define CHECK( c ) do { checks++; if( !( c ) ) { failures++; printf( "FAIL %s:%d  %s\n", __FILE__, __LINE__, #c ); } } while( 0 )

static const Model& Find( const char* name )
{
	for( auto& m : Models() ) if( m.name == name ) return m;
	printf( "no model %s\n", name ); exit( 2 );
}

static void TestModels()
{
	CHECK( Models().size() == 9 );
	auto& kling = Find( "Kling 3.0 Turbo" );
	CHECK( NearestAspect( kling, "21:9" ) == "16:9" );
	CHECK( NearestAspect( kling, "4:3" ) == "1:1" || NearestAspect( kling, "4:3" ) == "16:9" );
	CHECK( NearestAspect( kling, "3:4" ) == "9:16" || NearestAspect( kling, "3:4" ) == "1:1" );
	CHECK( NearestDuration( kling, 30 ) == 15 );
	CHECK( NearestDuration( kling, 1 ) == 3 );
	CHECK( NearestResolution( kling, "4k" ) == "1080p" );
	CHECK( NearestResolution( kling, "480p" ) == "720p" );
	auto& ltx = Find( "LTX-2.5 Fast" );
	CHECK( NearestDuration( ltx, 5 ) == 6 );
	CHECK( NearestDuration( ltx, 9 ) == 8 || NearestDuration( ltx, 9 ) == 10 );
	CHECK( NearestDuration( ltx, 15 ) == 10 );

	GenRequest r; r.prompt = "neon jellyfish  "; r.aspect = "21:9"; r.duration = 7; r.resolution = "1080p";
	auto seed = json::parse( BuildBody( Find( "Seedance 2.0" ), r ) );
	CHECK( seed[ "aspect_ratio" ] == "21:9" );
	CHECK( seed[ "duration" ] == 7 );
	CHECK( seed[ "resolution" ] == "1080p" );
	CHECK( seed[ "generate_audio" ] == false );
	CHECK( seed[ "prompt" ].get< std::string >().find( "neon jellyfish. Isolated subject on a pure solid black background" ) == 0 );

	auto pro = json::parse( BuildBody( Find( "Kling 3.0 Pro" ), r ) );
	CHECK( pro[ "sound" ] == "off" );
	CHECK( !pro.contains( "resolution" ) );
	CHECK( !pro.contains( "generate_audio" ) );

	auto hailuo = json::parse( BuildBody( Find( "Hailuo 2.3" ), r ) );
	CHECK( !hailuo.contains( "aspect_ratio" ) && !hailuo.contains( "resolution" ) );
	CHECK( hailuo[ "duration" ] == 6 );
	CHECK( hailuo[ "prompt_optimizer" ] == false );

	auto wan = json::parse( BuildBody( Find( "Happy Wan" ), r ) );
	CHECK( wan[ "mode" ] == "t2v" );

	auto rec = json::parse( BuildBody( Find( "Recraft V4.1 (still)" ), r ) );
	CHECK( !rec.contains( "duration" ) );
	CHECK( rec[ "background_color" ][ "rgb" ] == json::array( { 0, 0, 0 } ) );
	CHECK( rec[ "aspect_ratio" ] == "16:9" );
	CHECK( rec[ "resolution" ] == "1k" );

	auto soul = json::parse( BuildBody( Find( "Soul V2 (still)" ), r ) );
	CHECK( soul[ "batch_size" ] == 1 );
	CHECK( soul[ "resolution" ] == "1080p" );

	r.blackBackground = false;
	auto plain = json::parse( BuildBody( Find( "Seedance 2.0" ), r ) );
	CHECK( plain[ "prompt" ] == "neon jellyfish" );
	auto rec2 = json::parse( BuildBody( Find( "Recraft V4.1 (still)" ), r ) );
	CHECK( !rec2.contains( "background_color" ) );
}

static void TestParsers()
{
	auto s = ParseSubmit( R"({"status":"queued","request_id":"abc","status_url":"u","cancel_url":"c"})" );
	CHECK( s.ok && s.requestId == "abc" && s.statusUrl == "u" && s.cancelUrl == "c" );
	CHECK( !ParseSubmit( "<html>" ).ok );
	auto v = ParseStatus( R"({"status":"completed","video":{"url":"https://x/v.mp4"}})" );
	CHECK( v.ok && v.Terminal() && v.url == "https://x/v.mp4" && !v.isImage );
	auto i = ParseStatus( R"({"status":"completed","images":[{"url":"https://x/i.png"}]})" );
	CHECK( i.url == "https://x/i.png" && i.isImage );
	auto q = ParseStatus( R"({"status":"in_progress"})" );
	CHECK( q.ok && !q.Terminal() );
	auto n = ParseStatus( R"({"status":"nsfw"})" );
	CHECK( n.Terminal() && !n.error.empty() );
	auto empty = ParseStatus( R"({"status":"completed"})" );
	CHECK( empty.status == "failed" );
	CHECK( ParseEstimate( R"({"usd":"0.094"})" ).ok && ParseEstimate( R"({"usd":"0.094"})" ).usd == 0.094 );
	CHECK( ParseEstimate( R"({"usd":1.5})" ).usd == 1.5 );
	CHECK( !ParseEstimate( R"({"usd":"n/a"})" ).ok );
	CHECK( ErrorFromResponse( 403, R"({"code":"api_key_expired"})" ).find( "expired" ) != std::string::npos );
	CHECK( ErrorFromResponse( 401, "" ).find( "rejected" ) != std::string::npos );
	CHECK( ErrorFromResponse( 422, R"({"detail":[{"msg":"bad duration"}]})" ).find( "bad duration" ) != std::string::npos );
	CHECK( Slug( "Neon Jellyfish, glowing!!" ) == "neon-jellyfish-glowing" );
	CHECK( Slug( "!!!" ) == "clip" );
}

static void TestUtil()
{
	for( std::string s : std::vector< std::string >{ "", "a", "ab", "abc", "hello world", std::string( "\0\xff\x10", 3 ) } )
		CHECK( Base64Decode( Base64Encode( s ) ) == s );
	CHECK( Base64Encode( "hello" ) == "aGVsbG8=" );
	CHECK( NormalizeKey( "  abcd1234:secretsecret \n" ) == "abcd1234:secretsecret" );
	CHECK( NormalizeKey( "Key abcd1234:secretsecret" ) == "abcd1234:secretsecret" );
	CHECK( NormalizeKey( "Keyring99:secretsecret" ) == "Keyring99:secretsecret" );
	CHECK( NormalizeKey( "nocolon" ).empty() );
	CHECK( NormalizeKey( "abcd1234:short" ).empty() );
	CHECK( KeyHint( "abcd1234:secretsecret" ) == "..cret" );
	CHECK( plat::Unprotect( plat::Protect( "k:v" ) ) == "k:v" );
	CHECK( RoundTo4( 1366 ) == 1368 && RoundTo4( 768 ) == 768 && RoundTo4( 1918 ) == 1920 && RoundTo4( 1 ) == 4 );
	CHECK( NewUuid().size() == 36 && NewUuid() != NewUuid() );
}

static void TestHapHeader()
{
	uint8_t h4[ 4 + 8 ] = { 8, 0, 0, 0xAB };
	size_t hl, pl; Dxt f;
	CHECK( ParseHapHeader( h4, sizeof h4, hl, pl, f ) && hl == 4 && pl == 8 && f == Dxt::DXT1 );
	uint8_t h8[ 8 + 16 ] = { 0, 0, 0, 0xAE, 16, 0, 0, 0 };
	CHECK( ParseHapHeader( h8, sizeof h8, hl, pl, f ) && hl == 8 && pl == 16 && f == Dxt::DXT5 );
	uint8_t snappy[ 12 ] = { 8, 0, 0, 0xBB };
	CHECK( !ParseHapHeader( snappy, sizeof snappy, hl, pl, f ) );
	uint8_t trunc[ 6 ] = { 8, 0, 0, 0xAB };
	CHECK( !ParseHapHeader( trunc, sizeof trunc, hl, pl, f ) );
}

static std::string Sh( const std::string& cmd )
{
	std::string out;
	plat::Run( { "sh", "-c", cmd }, out, nullptr );
	return out;
}

static void TestConformDirect( const std::string& dir )
{
	ConformSpec c;
	c.input = dir + "/media/clip.mp4"; c.width = 1366; c.height = 768; c.fps = 30; c.fade = 0.5;
	c.cachePath = dir + "/direct.ihap"; c.savedPath = dir + "/direct.mov";
	std::string err;
	CHECK( HasHapEncoder( c.ffmpeg, err ) );
	bool ok = RunConform( c, nullptr, err );
	if( !ok ) printf( "conform: %s\n", err.c_str() );
	CHECK( ok );
	ClipInfo ci; ci.width = RoundTo4( c.width ); ci.height = RoundTo4( c.height ); ci.fps = 30;
	WriteClipInfo( c.cachePath, ci );
	HapCache cache;
	CHECK( cache.Open( c.cachePath, err ) );
	CHECK( cache.FrameCount() == 75 );// 3 s source - 0.5 s fade at 30 fps
	CHECK( cache.format == Dxt::DXT1 );
	CHECK( cache.info.width == 1368 && cache.info.height == 768 );
	auto probe = Sh( "ffprobe -v error -select_streams v -show_entries stream=codec_tag_string,width,height,nb_frames -of csv=p=0 '" + c.savedPath + "'" );
	CHECK( probe.find( "Hap5" ) != std::string::npos );// Hap Alpha fourcc
	CHECK( probe.find( "1368,768" ) != std::string::npos );

	// Image path: cache gets one frame, saved file loops the still.
	ConformSpec s = c;
	s.input = dir + "/media/still.png"; s.isImage = true; s.width = 1920; s.height = 1080; s.stillSeconds = 2;
	s.cachePath = dir + "/still.ihap"; s.savedPath = dir + "/still.mov";
	ok = RunConform( s, nullptr, err );
	if( !ok ) printf( "still conform: %s\n", err.c_str() );
	CHECK( ok );
	ClipInfo si; si.width = 1920; si.height = 1080; si.fps = 30; si.isImage = true;
	WriteClipInfo( s.cachePath, si );
	HapCache sc;
	CHECK( sc.Open( s.cachePath, err ) && sc.FrameCount() == 1 );
	auto frames = Sh( "ffprobe -v error -count_frames -select_streams v -show_entries stream=nb_read_frames -of csv=p=0 '" + s.savedPath + "'" );
	CHECK( std::atoi( frames.c_str() ) == 60 );
	// Alpha: pad region (x=10) transparent, centre opaque, in the saved file.
	auto px = Sh( "ffmpeg -v error -i '" + c.savedPath + "' -frames:v 1 -vf 'crop=1:1:683:384,format=rgba' -f rawvideo - | od -An -tu1" );
	CHECK( px.find( "255" ) != std::string::npos );
}

static JobState RunJob( Job& job, const JobInput& in, int timeoutSec = 120 )
{
	job.Start( in );
	auto t0 = std::chrono::steady_clock::now();
	std::string last;
	while( job.Running() )
	{
		auto st = job.State();
		if( st.phase != last ) { printf( "    .. %s\n", st.phase.c_str() ); last = st.phase; }
		if( std::chrono::steady_clock::now() - t0 > std::chrono::seconds( timeoutSec ) ) { job.Cancel(); break; }
		std::this_thread::sleep_for( std::chrono::milliseconds( 50 ) );
	}
	std::this_thread::sleep_for( std::chrono::milliseconds( 100 ) );
	return job.State();
}

static std::vector< json > ReadLog( const std::string& path )
{
	std::string s; std::vector< json > v;
	ReadFile( path, s );
	size_t p = 0;
	while( p < s.size() ) { auto e = s.find( '\n', p ); v.push_back( json::parse( s.substr( p, e - p ) ) ); p = e + 1; }
	return v;
}

static void TestJobs( const std::string& dir, int port )
{
	std::string log = dir + "/mock.log";
	JobInput in;
	in.apiBase = "http://127.0.0.1:" + std::to_string( port );
	in.key = "test_id:test_secret_123";
	in.model = Find( "Seedance 2.0" );
	in.request.prompt = "neon jellyfish";
	in.conform.width = 1280; in.conform.height = 720;
	in.saveFolder = dir + "/clips";
	in.pollMinSec = 0.1; in.pollMaxSec = 0.2;

	printf( "  estimate\n" );
	Job j1;
	JobInput e = in; e.kind = JobKind::Estimate;
	auto st = RunJob( j1, e );
	CHECK( st.ok && st.usd == 0.25 && st.phase == "Costs $0.250" );

	printf( "  generate video\n" );
	Job j2;
	st = RunJob( j2, in );
	if( !st.ok ) printf( "    error: %s\n", st.error.c_str() );
	CHECK( st.ok && st.phase == "Ready" );
	CHECK( FileExists( st.cachePath ) && FileExists( st.savedPath ) );
	CHECK( st.savedPath.find( "_neon-jellyfish.mov" ) != std::string::npos );
	HapCache cache; std::string err;
	CHECK( cache.Open( st.cachePath, err ) && cache.FrameCount() == 75 && cache.info.width == 1280 && cache.info.model == "Seedance 2.0" );
	auto entries = ReadLog( log );
	int submits = 0, estimates = 0;
	for( auto& x : entries )
	{
		std::string p = x[ "path" ];
		if( x[ "method" ] == "POST" && p == "/bytedance/seedance-2.0/text-to-video" )
		{
			submits++;
			CHECK( x[ "idem" ].is_string() && x[ "idem" ].get< std::string >().size() == 36 );
			auto b = json::parse( x[ "body" ].get< std::string >() );
			CHECK( b[ "generate_audio" ] == false );
		}
		if( p.rfind( "/estimate/", 0 ) == 0 ) estimates++;
	}
	CHECK( submits == 1 && estimates == 2 );

	printf( "  generate still\n" );
	Job j3;
	JobInput im = in; im.model = Find( "Soul V2 (still)" );
	st = RunJob( j3, im );
	if( !st.ok ) printf( "    error: %s\n", st.error.c_str() );
	CHECK( st.ok );
	HapCache sc;
	CHECK( sc.Open( st.cachePath, err ) && sc.FrameCount() == 1 && sc.info.isImage );

	printf( "  over the cap\n" );
	Job j4;
	JobInput ex = in; ex.request.prompt = "expensive dragon";
	st = RunJob( j4, ex );
	CHECK( !st.ok && st.error.find( "over your $3.00 cap" ) != std::string::npos );
	int dragonSubmits = 0;
	for( auto& x : ReadLog( log ) )
		if( x[ "method" ] == "POST" && x[ "path" ] == "/bytedance/seedance-2.0/text-to-video" &&
		    x[ "body" ].get< std::string >().find( "expensive" ) != std::string::npos ) dragonSubmits++;
	CHECK( dragonSubmits == 0 );

	printf( "  bad key\n" );
	Job j5;
	JobInput bad = in; bad.key = "wrong_id:wrong_secret";
	st = RunJob( j5, bad );
	CHECK( !st.ok && st.error.find( "rejected" ) != std::string::npos );

	printf( "  content filter\n" );
	Job j6;
	JobInput nf = in; nf.request.prompt = "forbidden thing";
	st = RunJob( j6, nf );
	CHECK( !st.ok && st.error.find( "content filter" ) != std::string::npos );

	printf( "  cancel while queued\n" );
	Job j7;
	JobInput slow = in; slow.pollMinSec = 3; slow.pollMaxSec = 3;
	j7.Start( slow );
	std::this_thread::sleep_for( std::chrono::milliseconds( 800 ) );
	j7.Cancel();
	st = RunJob( j7, slow, 10 );// Start() is refused while running; this just waits
	CHECK( !st.ok && st.error == "Cancelled" );
	bool cancelPosted = false;
	for( auto& x : ReadLog( log ) )
		if( x[ "path" ].get< std::string >().find( "/cancel" ) != std::string::npos ) cancelPosted = true;
	CHECK( cancelPosted );

	printf( "  empty prompt / no key\n" );
	Job j8;
	JobInput np = in; np.request.prompt = "  ";
	st = RunJob( j8, np );
	CHECK( !st.ok && st.error.find( "prompt" ) != std::string::npos );
	Job j9;
	JobInput nk = in; nk.key = "";
	st = RunJob( j9, nk );
	CHECK( !st.ok && st.error.find( "API key" ) != std::string::npos );
}

int main( int argc, char** argv )
{
	if( argc < 3 ) { printf( "usage: tests WORKDIR PORT\n" ); return 2; }
	std::string dir = argv[ 1 ];
	TestModels();
	TestParsers();
	TestUtil();
	TestHapHeader();
	printf( "unit: %d checks, %d failed\n", checks, failures );
	TestConformDirect( dir );
	printf( "conform: %d checks, %d failed\n", checks, failures );
	TestJobs( dir, std::atoi( argv[ 2 ] ) );
	printf( "all: %d checks, %d failed\n", checks, failures );
	return failures ? 1 : 0;
}
