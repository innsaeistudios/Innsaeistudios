// Windows implementation: WinHTTP, CreateProcessW, DPAPI, file mapping.
#include "Platform.h"
#include "Util.h"
#ifndef NOMINMAX
#	define NOMINMAX
#endif
#include <windows.h>
#include <winhttp.h>
#include <wincrypt.h>
#include <shlobj.h>
#include <shellapi.h>
#include <filesystem>
#include <fstream>

namespace ig { namespace plat {

static std::wstring W( const std::string& s )
{
	if( s.empty() ) return L"";
	int n = MultiByteToWideChar( CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0 );
	std::wstring w( n, 0 );
	MultiByteToWideChar( CP_UTF8, 0, s.data(), (int)s.size(), &w[ 0 ], n );
	return w;
}

static std::string U( const std::wstring& w )
{
	if( w.empty() ) return "";
	int n = WideCharToMultiByte( CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr );
	std::string s( n, 0 );
	WideCharToMultiByte( CP_UTF8, 0, w.data(), (int)w.size(), &s[ 0 ], n, nullptr, nullptr );
	return s;
}

static std::string LastError( const char* what )
{
	return std::string( what ) + " failed (Windows error " + std::to_string( GetLastError() ) + ")";
}

// ---------------------------------------------------------------- HTTP
struct Conn
{
	HINTERNET session = nullptr, connect = nullptr, request = nullptr;
	~Conn()
	{
		if( request ) WinHttpCloseHandle( request );
		if( connect ) WinHttpCloseHandle( connect );
		if( session ) WinHttpCloseHandle( session );
	}
};

// Opens and sends a request; on success the response headers have been received.
static bool Send( Conn& c, const std::string& method, const std::string& url, const Headers& headers,
                  const std::string& body, int timeoutMs, int& status, std::string& err )
{
	std::wstring wurl = W( url );
	URL_COMPONENTS uc{};
	uc.dwStructSize = sizeof uc;
	wchar_t host[ 256 ] = {}, path[ 4096 ] = {};
	uc.lpszHostName = host; uc.dwHostNameLength = 256;
	uc.lpszUrlPath = path; uc.dwUrlPathLength = 4096;
	wchar_t extra[ 4096 ] = {};
	uc.lpszExtraInfo = extra; uc.dwExtraInfoLength = 4096;
	if( !WinHttpCrackUrl( wurl.c_str(), 0, 0, &uc ) ) { err = "Bad URL"; return false; }
	std::wstring fullPath = std::wstring( path ) + extra;

	c.session = WinHttpOpen( L"InnsaeiGen/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0 );
	if( !c.session ) // pre-8.1 Windows has no automatic proxy
		c.session = WinHttpOpen( L"InnsaeiGen/1.0", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0 );
	if( !c.session ) { err = LastError( "WinHttpOpen" ); return false; }
	WinHttpSetTimeouts( c.session, timeoutMs, timeoutMs, timeoutMs, timeoutMs );
	c.connect = WinHttpConnect( c.session, host, uc.nPort, 0 );
	if( !c.connect ) { err = LastError( "WinHttpConnect" ); return false; }
	DWORD flags = uc.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0;
	c.request = WinHttpOpenRequest( c.connect, W( method ).c_str(), fullPath.c_str(), nullptr, WINHTTP_NO_REFERER,
	                                WINHTTP_DEFAULT_ACCEPT_TYPES, flags );
	if( !c.request ) { err = LastError( "WinHttpOpenRequest" ); return false; }
	std::wstring hdr;
	for( auto& h : headers ) hdr += W( h.first ) + L": " + W( h.second ) + L"\r\n";
	if( !WinHttpSendRequest( c.request, hdr.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : hdr.c_str(), (DWORD)-1,
	                         body.empty() ? WINHTTP_NO_REQUEST_DATA : (LPVOID)body.data(), (DWORD)body.size(),
	                         (DWORD)body.size(), 0 ) ||
	    !WinHttpReceiveResponse( c.request, nullptr ) )
	{
		DWORD e = GetLastError();
		err = e == ERROR_WINHTTP_TIMEOUT ? "Timed out talking to the server"
		    : e == ERROR_WINHTTP_NAME_NOT_RESOLVED ? "No internet (could not resolve host)"
		    : e == ERROR_WINHTTP_CANNOT_CONNECT ? "Could not connect to the server"
		    : "Network error " + std::to_string( e );
		return false;
	}
	DWORD code = 0, len = sizeof code;
	WinHttpQueryHeaders( c.request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX, &code, &len, WINHTTP_NO_HEADER_INDEX );
	status = (int)code;
	return true;
}

template< typename Sink >
static bool ReadBody( Conn& c, const std::atomic< bool >* cancel, Sink sink, std::string& err )
{
	for( ;; )
	{
		if( cancel && cancel->load() ) { err = "Cancelled"; return false; }
		DWORD avail = 0;
		if( !WinHttpQueryDataAvailable( c.request, &avail ) ) { err = LastError( "Reading reply" ); return false; }
		if( avail == 0 ) return true;
		std::string buf( avail, 0 );
		DWORD got = 0;
		if( !WinHttpReadData( c.request, &buf[ 0 ], avail, &got ) ) { err = LastError( "Reading reply" ); return false; }
		if( !sink( buf.data(), (size_t)got ) ) { err = "Could not write file"; return false; }
	}
}

HttpResponse Http( const std::string& method, const std::string& url, const Headers& headers,
                   const std::string& body, const std::atomic< bool >* cancel, int timeoutMs )
{
	HttpResponse r;
	Conn c;
	int status = 0;
	if( !Send( c, method, url, headers, body, timeoutMs, status, r.error ) ) return r;
	std::string data;
	if( !ReadBody( c, cancel, [ & ]( const char* p, size_t n ) { data.append( p, n ); return true; }, r.error ) ) return r;
	r.status = status;
	r.body   = std::move( data );
	return r;
}

bool Download( const std::string& url, const std::string& path, const std::atomic< bool >* cancel, std::string& err )
{
	Conn c;
	int status = 0;
	if( !Send( c, "GET", url, {}, "", 120000, status, err ) ) return false;
	if( status < 200 || status >= 300 ) { err = "Download failed: HTTP " + std::to_string( status ); return false; }
	std::string tmp = path + ".part";
	bool ok;
	{
		std::ofstream f( std::filesystem::path( W( tmp ) ), std::ios::binary | std::ios::trunc );
		if( !f ) { err = "Cannot write " + tmp; return false; }
		ok = ReadBody( c, cancel, [ & ]( const char* p, size_t n ) { f.write( p, (std::streamsize)n ); return (bool)f; }, err );
	}
	if( ok && !MoveFileExW( W( tmp ).c_str(), W( path ).c_str(), MOVEFILE_REPLACE_EXISTING ) ) { err = LastError( "Saving download" ); ok = false; }
	if( !ok ) DeleteFileW( W( tmp ).c_str() );
	return ok;
}

// ---------------------------------------------------------------- processes
static std::wstring QuoteArg( const std::wstring& a )
{
	if( !a.empty() && a.find_first_of( L" \t\"" ) == std::wstring::npos ) return a;
	std::wstring q = L"\"";
	size_t bs = 0;
	for( wchar_t ch : a )
	{
		if( ch == L'\\' ) { bs++; continue; }
		if( ch == L'"' ) q.append( bs * 2 + 1, L'\\' );
		else q.append( bs, L'\\' );
		bs = 0;
		q += ch;
	}
	q.append( bs * 2, L'\\' );
	return q + L"\"";
}

int Run( const std::vector< std::string >& args, std::string& output, const std::atomic< bool >* cancel )
{
	output.clear();
	if( args.empty() ) return -1;
	std::wstring cmd;
	for( auto& a : args ) cmd += ( cmd.empty() ? L"" : L" " ) + QuoteArg( W( a ) );

	SECURITY_ATTRIBUTES sa{ sizeof sa, nullptr, TRUE };
	HANDLE rd = nullptr, wr = nullptr;
	if( !CreatePipe( &rd, &wr, &sa, 0 ) ) return -1;
	SetHandleInformation( rd, HANDLE_FLAG_INHERIT, 0 );
	HANDLE nul = CreateFileW( L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_EXISTING, 0, nullptr );

	STARTUPINFOW si{};
	si.cb = sizeof si;
	si.dwFlags = STARTF_USESTDHANDLES;
	si.hStdInput = nul; si.hStdOutput = wr; si.hStdError = wr;
	PROCESS_INFORMATION pi{};
	std::wstring mutableCmd = cmd;
	BOOL ok = CreateProcessW( nullptr, &mutableCmd[ 0 ], nullptr, nullptr, TRUE,
	                          CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS, nullptr, nullptr, &si, &pi );
	CloseHandle( wr );
	if( nul != INVALID_HANDLE_VALUE ) CloseHandle( nul );
	if( !ok ) { CloseHandle( rd ); output = "Could not start " + args[ 0 ]; return -1; }

	char buf[ 4096 ];
	bool killed = false;
	for( ;; )
	{
		DWORD avail = 0;
		while( PeekNamedPipe( rd, nullptr, 0, nullptr, &avail, nullptr ) && avail > 0 )
		{
			DWORD got = 0;
			if( !::ReadFile( rd, buf, (DWORD)std::min< DWORD >( avail, sizeof buf ), &got, nullptr ) || got == 0 ) break;
			AppendTail( output, buf, got );
		}
		if( WaitForSingleObject( pi.hProcess, 20 ) == WAIT_OBJECT_0 ) break;
		if( cancel && cancel->load() ) { TerminateProcess( pi.hProcess, 1 ); WaitForSingleObject( pi.hProcess, 5000 ); killed = true; break; }
	}
	DWORD got = 0;
	while( ::ReadFile( rd, buf, sizeof buf, &got, nullptr ) && got > 0 ) AppendTail( output, buf, got );
	DWORD code = (DWORD)-1;
	GetExitCodeProcess( pi.hProcess, &code );
	CloseHandle( pi.hThread ); CloseHandle( pi.hProcess ); CloseHandle( rd );
	return killed ? -1 : (int)code;
}

// ---------------------------------------------------------------- files
bool Map( const std::string& path, MappedFile& m )
{
	HANDLE f = CreateFileW( W( path ).c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING,
	                        FILE_FLAG_SEQUENTIAL_SCAN, nullptr );
	if( f == INVALID_HANDLE_VALUE ) return false;
	LARGE_INTEGER sz;
	if( !GetFileSizeEx( f, &sz ) || sz.QuadPart == 0 ) { CloseHandle( f ); return false; }
	HANDLE mp = CreateFileMappingW( f, nullptr, PAGE_READONLY, 0, 0, nullptr );
	if( !mp ) { CloseHandle( f ); return false; }
	void* p = MapViewOfFile( mp, FILE_MAP_READ, 0, 0, 0 );
	if( !p ) { CloseHandle( mp ); CloseHandle( f ); return false; }
	m.data = (const uint8_t*)p; m.size = (size_t)sz.QuadPart; m.file = f; m.mapping = mp;
	return true;
}

void Unmap( MappedFile& m )
{
	if( m.data ) UnmapViewOfFile( m.data );
	if( m.mapping ) CloseHandle( (HANDLE)m.mapping );
	if( m.file ) CloseHandle( (HANDLE)m.file );
	m = MappedFile();
}

// ---------------------------------------------------------------- secrets
std::string Protect( const std::string& plain )
{
	DATA_BLOB in{ (DWORD)plain.size(), (BYTE*)plain.data() }, out{};
	if( !CryptProtectData( &in, L"InnsaeiGen API key", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out ) ) return "";
	std::string s( (const char*)out.pbData, out.cbData );
	LocalFree( out.pbData );
	return "dpapi:" + Base64Encode( s );
}

std::string Unprotect( const std::string& sealed )
{
	if( sealed.rfind( "dpapi:", 0 ) != 0 ) return "";
	std::string raw = Base64Decode( sealed.substr( 6 ) );
	DATA_BLOB in{ (DWORD)raw.size(), (BYTE*)raw.data() }, out{};
	if( !CryptUnprotectData( &in, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out ) ) return "";
	std::string s( (const char*)out.pbData, out.cbData );
	SecureZeroMemory( out.pbData, out.cbData );
	LocalFree( out.pbData );
	return s;
}

// ---------------------------------------------------------------- locations
static std::string Known( REFKNOWNFOLDERID id )
{
	PWSTR p = nullptr;
	std::string s;
	if( SUCCEEDED( SHGetKnownFolderPath( id, 0, nullptr, &p ) ) ) s = U( p );
	CoTaskMemFree( p );
	return s;
}

std::string ConfigDir() { return Known( FOLDERID_RoamingAppData ) + "\\Innsaei"; }

std::string DefaultSaveDir()
{
	UINT t = GetDriveTypeW( L"E:\\" );
	if( t == DRIVE_FIXED || t == DRIVE_REMOVABLE ) return "E:\\Innsaei Clips";
	return Known( FOLDERID_Documents ) + "\\Innsaei Clips";
}

std::string ModuleDir()
{
	HMODULE mod = nullptr;
	GetModuleHandleExW( GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
	                    (LPCWSTR)&ModuleDir, &mod );
	wchar_t buf[ MAX_PATH * 4 ];
	DWORD n = GetModuleFileNameW( mod, buf, (DWORD)( sizeof buf / sizeof buf[ 0 ] ) );
	std::wstring p( buf, n );
	auto slash = p.find_last_of( L"\\/" );
	return U( slash == std::wstring::npos ? p : p.substr( 0, slash ) );
}

std::string FindOnPath( const std::string& exe )
{
	wchar_t buf[ MAX_PATH * 4 ];
	DWORD n = SearchPathW( nullptr, W( exe ).c_str(), L".exe", (DWORD)( sizeof buf / sizeof buf[ 0 ] ), buf, nullptr );
	return n ? U( std::wstring( buf, n ) ) : "";
}

void OpenFolder( const std::string& path )
{
	ShellExecuteW( nullptr, L"open", W( path ).c_str(), nullptr, nullptr, SW_SHOWNORMAL );
}

}}// namespace ig::plat
