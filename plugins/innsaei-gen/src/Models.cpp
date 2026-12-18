#include "Models.h"
#include "../third_party/json.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>

using json = nlohmann::json;

namespace ig {

const std::vector<Model>& Models()
{
	static const std::vector<Model> models = [] {
		std::vector<Model> v;
		auto add = [&]( Model m ) { v.push_back( std::move( m ) ); };
		Model m;

		m = {}; m.name = "Seedance 2.0"; m.endpoint = "/bytedance/seedance-2.0/text-to-video"; m.kind = Kind::Video;
		m.aspects = { "16:9", "4:3", "1:1", "3:4", "9:16", "21:9" }; m.durMin = 4; m.durMax = 15;
		m.resolutions = { "480p", "720p", "1080p", "4k" }; m.audio = Audio::GenerateAudio; add( m );

		m = {}; m.name = "Kling 3.0 Turbo"; m.endpoint = "/kling-video/v3.0-turbo/text-to-video"; m.kind = Kind::Video;
		m.aspects = { "16:9", "9:16", "1:1" }; m.durMin = 3; m.durMax = 15;
		m.resolutions = { "720p", "1080p" }; add( m );

		m = {}; m.name = "Kling 3.0 Pro"; m.endpoint = "/kling-video/v3.0/pro/text-to-video"; m.kind = Kind::Video;
		m.aspects = { "16:9", "9:16", "1:1" }; m.durMin = 3; m.durMax = 15; m.audio = Audio::Sound; add( m );

		m = {}; m.name = "Happy Wan"; m.endpoint = "/alibaba/happy-wan/text-to-video"; m.kind = Kind::Video;
		m.aspects = { "21:9", "16:9", "4:3", "1:1", "3:4", "9:16" }; m.durMin = 2; m.durMax = 45;
		m.resolutions = { "480p", "720p", "1080p" }; m.audio = Audio::GenerateAudio; m.extraJson = R"({"mode":"t2v"})"; add( m );

		m = {}; m.name = "LTX-2.5 Fast"; m.endpoint = "/lightricks/ltx-2.5/text-to-video/fast"; m.kind = Kind::Video;
		m.aspects = { "16:9", "9:16" }; m.durEnum = { 6, 8, 10 };
		m.resolutions = { "720p", "1080p", "2k", "4k" }; m.audio = Audio::GenerateAudio; m.extraJson = R"({"fps":25})"; add( m );

		m = {}; m.name = "Hailuo 2.3"; m.endpoint = "/minimax/hailuo-2.3/standard/text-to-video"; m.kind = Kind::Video;
		m.durEnum = { 6, 10 }; m.extraJson = R"({"prompt_optimizer":false})"; add( m );

		m = {}; m.name = "Z-Image Turbo (still)"; m.endpoint = "/z-image/turbo"; m.kind = Kind::Image;
		m.aspects = { "1:1", "2:3", "3:2", "3:4", "4:3", "7:9", "9:7", "9:16", "16:9", "21:9" };
		m.resolutions = { "1k", "2k" }; add( m );

		m = {}; m.name = "Soul V2 (still)"; m.endpoint = "/higgsfield-ai/soul/v2/standard"; m.kind = Kind::Image;
		m.aspects = { "9:16", "16:9", "4:3", "3:4", "1:1", "2:3", "3:2" };
		m.resolutions = { "720p", "1080p" }; m.extraJson = R"({"batch_size":1})"; add( m );

		m = {}; m.name = "Recraft V4.1 (still)"; m.endpoint = "/recraft/v4.1/text-to-image"; m.kind = Kind::Image;
		m.aspects = { "1:1", "16:9", "9:16", "4:3", "3:4", "3:2", "2:3" };
		m.resolutions = { "1k" }; m.extraJson = R"({"output_format":"png"})"; add( m );
		return v;
	}();
	return models;
}

static double AspectValue( const std::string& a )
{
	auto c = a.find( ':' );
	if( c == std::string::npos ) return 0;
	double w = std::atof( a.substr( 0, c ).c_str() ), h = std::atof( a.substr( c + 1 ).c_str() );
	return h > 0 ? w / h : 0;
}

std::string NearestAspect( const Model& m, const std::string& want )
{
	if( m.aspects.empty() ) return "";
	if( std::find( m.aspects.begin(), m.aspects.end(), want ) != m.aspects.end() ) return want;
	double target = std::log( std::max( 0.01, AspectValue( want ) ) );
	std::string best = m.aspects.front();
	double bestD = 1e9;
	for( auto& a : m.aspects )
	{
		double v = AspectValue( a );
		if( v <= 0 ) continue;
		double d = std::fabs( std::log( v ) - target );
		if( d < bestD ) { bestD = d; best = a; }
	}
	return best;
}

int NearestDuration( const Model& m, int want )
{
	if( m.kind == Kind::Image ) return 0;
	if( !m.durEnum.empty() )
	{
		int best = m.durEnum.front();
		for( int d : m.durEnum )
			if( std::abs( d - want ) < std::abs( best - want ) ) best = d;
		return best;
	}
	return std::max( m.durMin, std::min( m.durMax, want ) );
}

static int ResRank( const std::string& r )
{
	if( r == "480p" ) return 1;
	if( r == "720p" ) return 2;
	if( r == "1080p" || r == "1k" ) return 3;
	if( r == "2k" ) return 4;
	if( r == "4k" ) return 5;
	return 3;
}

std::string NearestResolution( const Model& m, const std::string& want )
{
	if( m.resolutions.empty() ) return "";
	if( std::find( m.resolutions.begin(), m.resolutions.end(), want ) != m.resolutions.end() ) return want;
	int t = ResRank( want );
	std::string best = m.resolutions.front();
	for( auto& r : m.resolutions )
		if( std::abs( ResRank( r ) - t ) < std::abs( ResRank( best ) - t ) ) best = r;
	return best;
}

std::string FinalPrompt( const GenRequest& r )
{
	std::string p = r.prompt;
	while( !p.empty() && ( p.back() == ' ' || p.back() == '.' || p.back() == '\n' ) ) p.pop_back();
	if( r.blackBackground )
		p += ". Isolated subject on a pure solid black background, no scenery, no floor, no gradient, high contrast";
	return p;
}

std::string BuildBody( const Model& m, const GenRequest& r )
{
	json b;
	b[ "prompt" ] = FinalPrompt( r );
	auto a = NearestAspect( m, r.aspect );
	if( !a.empty() ) b[ "aspect_ratio" ] = a;
	if( m.kind == Kind::Video ) b[ "duration" ] = NearestDuration( m, r.duration );
	auto res = NearestResolution( m, r.resolution );
	if( !res.empty() ) b[ "resolution" ] = res;
	// Resolume can't play the audio, and Higgsfield bills for it: always off.
	if( m.audio == Audio::GenerateAudio ) b[ "generate_audio" ] = false;
	if( m.audio == Audio::Sound ) b[ "sound" ] = "off";
	if( !m.extraJson.empty() )
	{
		const json extra = json::parse( m.extraJson );
		for( auto it = extra.begin(); it != extra.end(); ++it ) b[ it.key() ] = it.value();
	}
	if( r.blackBackground && m.endpoint.find( "recraft" ) != std::string::npos )
		b[ "background_color" ] = { { "rgb", { 0, 0, 0 } } };
	return b.dump();
}

static std::string Str( const json& j, const char* k )
{
	auto it = j.find( k );
	return ( it != j.end() && it->is_string() ) ? it->get<std::string>() : std::string();
}

SubmitResult ParseSubmit( const std::string& body )
{
	SubmitResult r;
	auto j = json::parse( body, nullptr, false );
	if( j.is_discarded() || !j.is_object() ) { r.error = "Unreadable reply from Higgsfield"; return r; }
	r.requestId = Str( j, "request_id" );
	r.statusUrl = Str( j, "status_url" );
	r.cancelUrl = Str( j, "cancel_url" );
	r.ok = !r.requestId.empty();
	if( !r.ok ) r.error = "Higgsfield did not return a request id";
	return r;
}

StatusResult ParseStatus( const std::string& body )
{
	StatusResult r;
	auto j = json::parse( body, nullptr, false );
	if( j.is_discarded() || !j.is_object() ) { r.error = "Unreadable status reply"; return r; }
	r.ok = true;
	r.status = Str( j, "status" );
	if( j.contains( "video" ) && j[ "video" ].is_object() ) r.url = Str( j[ "video" ], "url" );
	if( r.url.empty() && j.contains( "images" ) && j[ "images" ].is_array() && !j[ "images" ].empty() && j[ "images" ][ 0 ].is_object() )
	{
		r.url = Str( j[ "images" ][ 0 ], "url" );
		r.isImage = !r.url.empty();
	}
	if( r.url.empty() && j.contains( "image" ) && j[ "image" ].is_object() )
	{
		r.url = Str( j[ "image" ], "url" );
		r.isImage = !r.url.empty();
	}
	for( const char* k : { "error", "detail", "message" } )
		if( r.error.empty() ) r.error = Str( j, k );
	if( r.status == "nsfw" && r.error.empty() ) r.error = "Blocked by Higgsfield's content filter";
	if( r.status == "completed" && r.url.empty() ) { r.status = "failed"; r.error = "Completed without an output url"; }
	return r;
}

EstimateResult ParseEstimate( const std::string& body )
{
	EstimateResult r;
	auto j = json::parse( body, nullptr, false );
	if( j.is_discarded() || !j.is_object() || !j.contains( "usd" ) ) { r.error = "No price in estimate reply"; return r; }
	auto& u = j[ "usd" ];
	if( u.is_number() ) { r.usd = u.get<double>(); r.ok = true; }
	else if( u.is_string() ) { char* end = nullptr; auto s = u.get<std::string>(); r.usd = std::strtod( s.c_str(), &end ); r.ok = end != s.c_str(); }
	if( !r.ok ) r.error = "No price in estimate reply";
	return r;
}

std::string ErrorFromResponse( int st, const std::string& body )
{
	std::string detail;
	auto j = json::parse( body, nullptr, false );
	if( !j.is_discarded() && j.is_object() )
	{
		for( const char* k : { "code", "detail", "error", "message" } )
		{
			auto it = j.find( k );
			if( it == j.end() ) continue;
			if( it->is_string() ) { detail = it->get<std::string>(); break; }
			if( it->is_object() || it->is_array() ) { detail = it->dump(); break; }
		}
	}
	if( detail == "api_key_expired" ) return "API key expired - make a new one at console.higgsfield.ai";
	if( detail == "api_key_disabled" ) return "API key disabled - check console.higgsfield.ai";
	if( st == 401 ) return "API key rejected - paste KEY_ID:KEY_SECRET again";
	if( st == 402 ) return "Not enough API balance - top up at console.higgsfield.ai";
	if( st == 429 ) return "Too many requests - wait a moment";
	if( st == 0 ) return detail.empty() ? "No connection to Higgsfield" : detail;
	std::string msg = "HTTP " + std::to_string( st );
	if( !detail.empty() ) msg += ": " + detail.substr( 0, 160 );
	return msg;
}

std::string Slug( const std::string& prompt, size_t maxLen )
{
	std::string s;
	for( unsigned char c : prompt )
	{
		if( s.size() >= maxLen ) break;
		if( std::isalnum( c ) ) s += (char)std::tolower( c );
		else if( !s.empty() && s.back() != '-' ) s += '-';
	}
	while( !s.empty() && s.back() == '-' ) s.pop_back();
	return s.empty() ? "clip" : s;
}

}// namespace ig
