// Host-side logic test for MusicPlayer (null audio backend). Not part of the plugin build.
#include "MusicPlayer.h"
#include <chrono>
#include <cstdio>
#include <thread>
using namespace std::chrono_literals;

static int fails = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++fails; } } while (0)

int main(int argc, char** argv)
{
	std::filesystem::path root = argv[1];
	MusicPlayer p(root, [](const std::string& m) { std::printf("  [log] %s\n", m.c_str()); }, true);
	std::this_thread::sleep_for(300ms);

	p.SetFadeout(0);
	p.Play(1, 0.5f);
	std::this_thread::sleep_for(400ms);
	auto s = p.GetStatus();
	CHECK(s.index == 1 && s.playing && !s.track.empty());
	CHECK(s.volume > 0.49f && s.volume < 0.51f);
	std::printf("type1 -> %s\n", s.track.c_str());

	// tracks are 2s long: wait for rollover to the next track (never silent)
	std::this_thread::sleep_for(2500ms);
	s = p.GetStatus();
	CHECK(s.index == 1 && s.playing);
	std::printf("after rollover -> %s\n", s.track.c_str());

	p.SetVolume(0.8f);
	std::this_thread::sleep_for(300ms);
	CHECK(p.GetStatus().volume > 0.79f);

	p.Play(0, 1.0f);   // default folder
	std::this_thread::sleep_for(400ms);
	s = p.GetStatus();
	CHECK(s.index == 0 && s.playing);
	std::printf("default -> %s\n", s.track.c_str());

	p.Play(2, 1.0f);   // folder missing or empty: silence
	std::this_thread::sleep_for(400ms);
	s = p.GetStatus();
	CHECK(s.index == 2 && !s.playing);

	p.SetFadeout(1);
	p.Play(1, 1.0f);   // with fade in
	std::this_thread::sleep_for(400ms);
	CHECK(p.GetStatus().playing);

	p.Stop();
	std::this_thread::sleep_for(400ms);
	CHECK(p.GetStatus().index == -1);

	p.Play(99, 1.0f);  // invalid index behaves like stop
	std::this_thread::sleep_for(300ms);
	CHECK(p.GetStatus().index == -1);

	std::printf(fails ? "RESULT: FAILED (%d)\n" : "RESULT: ALL OK\n", fails);
	return fails ? 1 : 0;
}
