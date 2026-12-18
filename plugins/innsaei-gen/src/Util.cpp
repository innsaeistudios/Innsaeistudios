#include "Util.h"
#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <random>

namespace fs = std::filesystem;

namespace ig {

static fs::path P( const std::string& s ) { return fs::u8path( s ); }

static const char* kB64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::string Base64Encode( const std::string& in )
{
	std::string out;
	int val = 0, bits = -6;
	for( unsigned char c : in )
	{
		val = ( val << 8 ) + c; bits += 8;
		while( bits >= 0 ) { out.push_back( kB64[ ( val >> bits ) & 0x3F ] ); bits -= 6; }
	}
	if( bits > -6 ) out.push_back( kB64[ ( ( val << 8 ) >> ( bits + 8 ) ) & 0x3F ] );
	while( out.size() % 4 ) out.push_back( '=' );
	return out;
}

std::string Base64Decode( const std::string& in )
{
	int T[ 256 ];
	for( int& t : T ) t = -1;
	for( int i = 0; i < 64; i++ ) T[ (unsigned char)kB64[ i ] ] = i;
	std::string out;
	int val = 0, bits = -8;
	for( unsigned char c : in )
	{
		if( T[ c ] == -1 ) break;
		val = ( val << 6 ) + T[ c ]; bits += 6;
		if( bits >= 0 ) { out.push_back( char( ( val >> bits ) & 0xFF ) ); bits -= 8; }
	}
	return out;
}

void AppendTail( std::string& s, const char* data, size_t n, size_t keep )
{
	s.append( data, n );
	if( s.size() > keep ) s.erase( 0, s.size() - keep );
}

bool ReadFile( const std::string& path, std::string& out )
{
	std::ifstream f( P( path ), std::ios::binary );
	if( !f ) return false;
	out.assign( std::istreambuf_iterator< char >( f ), std::istreambuf_iterator< char >() );
	return true;
}

bool WriteFile( const std::string& path, const std::string& data )
{
	std::string tmp = path + ".tmp";
	{
		std::ofstream f( P( tmp ), std::ios::binary | std::ios::trunc );
		if( !f ) return false;
		f.write( data.data(), (std::streamsize)data.size() );
		if( !f ) return false;
	}
	std::error_code ec;
	fs::rename( P( tmp ), P( path ), ec );
	if( ec ) { fs::remove( P( path ), ec ); fs::rename( P( tmp ), P( path ), ec ); }
	return !ec;
}

bool FileExists( const std::string& path ) { std::error_code ec; return !path.empty() && fs::exists( P( path ), ec ); }
bool MakeDirs( const std::string& path ) { std::error_code ec; fs::create_directories( P( path ), ec ); return fs::is_directory( P( path ), ec ); }
long long FileSize( const std::string& path ) { std::error_code ec; auto s = fs::file_size( P( path ), ec ); return ec ? -1 : (long long)s; }
std::string JoinPath( const std::string& a, const std::string& b ) { return ( P( a ) / P( b ) ).u8string(); }
std::string Stem( const std::string& path ) { return P( path ).stem().u8string(); }
std::string TempPath( const std::string& tag )
{
	std::error_code ec;
	return ( fs::temp_directory_path( ec ) / P( "innsaei-" + tag + "-" + NewUuid() ) ).u8string();
}

std::string NewUuid()
{
	static thread_local std::mt19937_64 rng( std::random_device{}() ^ (uint64_t)std::chrono::steady_clock::now().time_since_epoch().count() );
	uint64_t a = rng(), b = rng();
	a = ( a & 0xFFFFFFFFFFFF0FFFULL ) | 0x0000000000004000ULL;
	b = ( b & 0x3FFFFFFFFFFFFFFFULL ) | 0x8000000000000000ULL;
	char s[ 40 ];
	snprintf( s, sizeof s, "%08x-%04x-%04x-%04x-%012llx", (unsigned)( a >> 32 ), (unsigned)( ( a >> 16 ) & 0xFFFF ),
	          (unsigned)( a & 0xFFFF ), (unsigned)( b >> 48 ), (unsigned long long)( b & 0xFFFFFFFFFFFFULL ) );
	return s;
}

std::string Timestamp()
{
	std::time_t t = std::time( nullptr );
	std::tm tm{};
#ifdef _WIN32
	localtime_s( &tm, &t );
#else
	localtime_r( &t, &tm );
#endif
	char s[ 32 ];
	std::strftime( s, sizeof s, "%Y%m%d-%H%M%S", &tm );
	return s;
}

}// namespace ig
