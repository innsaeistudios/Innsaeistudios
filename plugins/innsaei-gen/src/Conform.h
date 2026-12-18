// InnsaeiGen - turns a downloaded clip/still into (1) the GPU playback cache and (2) a saved HAP Alpha
// .mov with the black background keyed out, in one ffmpeg run.
#pragma once
#include <atomic>
#include <string>
#include <vector>

namespace ig {

enum class Fit { Fit, Fill, Stretch };

struct ConformSpec
{
	std::string ffmpeg = "ffmpeg", ffprobe = "ffprobe";
	std::string input;
	bool isImage = false;
	int width = 1920, height = 1080; // canvas; rounded to multiples of 4 (HAP needs it)
	int fps = 30;
	double fade = 0.5;               // loop crossfade, seconds
	double stillSeconds = 10;        // length of the saved file for stills
	Fit fit = Fit::Fit;
	double keyThreshold = 0.06, keySoftness = 0.08;
	std::string cachePath, savedPath;
};

int RoundTo4( int v );
std::string FilterGraph( const ConformSpec& s, double duration );
std::vector< std::string > ConformArgs( const ConformSpec& s, double duration );

// Returns seconds, or <= 0 on failure.
double ProbeDuration( const ConformSpec& s, const std::atomic< bool >* cancel, std::string& err );
// Checks the ffmpeg build has the HAP encoder (needs libsnappy).
bool HasHapEncoder( const std::string& ffmpeg, std::string& err );
bool RunConform( const ConformSpec& s, const std::atomic< bool >* cancel, std::string& err );

}// namespace ig
