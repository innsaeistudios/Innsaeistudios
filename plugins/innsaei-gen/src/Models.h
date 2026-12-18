// InnsaeiGen - Higgsfield model catalog and request building.
#pragma once
#include <string>
#include <vector>

namespace ig {

enum class Kind { Video, Image };
enum class Audio { None, GenerateAudio, Sound };

struct Model {
	std::string name;       // shown in Resolume
	std::string endpoint;   // path on api.higgsfield.ai, starts with '/'
	Kind kind;
	std::vector<std::string> aspects;     // empty: model takes no aspect_ratio
	int durMin = 0, durMax = 0;           // range, used when durEnum is empty
	std::vector<int> durEnum;             // allowed durations (seconds)
	std::vector<std::string> resolutions; // empty: model takes no resolution
	Audio audio = Audio::None;
	std::string extraJson;                // fixed fields merged into the body
};

// The models whose schemas were checked against Higgsfield's API docs.
const std::vector<Model>& Models();

// What the user set in the plugin. Values are clamped to what the model accepts.
struct GenRequest {
	std::string prompt;
	std::string aspect = "16:9";
	int duration = 5;
	std::string resolution = "1080p";
	bool blackBackground = true;
};

std::string NearestAspect( const Model& m, const std::string& want );
int NearestDuration( const Model& m, int want );
std::string NearestResolution( const Model& m, const std::string& want );

// Prompt with the black-background instruction appended (when enabled).
std::string FinalPrompt( const GenRequest& r );

// JSON body for POST {endpoint} and POST /estimate{endpoint}.
std::string BuildBody( const Model& m, const GenRequest& r );

// Results of parsing Higgsfield responses.
struct SubmitResult { bool ok = false; std::string requestId, statusUrl, cancelUrl, error; };
struct StatusResult {
	bool ok = false;      // parsed
	std::string status;   // queued | in_progress | completed | failed | nsfw | canceled
	std::string url;      // output url when completed
	bool isImage = false;
	std::string error;
	bool Terminal() const { return status == "completed" || status == "failed" || status == "nsfw" || status == "canceled"; }
};
struct EstimateResult { bool ok = false; double usd = 0; std::string error; };

SubmitResult ParseSubmit( const std::string& body );
StatusResult ParseStatus( const std::string& body );
EstimateResult ParseEstimate( const std::string& body );
// Human message for a failed HTTP call (status code + body).
std::string ErrorFromResponse( int httpStatus, const std::string& body );

// Short, filesystem-safe slug from a prompt.
std::string Slug( const std::string& prompt, size_t maxLen = 40 );

}// namespace ig
