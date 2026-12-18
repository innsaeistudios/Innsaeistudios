#pragma once
#include <string>

namespace ig {
std::string Base64Encode( const std::string& in );
std::string Base64Decode( const std::string& in );
void AppendTail( std::string& s, const char* data, size_t n, size_t keep = 16384 );
bool ReadFile( const std::string& path, std::string& out );
bool WriteFile( const std::string& path, const std::string& data );// atomic (temp + rename)
bool FileExists( const std::string& path );
bool MakeDirs( const std::string& path );
long long FileSize( const std::string& path );
std::string JoinPath( const std::string& a, const std::string& b );
std::string Stem( const std::string& path );
std::string TempPath( const std::string& tag );
std::string NewUuid();
std::string Timestamp();// 20261218-213045
}
