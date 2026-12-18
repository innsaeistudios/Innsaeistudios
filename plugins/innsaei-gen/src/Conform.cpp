#include "Conform.h"
#include "Platform.h"
#include "Util.h"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>

namespace ig {

int RoundTo4( int v ) { return std::max( 4, ( v + 2 ) / 4 * 4 ); }

static std::string Num( double v )
{
	char b[ 32 ];
	snprintf( b, sizeof b, "%.4f", v );
	std::string s = b;
	while( s.size() > 1 && s.back() == '0' ) s.pop_back();
	if( s.back() == '.' ) s.pop_back();
	return s;
}

std::string FilterGraph( const ConformSpec& s, double D )
{
	const int W = RoundTo4( s.width ), H = RoundTo4( s.height );
	const std::string w = std::to_string( W ), h = std::to_string( H );
	std::string g = "[0:v]";
	switch( s.fit )
	{
	case Fit::Fit: g += "scale=" + w + ":" + h + ":force_original_aspect_ratio=decrease:flags=lanczos,pad=" + w + ":" + h + ":(ow-iw)/2:(oh-ih)/2:color=black"; break;
	case Fit::Fill: g += "scale=" + w + ":" + h + ":force_original_aspect_ratio=increase:flags=lanczos,crop=" + w + ":" + h; break;
	case Fit::Stretch: g += "scale=" + w + ":" + h + ":flags=lanczos"; break;
	}
	g += ",setsar=1,fps=" + std::to_string( s.fps ) + ",format=rgba";

	const double F = s.fade;
	if( !s.isImage && F > 0 && D > 2 * F + 0.2 )
	{
		// The last F seconds dissolve into the first F seconds, so frame N-1 flows into frame 0.
		const std::string f = Num( F ), b = Num( D - F ), d = Num( D );
		g += ",split=2[a][b];"
		     "[a]trim=0:" + b + ",setpts=PTS-STARTPTS,split=2[m1][m2];"
		     "[b]trim=" + b + ":" + d + ",setpts=PTS-STARTPTS[tail];"
		     "[m1]trim=0:" + f + ",setpts=PTS-STARTPTS[head];"
		     "[tail][head]blend=all_expr='A*(1-T/" + f + ")+B*(T/" + f + ")'[mix];"
		     "[m2]trim=" + f + ":" + b + ",setpts=PTS-STARTPTS[rest];"
		     "[mix][rest]concat=n=2:v=1:a=0,format=rgba";
	}
	g += ",split=2[c][k];[k]lumakey=threshold=0:tolerance=" + Num( std::max( 0.0, s.keyThreshold ) ) +
	     ":softness=" + Num( std::max( 0.0, s.keySoftness ) ) + ",format=rgba[s]";
	return g;
}

std::vector< std::string > ConformArgs( const ConformSpec& s, double D )
{
	std::vector< std::string > a = { s.ffmpeg, "-hide_banner", "-nostdin", "-y", "-loglevel", "error" };
	if( s.isImage ) { a.insert( a.end(), { "-loop", "1", "-t", Num( s.stillSeconds ) } ); }
	a.insert( a.end(), { "-i", s.input, "-filter_complex", FilterGraph( s, D ) } );
	a.insert( a.end(), { "-map", "[c]", "-an", "-c:v", "hap", "-format", "hap", "-compressor", "none" } );
	if( s.isImage ) a.insert( a.end(), { "-frames:v", "1" } );
	a.insert( a.end(), { "-f", "rawvideo", s.cachePath + ".tmp" } );
	a.insert( a.end(), { "-map", "[s]", "-an", "-c:v", "hap", "-format", "hap_alpha", "-compressor", "snappy",
	                     "-chunks", "4", "-f", "mov", s.savedPath + ".tmp" } );
	return a;
}

double ProbeDuration( const ConformSpec& s, const std::atomic< bool >* cancel, std::string& err )
{
	std::string out;
	int rc = plat::Run( { s.ffprobe, "-v", "error", "-show_entries", "format=duration", "-of", "default=nw=1:nk=1", s.input }, out, cancel );
	double d = rc == 0 ? std::atof( out.c_str() ) : 0;
	if( d <= 0 ) err = rc == -1 ? "Could not run ffprobe (" + s.ffprobe + ")" : "Could not read clip length: " + out.substr( 0, 200 );
	return d;
}

bool HasHapEncoder( const std::string& ffmpeg, std::string& err )
{
	std::string out;
	int rc = plat::Run( { ffmpeg, "-hide_banner", "-h", "encoder=hap" }, out, nullptr );
	if( rc == -1 ) { err = "ffmpeg not found - put ffmpeg.exe next to InnsaeiGen.dll or set \"ffmpeg\" in InnsaeiGen.json"; return false; }
	if( out.find( "hap_alpha" ) == std::string::npos ) { err = "This ffmpeg has no HAP encoder - use a full build (with libsnappy)"; return false; }
	return true;
}

static void Remove( const std::string& p ) { std::error_code ec; std::filesystem::remove( std::filesystem::u8path( p ), ec ); }
static bool Rename( const std::string& a, const std::string& b )
{
	std::error_code ec;
	std::filesystem::rename( std::filesystem::u8path( a ), std::filesystem::u8path( b ), ec );
	return !ec;
}

bool RunConform( const ConformSpec& s, const std::atomic< bool >* cancel, std::string& err )
{
	double D = 0;
	if( !s.isImage )
	{
		D = ProbeDuration( s, cancel, err );
		if( D <= 0 ) return false;
	}
	std::string out;
	int rc = plat::Run( ConformArgs( s, D ), out, cancel );
	if( rc != 0 )
	{
		Remove( s.cachePath + ".tmp" ); Remove( s.savedPath + ".tmp" );
		err = rc == -1 ? ( cancel && cancel->load() ? "Cancelled" : "Could not run ffmpeg (" + s.ffmpeg + ")" )
		               : "ffmpeg failed: " + out.substr( out.size() > 300 ? out.size() - 300 : 0 );
		return false;
	}
	if( !Rename( s.cachePath + ".tmp", s.cachePath ) || !Rename( s.savedPath + ".tmp", s.savedPath ) )
	{
		err = "Could not move the rendered files into place";
		return false;
	}
	return true;
}

}// namespace ig
