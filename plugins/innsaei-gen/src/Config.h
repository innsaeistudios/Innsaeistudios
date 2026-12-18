// InnsaeiGen - per-user settings in %APPDATA%\Innsaei\InnsaeiGen.json (the API key is DPAPI-sealed).
#pragma once
#include <string>

namespace ig {

struct Config
{
	std::string sealedKey;              // plat::Protect("KEY_ID:KEY_SECRET")
	std::string saveFolder;             // empty: plat::DefaultSaveDir()
	std::string ffmpeg, ffprobe;        // empty: next to the DLL, then PATH
	std::string apiBase = "https://api.higgsfield.ai";
	double maxUsdPerClip = 3.0;         // hard cap; jobs above it are refused
	bool confirmCost     = true;        // first Generate press shows the price, second press spends
	double stillSeconds  = 10;
	int fps              = 30;
};

std::string ConfigPath();
Config LoadConfig();
bool SaveConfig( const Config& c );

std::string SaveFolder( const Config& c );
std::string ResolveTool( const std::string& configured, const std::string& name );// ffmpeg / ffprobe

// Validates "KEY_ID:KEY_SECRET" (whitespace trimmed). Returns "" if it doesn't look like a key.
std::string NormalizeKey( const std::string& raw );
std::string KeyHint( const std::string& key );// "..abcd"

}// namespace ig
