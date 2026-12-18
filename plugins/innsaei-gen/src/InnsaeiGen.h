// InnsaeiGen - FFGL source plugin for Resolume: type a prompt, generate on Higgsfield with your
// own API key, and the result plays in this clip slot as a seamless, black-keyed loop.
#pragma once
#include <FFGLSDK.h>
#include "Config.h"
#include "HapCache.h"
#include "Job.h"
#include <memory>
#include <string>

class InnsaeiGen : public CFFGLPlugin
{
public:
	InnsaeiGen();
	~InnsaeiGen() override;

	FFResult InitGL( const FFGLViewportStruct* vp ) override;
	FFResult ProcessOpenGL( ProcessOpenGLStruct* pGL ) override;
	FFResult DeInitGL() override;

	FFResult SetFloatParameter( unsigned int index, float value ) override;
	float GetFloatParameter( unsigned int index ) override;
	FFResult SetTextParameter( unsigned int index, const char* value ) override;
	char* GetTextParameter( unsigned int index ) override;
	char* GetParameterDisplay( unsigned int index ) override;
	FFResult SetTime( double time ) override;

private:
	enum Param : unsigned int
	{
		P_PROMPT, P_MODEL, P_ASPECT, P_DURATION, P_RESOLUTION, P_BLACK_BG, P_PRICE, P_GENERATE, P_CANCEL, P_STATUS,
		P_SPEED, P_REVERSE, P_RESTART, P_KEY, P_KEY_THRESHOLD, P_KEY_SOFTNESS, P_FIT,
		P_WIDTH, P_HEIGHT, P_FADE,
		P_CLIP, P_OPEN_FOLDER,
		P_API_KEY, P_SAVE_FOLDER,
		P_COUNT
	};

	void OnGenerate();
	void OnPrice();
	ig::JobInput MakeJobInput( ig::JobKind kind );
	std::string SettingsFingerprint();
	void PollJob();
	void LoadClip( const std::string& path, bool announce );
	void SetStatus( const std::string& s );
	void UploadFrame( int frame );
	void ApplyPendingUi();

	// Generate
	std::string prompt;
	float model = 0, aspect = 0, duration = 5, resolution = 2;
	bool blackBg = true;
	// Playback
	float speed = 1, keyThreshold = 0.06f, keySoftness = 0.08f, fit = 0;
	bool reverse = false, lumaKey = true;
	// Render
	float width = 1920, height = 1080, fade = 0.5f;
	// Clip / account
	std::string clipPath, apiKeyField, saveFolderField, status;
	float pressed[ P_COUNT ] = {};

	ig::Config config;
	std::string key;// decrypted, memory only
	ig::Job job;
	bool jobSeen = true;
	ig::JobKind jobKind = ig::JobKind::Estimate;
	std::string confirmFingerprint;// settings priced by the last check
	double confirmUsd = -1;
	double confirmUntil = 0;

	ig::HapCache cache;
	std::string pendingClip;// set from SetTextParameter, loaded on the GL thread
	bool pendingStatusEvent = false, pendingClipEvent = false, pendingKeyEvent = false, pendingFolderEvent = false;

	double lastHostTime = -1, playhead = 0, wallClock = 0;
	bool hostTimeThisFrame = false;
	int uploadedFrame = -1;

	GLuint texture = 0;
	int texW = 0, texH = 0;
	ig::Dxt texFormat = ig::Dxt::None;
	ffglex::FFGLShader shader;
	ffglex::FFGLScreenQuad quad;
};
