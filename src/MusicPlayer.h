#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>

// Plays shuffled MP3 files from <root>/default and <root>/type01..type12.
// Thread-safe: every public method just posts a request to a worker thread
// that owns all audio objects.
class MusicPlayer
{
public:
	using LogFn = std::function<void(const std::string&)>;

	struct Status
	{
		int         index{ -1 };    // -1 = nothing selected
		std::string track;          // file name of the current track
		bool        playing{ false };
		float       volume{ 1.0f };
	};

	// useNullBackend is only for automated tests (no sound card needed).
	MusicPlayer(std::filesystem::path a_root, LogFn a_log, bool a_useNullBackend = false);
	~MusicPlayer();

	MusicPlayer(const MusicPlayer&)            = delete;
	MusicPlayer& operator=(const MusicPlayer&) = delete;

	void Play(int a_index, float a_volume);  // 0 = default folder, 1..12 = typeNN
	void Stop();
	void SetVolume(float a_volume);          // 0..1, applies to the current track
	void SetFadeout(int a_seconds);          // used for fade out and fade in

	[[nodiscard]] Status GetStatus() const;

private:
	struct Impl;
	std::unique_ptr<Impl> _impl;
};
