// InnsaeiGen - reads the playback cache: a raw stream of uncompressed HAP frames written by
// ffmpeg's hap encoder (-format hap -compressor none -f rawvideo). Each frame is a HAP section
// header (4 bytes, or 8 when the 24-bit size field is 0) followed by DXT1 or DXT5 blocks.
#pragma once
#include "Platform.h"
#include <string>
#include <vector>

namespace ig {

enum class Dxt { None, DXT1, DXT5 };

struct HapFrame { size_t offset; size_t size; };

// Parses a section header at p. Returns false for anything we can't upload directly.
bool ParseHapHeader( const uint8_t* p, size_t avail, size_t& headerLen, size_t& payloadLen, Dxt& format );

// Index of every frame in a cache file held in memory.
bool IndexHapStream( const uint8_t* data, size_t size, int width, int height, std::vector< HapFrame >& frames,
                     Dxt& format, std::string& err );

struct ClipInfo
{
	int width = 0, height = 0;
	double fps = 30;
	std::string prompt, model, savedPath, sourcePath;
	bool isImage = false;
};
bool ReadClipInfo( const std::string& cachePath, ClipInfo& info );
bool WriteClipInfo( const std::string& cachePath, const ClipInfo& info );
std::string SidecarPath( const std::string& cachePath );

// A mapped cache file ready for playback.
class HapCache
{
public:
	~HapCache() { Close(); }
	bool Open( const std::string& path, std::string& err );
	void Close();
	bool IsOpen() const { return !frames.empty(); }
	int FrameCount() const { return (int)frames.size(); }
	const uint8_t* Frame( int i, size_t& size ) const;
	ClipInfo info;
	Dxt format = Dxt::None;
	std::string path;

private:
	plat::MappedFile file;
	std::vector< HapFrame > frames;
};

}// namespace ig
