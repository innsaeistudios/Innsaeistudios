#include "Config.h"
#include "Platform.h"
#include "Util.h"
#include "../third_party/json.hpp"
#include <cctype>

using json = nlohmann::json;

namespace ig {

std::string ConfigPath() { return JoinPath( plat::ConfigDir(), "InnsaeiGen.json" ); }

Config LoadConfig()
{
	Config c;
	std::string s;
	if( !ReadFile( ConfigPath(), s ) ) return c;
	auto j = json::parse( s, nullptr, false );
	if( j.is_discarded() || !j.is_object() ) return c;
	c.sealedKey     = j.value( "higgsfieldKey", c.sealedKey );
	c.saveFolder    = j.value( "saveFolder", c.saveFolder );
	c.ffmpeg        = j.value( "ffmpeg", c.ffmpeg );
	c.ffprobe       = j.value( "ffprobe", c.ffprobe );
	c.apiBase       = j.value( "apiBase", c.apiBase );
	c.maxUsdPerClip = j.value( "maxUsdPerClip", c.maxUsdPerClip );
	c.confirmCost   = j.value( "confirmCost", c.confirmCost );
	c.stillSeconds  = j.value( "stillSeconds", c.stillSeconds );
	c.fps           = j.value( "fps", c.fps );
	while( !c.apiBase.empty() && c.apiBase.back() == '/' ) c.apiBase.pop_back();
	return c;
}

bool SaveConfig( const Config& c )
{
	MakeDirs( plat::ConfigDir() );
	json j = { { "higgsfieldKey", c.sealedKey }, { "saveFolder", c.saveFolder }, { "ffmpeg", c.ffmpeg },
	           { "ffprobe", c.ffprobe }, { "apiBase", c.apiBase }, { "maxUsdPerClip", c.maxUsdPerClip },
	           { "confirmCost", c.confirmCost }, { "stillSeconds", c.stillSeconds }, { "fps", c.fps } };
	return WriteFile( ConfigPath(), j.dump( 2 ) );
}

std::string SaveFolder( const Config& c ) { return c.saveFolder.empty() ? plat::DefaultSaveDir() : c.saveFolder; }

std::string ResolveTool( const std::string& configured, const std::string& name )
{
	if( !configured.empty() ) return configured;
#ifdef _WIN32
	std::string local = JoinPath( plat::ModuleDir(), name + ".exe" );
	if( FileExists( local ) ) return local;
	std::string onPath = plat::FindOnPath( name );
	return onPath.empty() ? local : onPath;
#else
	return name;
#endif
}

std::string NormalizeKey( const std::string& raw )
{
	std::string t = raw;
	size_t b = t.find_first_not_of( " \t\r\n\"'" );
	t = b == std::string::npos ? "" : t.substr( b );
	if( t.rfind( "Key ", 0 ) == 0 ) t = t.substr( 4 );// pasted the whole "Key id:secret" header value
	std::string k;
	for( unsigned char ch : t )
		if( !std::isspace( ch ) && ch != '"' && ch != '\'' ) k += (char)ch;
	auto c = k.find( ':' );
	if( c == std::string::npos || c < 4 || k.size() - c - 1 < 8 ) return "";
	return k;
}

std::string KeyHint( const std::string& key ) { return key.size() < 4 ? "" : ".." + key.substr( key.size() - 4 ); }

}// namespace ig
