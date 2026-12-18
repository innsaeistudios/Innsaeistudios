#include "HapCache.h"
#include "Util.h"
#include "../third_party/json.hpp"

using json = nlohmann::json;

namespace ig {

bool ParseHapHeader( const uint8_t* p, size_t avail, size_t& headerLen, size_t& payloadLen, Dxt& format )
{
	if( avail < 4 ) return false;
	size_t len = (size_t)p[ 0 ] | ( (size_t)p[ 1 ] << 8 ) | ( (size_t)p[ 2 ] << 16 );
	uint8_t type = p[ 3 ];
	headerLen = 4;
	if( len == 0 )
	{
		if( avail < 8 ) return false;
		len = (size_t)p[ 4 ] | ( (size_t)p[ 5 ] << 8 ) | ( (size_t)p[ 6 ] << 16 ) | ( (size_t)p[ 7 ] << 24 );
		headerLen = 8;
	}
	if( ( type >> 4 ) != 0xA ) return false;// only uncompressed sections
	switch( type & 0x0F )
	{
	case 0xB: format = Dxt::DXT1; break;
	case 0xE: format = Dxt::DXT5; break;
	default: return false;
	}
	payloadLen = len;
	return headerLen + len <= avail;
}

bool IndexHapStream( const uint8_t* data, size_t size, int w, int h, std::vector< HapFrame >& frames, Dxt& format, std::string& err )
{
	frames.clear();
	format = Dxt::None;
	size_t pos = 0;
	while( pos < size )
	{
		size_t hl, pl;
		Dxt f;
		if( !ParseHapHeader( data + pos, size - pos, hl, pl, f ) ) { err = "Cache is damaged or not uncompressed HAP (frame " + std::to_string( frames.size() ) + ")"; return false; }
		if( format == Dxt::None ) format = f;
		if( f != format ) { err = "Cache mixes texture formats"; return false; }
		size_t expect = (size_t)( ( w + 3 ) / 4 ) * ( ( h + 3 ) / 4 ) * ( f == Dxt::DXT1 ? 8 : 16 );
		if( pl != expect ) { err = "Cache frame size does not match " + std::to_string( w ) + "x" + std::to_string( h ); return false; }
		frames.push_back( { pos + hl, pl } );
		pos += hl + pl;
	}
	if( frames.empty() ) { err = "Cache has no frames"; return false; }
	return true;
}

std::string SidecarPath( const std::string& cachePath ) { return cachePath + ".json"; }

bool ReadClipInfo( const std::string& cachePath, ClipInfo& c )
{
	std::string s;
	if( !ReadFile( SidecarPath( cachePath ), s ) ) return false;
	auto j = json::parse( s, nullptr, false );
	if( j.is_discarded() || !j.is_object() ) return false;
	c.width      = j.value( "width", 0 );
	c.height     = j.value( "height", 0 );
	c.fps        = j.value( "fps", 30.0 );
	c.prompt     = j.value( "prompt", "" );
	c.model      = j.value( "model", "" );
	c.savedPath  = j.value( "saved", "" );
	c.sourcePath = j.value( "source", "" );
	c.isImage    = j.value( "image", false );
	return c.width > 0 && c.height > 0 && c.fps > 0;
}

bool WriteClipInfo( const std::string& cachePath, const ClipInfo& c )
{
	json j = { { "width", c.width }, { "height", c.height }, { "fps", c.fps }, { "prompt", c.prompt }, { "model", c.model },
	           { "saved", c.savedPath }, { "source", c.sourcePath }, { "image", c.isImage } };
	return WriteFile( SidecarPath( cachePath ), j.dump( 2 ) );
}

bool HapCache::Open( const std::string& p, std::string& err )
{
	Close();
	if( !ReadClipInfo( p, info ) ) { err = "Missing clip info next to " + p; return false; }
	if( !plat::Map( p, file ) ) { err = "Cannot open " + p; return false; }
	if( !IndexHapStream( file.data, file.size, info.width, info.height, frames, format, err ) ) { Close(); return false; }
	path = p;
	return true;
}

void HapCache::Close()
{
	plat::Unmap( file );
	frames.clear();
	format = Dxt::None;
	path.clear();
}

const uint8_t* HapCache::Frame( int i, size_t& size ) const
{
	if( frames.empty() ) return nullptr;
	i %= (int)frames.size();
	if( i < 0 ) i += (int)frames.size();
	size = frames[ i ].size;
	return file.data + frames[ i ].offset;
}

}// namespace ig
