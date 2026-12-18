// InnsaeiGen - one generation (or price check) on a background thread:
// estimate -> cap check -> submit -> poll -> download -> conform -> ready.
#pragma once
#include "Conform.h"
#include "Models.h"
#include <atomic>
#include <mutex>
#include <string>
#include <thread>

namespace ig {

enum class JobKind { Estimate, Generate };

struct JobInput
{
	JobKind kind = JobKind::Generate;
	std::string apiBase = "https://api.higgsfield.ai";
	std::string key;          // KEY_ID:KEY_SECRET
	Model model;
	GenRequest request;
	ConformSpec conform;      // canvas/fit/fade/key/tools; input & output paths are filled in by the job
	std::string saveFolder;
	double maxUsd = 3.0;
	int pollTimeoutSec = 20 * 60;
	double pollMinSec = 2, pollMaxSec = 5;
};

struct JobState
{
	bool running = false, finished = false, ok = false;
	std::string phase;        // short text for the Resolume UI
	float progress = 0;
	double usd = -1;          // estimate, when known
	std::string cachePath, savedPath, error;
};

class Job
{
public:
	~Job();
	bool Start( const JobInput& in );// false if already running
	void Cancel();
	JobState State();
	bool Running();

private:
	void Main();
	bool Estimate( std::string& body, double& usd );
	void Set( const std::string& phase, float progress );
	void Fail( const std::string& err );
	bool Sleep( double seconds );// false if cancelled

	JobInput in;
	JobState st;
	std::mutex mu;
	std::thread th;
	std::atomic< bool > cancel{ false };
};

}// namespace ig
