// Test-only implementation: curl for HTTP, fork/exec for processes, no real encryption.
#include "Platform.h"
#include "Util.h"
#include <cstdio>
#include <cstdlib>
#include <fcntl.h>
#include <signal.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>

namespace ig { namespace plat {

int Run( const std::vector< std::string >& args, std::string& output, const std::atomic< bool >* cancel )
{
	output.clear();
	int pipefd[ 2 ];
	if( args.empty() || pipe( pipefd ) != 0 ) return -1;
	pid_t pid = fork();
	if( pid < 0 ) return -1;
	if( pid == 0 )
	{
		dup2( pipefd[ 1 ], 1 ); dup2( pipefd[ 1 ], 2 );
		close( pipefd[ 0 ] ); close( pipefd[ 1 ] );
		std::vector< char* > argv;
		for( auto& a : args ) argv.push_back( const_cast< char* >( a.c_str() ) );
		argv.push_back( nullptr );
		execvp( argv[ 0 ], argv.data() );
		_exit( 127 );
	}
	close( pipefd[ 1 ] );
	fcntl( pipefd[ 0 ], F_SETFL, O_NONBLOCK );
	char buf[ 4096 ];
	int status = 0;
	for( ;; )
	{
		ssize_t n;
		while( ( n = read( pipefd[ 0 ], buf, sizeof buf ) ) > 0 ) AppendTail( output, buf, (size_t)n );
		pid_t w = waitpid( pid, &status, WNOHANG );
		if( w == pid ) break;
		if( cancel && cancel->load() ) { kill( pid, SIGKILL ); waitpid( pid, &status, 0 ); close( pipefd[ 0 ] ); return -1; }
		usleep( 20000 );
	}
	ssize_t n;
	while( ( n = read( pipefd[ 0 ], buf, sizeof buf ) ) > 0 ) AppendTail( output, buf, (size_t)n );
	close( pipefd[ 0 ] );
	return WIFEXITED( status ) ? WEXITSTATUS( status ) : -1;
}

HttpResponse Http( const std::string& method, const std::string& url, const Headers& headers,
                   const std::string& body, const std::atomic< bool >* cancel, int timeoutMs )
{
	HttpResponse r;
	std::string tmpBody = TempPath( "body" ), tmpOut = TempPath( "out" );
	WriteFile( tmpBody, body );
	std::vector< std::string > a = { "curl", "-sS", "-X", method, "--max-time", std::to_string( timeoutMs / 1000 ),
	                                 "-o", tmpOut, "-w", "%{http_code}" };
	for( auto& h : headers ) { a.push_back( "-H" ); a.push_back( h.first + ": " + h.second ); }
	if( method != "GET" ) { a.push_back( "--data-binary" ); a.push_back( "@" + tmpBody ); }
	a.push_back( url );
	std::string out;
	int rc = Run( a, out, cancel );
	ReadFile( tmpOut, r.body );
	std::remove( tmpBody.c_str() ); std::remove( tmpOut.c_str() );
	if( rc != 0 ) { r.error = "curl failed: " + out; return r; }
	r.status = std::atoi( out.c_str() );
	return r;
}

bool Download( const std::string& url, const std::string& path, const std::atomic< bool >* cancel, std::string& err )
{
	std::string out;
	int rc = Run( { "curl", "-sSfL", "-o", path, url }, out, cancel );
	if( rc != 0 ) err = "download failed: " + out;
	return rc == 0;
}

bool Map( const std::string& path, MappedFile& m )
{
	m.fd = open( path.c_str(), O_RDONLY );
	if( m.fd < 0 ) return false;
	struct stat st;
	if( fstat( m.fd, &st ) != 0 || st.st_size == 0 ) { close( m.fd ); m.fd = -1; return false; }
	void* p = mmap( nullptr, (size_t)st.st_size, PROT_READ, MAP_PRIVATE, m.fd, 0 );
	if( p == MAP_FAILED ) { close( m.fd ); m.fd = -1; return false; }
	m.data = (const uint8_t*)p; m.size = (size_t)st.st_size;
	return true;
}

void Unmap( MappedFile& m )
{
	if( m.data ) munmap( (void*)m.data, m.size );
	if( m.fd >= 0 ) close( m.fd );
	m = MappedFile();
}

std::string Protect( const std::string& plain ) { return "plain:" + Base64Encode( plain ); }
std::string Unprotect( const std::string& s ) { return s.rfind( "plain:", 0 ) == 0 ? Base64Decode( s.substr( 6 ) ) : ""; }

static std::string Env( const char* k, const char* def ) { const char* v = getenv( k ); return v ? v : def; }
std::string ConfigDir() { return Env( "INNSAEI_CONFIG_DIR", ( Env( "HOME", "/tmp" ) + "/.config/innsaei" ).c_str() ); }
std::string DefaultSaveDir() { return Env( "INNSAEI_SAVE_DIR", ( Env( "HOME", "/tmp" ) + "/Innsaei Clips" ).c_str() ); }
std::string ModuleDir() { return "."; }
std::string FindOnPath( const std::string& exe ) { return exe; }
void OpenFolder( const std::string& ) {}

}}// namespace ig::plat
