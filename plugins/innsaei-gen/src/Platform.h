// InnsaeiGen - OS services. PlatformWin.cpp ships in the DLL; PlatformPosix.cpp exists for the Linux tests.
#pragma once
#include <atomic>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace ig { namespace plat {

using Headers = std::vector< std::pair< std::string, std::string > >;

struct HttpResponse { int status = 0; std::string body; std::string error; };

// One HTTPS/HTTP request. status 0 means the request never got a reply (see error).
HttpResponse Http( const std::string& method, const std::string& url, const Headers& headers,
                   const std::string& body, const std::atomic< bool >* cancel, int timeoutMs = 60000 );

// Streams url to path. Returns false and fills err on failure.
bool Download( const std::string& url, const std::string& path, const std::atomic< bool >* cancel, std::string& err );

// Runs args[0] with args[1..] without a console window. Returns exit code, or -1 if it could not
// start / was cancelled. output receives the last ~16 KB of stdout+stderr.
int Run( const std::vector< std::string >& args, std::string& output, const std::atomic< bool >* cancel );

struct MappedFile
{
	const uint8_t* data = nullptr;
	size_t size         = 0;
	void* file = nullptr; void* mapping = nullptr;// OS handles
	int fd = -1;
};
bool Map( const std::string& path, MappedFile& out );
void Unmap( MappedFile& f );

// Encrypts for the current Windows user (DPAPI). Returns "" on failure.
std::string Protect( const std::string& plain );
std::string Unprotect( const std::string& sealed );

std::string ConfigDir();     // %APPDATA%\Innsaei
std::string DefaultSaveDir();// E:\Innsaei Clips when E: is a disk, else Documents\Innsaei Clips
std::string ModuleDir();     // folder holding InnsaeiGen.dll
std::string FindOnPath( const std::string& exe );
void OpenFolder( const std::string& path );

}}// namespace ig::plat
