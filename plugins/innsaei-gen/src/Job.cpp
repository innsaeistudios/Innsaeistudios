#include "Job.h"
#include "HapCache.h"
#include "Platform.h"
#include "Util.h"
#include <algorithm>
#include <chrono>
#include <cstdio>

namespace ig {

Job::~Job()
{
	cancel = true;
	if( th.joinable() ) th.join();
}

bool Job::Start( const JobInput& input )
{
	if( Running() ) return false;
	if( th.joinable() ) th.join();
	in     = input;
	cancel = false;
	{
		std::lock_guard< std::mutex > l( mu );
		st         = JobState();
		st.running = true;
		st.phase   = in.kind == JobKind::Estimate ? "Pricing..." : "Starting...";
	}
	th = std::thread( &Job::Main, this );
	return true;
}

void Job::Cancel() { cancel = true; }

JobState Job::State()
{
	std::lock_guard< std::mutex > l( mu );
	return st;
}

bool Job::Running()
{
	std::lock_guard< std::mutex > l( mu );
	return st.running;
}

void Job::Set( const std::string& phase, float progress )
{
	std::lock_guard< std::mutex > l( mu );
	st.phase    = phase;
	st.progress = progress;
}

void Job::Fail( const std::string& err )
{
	std::lock_guard< std::mutex > l( mu );
	st.ok       = false;
	st.error    = cancel ? "Cancelled" : err;
	st.phase    = cancel ? "Cancelled" : "Failed: " + err;
	st.running  = false;
	st.finished = true;
}

bool Job::Sleep( double seconds )
{
	auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds( (int)( seconds * 1000 ) );
	while( std::chrono::steady_clock::now() < end )
	{
		if( cancel ) return false;
		std::this_thread::sleep_for( std::chrono::milliseconds( 100 ) );
	}
	return !cancel;
}

static plat::Headers AuthHeaders( const std::string& key )
{
	return { { "Authorization", "Key " + key }, { "Content-Type", "application/json" }, { "Accept", "application/json" } };
}

static std::string Money( double usd )
{
	char b[ 32 ];
	snprintf( b, sizeof b, usd < 1 ? "$%.3f" : "$%.2f", usd );
	return b;
}

bool Job::Estimate( std::string& body, double& usd )
{
	Set( "Pricing...", 0.03f );
	auto r = plat::Http( "POST", in.apiBase + "/estimate" + in.model.endpoint, AuthHeaders( in.key ), body, &cancel, 30000 );
	if( r.status < 200 || r.status >= 300 ) { Fail( r.status == 0 ? r.error : ErrorFromResponse( r.status, r.body ) ); return false; }
	auto e = ParseEstimate( r.body );
	if( !e.ok ) { Fail( e.error ); return false; }
	usd = e.usd;
	std::lock_guard< std::mutex > l( mu );
	st.usd = usd;
	return true;
}

void Job::Main()
{
	if( in.key.empty() ) { Fail( "Paste your Higgsfield API key (KEY_ID:KEY_SECRET) into 'API key'" ); return; }
	if( in.kind == JobKind::Generate && in.request.prompt.find_first_not_of( " \t\r\n" ) == std::string::npos ) { Fail( "Type a prompt first" ); return; }
	std::string body = BuildBody( in.model, in.request );

	// 1. Price check. Always runs, so the cap protects every generation.
	double usd = 0;
	if( !Estimate( body, usd ) ) return;
	if( in.kind == JobKind::Estimate )
	{
		std::lock_guard< std::mutex > l( mu );
		st.ok = true; st.running = false; st.finished = true; st.progress = 0;
		st.phase = "Costs " + Money( usd );
		return;
	}
	if( usd > in.maxUsd )
	{
		Fail( "Costs " + Money( usd ) + ", over your " + Money( in.maxUsd ) + " cap (maxUsdPerClip in InnsaeiGen.json)" );
		return;
	}

	// Ffmpeg problems should surface before money is spent.
	std::string err;
	if( !HasHapEncoder( in.conform.ffmpeg, err ) ) { Fail( err ); return; }

	std::string folder = in.saveFolder;
	std::string base   = Timestamp() + "_" + Slug( in.request.prompt );
	if( !MakeDirs( JoinPath( folder, "sources" ) ) || !MakeDirs( JoinPath( folder, "cache" ) ) )
	{
		Fail( "Cannot create folders in " + folder );
		return;
	}

	// 2. Submit. The idempotency key makes a retried POST safe: it can't create a second paid job.
	Set( "Sending (" + Money( usd ) + ")", 0.08f );
	auto headers = AuthHeaders( in.key );
	headers.push_back( { "Idempotency-Key", NewUuid() } );
	plat::HttpResponse r;
	for( int attempt = 0; attempt < 3; attempt++ )
	{
		r = plat::Http( "POST", in.apiBase + in.model.endpoint, headers, body, &cancel, 60000 );
		if( r.status != 0 && r.status < 500 ) break;
		if( !Sleep( 2.0 * ( attempt + 1 ) ) ) break;
	}
	if( r.status < 200 || r.status >= 300 ) { Fail( r.status == 0 ? r.error : ErrorFromResponse( r.status, r.body ) ); return; }
	auto sub = ParseSubmit( r.body );
	if( !sub.ok ) { Fail( sub.error ); return; }

	// 3. Poll.
	std::string statusUrl = sub.statusUrl.empty() ? in.apiBase + "/requests/" + sub.requestId + "/status" : sub.statusUrl;
	std::string cancelUrl = sub.cancelUrl.empty() ? in.apiBase + "/requests/" + sub.requestId + "/cancel" : sub.cancelUrl;
	auto t0       = std::chrono::steady_clock::now();
	double wait   = in.pollMinSec;
	int failures  = 0;
	StatusResult s;
	for( ;; )
	{
		if( !Sleep( wait ) )
		{
			plat::Http( "POST", cancelUrl, AuthHeaders( in.key ), "", nullptr, 10000 );// best effort
			Fail( "Cancelled" );
			return;
		}
		double elapsed = std::chrono::duration< double >( std::chrono::steady_clock::now() - t0 ).count();
		if( elapsed > in.pollTimeoutSec ) { Fail( "Timed out after " + std::to_string( (int)elapsed / 60 ) + " min (request " + sub.requestId + ")" ); return; }
		auto pr = plat::Http( "GET", statusUrl, AuthHeaders( in.key ), "", &cancel, 30000 );
		if( pr.status < 200 || pr.status >= 300 )
		{
			if( ( pr.status == 0 || pr.status >= 500 || pr.status == 429 ) && ++failures < 10 ) { wait = in.pollMaxSec; continue; }
			Fail( pr.status == 0 ? pr.error : ErrorFromResponse( pr.status, pr.body ) );
			return;
		}
		failures = 0;
		s = ParseStatus( pr.body );
		if( !s.ok ) { Fail( s.error ); return; }
		if( s.Terminal() ) break;
		std::string secs = std::to_string( (int)elapsed ) + "s";
		if( s.status == "queued" ) Set( "Queued " + secs, 0.12f );
		else Set( "Rendering " + secs, 0.15f + 0.6f * (float)( 1.0 - 1.0 / ( 1.0 + elapsed / 60.0 ) ) );
		wait = std::min( in.pollMaxSec, wait * 1.25 );
	}
	if( s.status != "completed" ) { Fail( s.error.empty() ? "Higgsfield says: " + s.status : s.error ); return; }

	// 4. Download (Higgsfield deletes outputs after ~7 days, so we keep the source).
	Set( "Downloading", 0.8f );
	std::string url = s.url, ext = s.isImage || in.model.kind == Kind::Image ? ".png" : ".mp4";
	auto q = url.find( '?' );
	auto dot = url.find_last_of( '.', q == std::string::npos ? url.size() : q );
	if( dot != std::string::npos && dot > url.find_last_of( '/' ) )
	{
		std::string e = url.substr( dot, ( q == std::string::npos ? url.size() : q ) - dot );
		if( e.size() <= 5 ) ext = e;
	}
	std::string source = JoinPath( JoinPath( folder, "sources" ), base + ext );
	bool downloaded = false;
	for( int attempt = 0; attempt < 3 && !downloaded; attempt++ )
	{
		downloaded = plat::Download( url, source, &cancel, err );
		if( !downloaded && !Sleep( 2 ) ) break;
	}
	if( !downloaded ) { Fail( err ); return; }

	// 5. Conform: GPU cache + saved HAP Alpha.
	Set( "Converting", 0.9f );
	ConformSpec c = in.conform;
	c.input     = source;
	c.isImage   = in.model.kind == Kind::Image || s.isImage;
	c.cachePath = JoinPath( JoinPath( folder, "cache" ), base + ".ihap" );
	c.savedPath = JoinPath( folder, base + ".mov" );
	if( !RunConform( c, &cancel, err ) ) { Fail( err ); return; }

	ClipInfo info;
	info.width      = RoundTo4( c.width );
	info.height     = RoundTo4( c.height );
	info.fps        = c.fps;
	info.prompt     = in.request.prompt;
	info.model      = in.model.name;
	info.savedPath  = c.savedPath;
	info.sourcePath = source;
	info.isImage    = c.isImage;
	if( !WriteClipInfo( c.cachePath, info ) ) { Fail( "Cannot write clip info" ); return; }

	std::lock_guard< std::mutex > l( mu );
	st.ok        = true;
	st.running   = false;
	st.finished  = true;
	st.progress  = 1;
	st.phase     = "Ready";
	st.cachePath = c.cachePath;
	st.savedPath = c.savedPath;
}

}// namespace ig
