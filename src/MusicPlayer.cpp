#include "MusicPlayer.h"

#include "miniaudio.h"

#include <algorithm>
#include <chrono>
#include <condition_variable>
#include <cstdio>
#include <mutex>
#include <random>
#include <system_error>
#include <thread>
#include <utility>
#include <vector>

namespace fs = std::filesystem;
using Clock  = std::chrono::steady_clock;

namespace
{
	constexpr int kMaxType = 12;

	std::string FolderName(int a_index)
	{
		if (a_index == 0) {
			return "default";
		}
		char buf[16];
		std::snprintf(buf, sizeof(buf), "type%02d", a_index);
		return buf;
	}

	bool IsMp3(const fs::path& a_path)
	{
		std::string ext = a_path.extension().string();
		std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
		return ext == ".mp3";
	}

	struct SoundDeleter
	{
		void operator()(ma_sound* a_snd) const
		{
			if (a_snd) {
				ma_sound_uninit(a_snd);
				delete a_snd;
			}
		}
	};
	using SoundPtr = std::unique_ptr<ma_sound, SoundDeleter>;

	struct Voice
	{
		SoundPtr          snd;
		Clock::time_point stopAt{};
	};
}

struct MusicPlayer::Impl
{
	Impl(fs::path a_root, LogFn a_log, bool a_null) :
		root(std::move(a_root)), log(std::move(a_log)), useNull(a_null)
	{
		worker = std::thread([this] { Run(); });
	}

	~Impl()
	{
		{
			std::lock_guard lk(mx);
			quit = true;
		}
		cv.notify_all();
		if (worker.joinable()) {
			worker.join();
		}
		// sounds must go before the engine
		cur.snd.reset();
		dying.clear();
		if (engineOk) {
			ma_engine_uninit(&engine);
		}
		if (ctxOk) {
			ma_context_uninit(&ctx);
		}
	}

	// ---------- requests (any thread) ----------
	enum class Cmd
	{
		None,
		Play,
		Stop
	};

	void Post(Cmd a_cmd, int a_index = -1, float a_volume = 1.0f)
	{
		{
			std::lock_guard lk(mx);
			cmd       = a_cmd;
			cmdIndex  = a_index;
			cmdVolume = std::clamp(a_volume, 0.0f, 1.0f);
		}
		cv.notify_one();
	}

	void PostVolume(float a_volume)
	{
		{
			std::lock_guard lk(mx);
			volumeDirty = true;
			newVolume   = std::clamp(a_volume, 0.0f, 1.0f);
		}
		cv.notify_one();
	}

	void SetFade(int a_seconds)
	{
		std::lock_guard lk(mx);
		fadeMs = std::clamp(a_seconds, 0, 60) * 1000;
	}

	// ---------- worker ----------
	void Run()
	{
		InitEngine();

		std::unique_lock lk(mx);
		while (!quit) {
			cv.wait_for(lk, std::chrono::milliseconds(100));
			if (quit) {
				break;
			}
			const Cmd   c    = cmd;
			const int   idx  = cmdIndex;
			const float vol  = cmdVolume;
			const bool  vd   = volumeDirty;
			const float nv   = newVolume;
			const int   fade = fadeMs;
			cmd              = Cmd::None;
			volumeDirty      = false;
			lk.unlock();
			Tick(c, idx, vol, vd, nv, fade);
			lk.lock();
		}
	}

	void InitEngine()
	{
		ma_engine_config ec = ma_engine_config_init();

		if (useNull) {
			ma_backend        backends[] = { ma_backend_null };
			ma_context_config cc         = ma_context_config_init();
			if (ma_context_init(backends, 1, &cc, &ctx) != MA_SUCCESS) {
				Log("miniaudio: could not create null context");
				return;
			}
			ctxOk      = true;
			ec.pContext = &ctx;
		}

		const ma_result r = ma_engine_init(&ec, &engine);
		if (r != MA_SUCCESS) {
			Log(std::string("miniaudio: engine init failed: ") + ma_result_description(r));
			return;
		}
		engineOk = true;
		Log("Audio engine ready");
	}

	std::vector<fs::path> Scan(int a_index)
	{
		std::vector<fs::path> out;
		const fs::path        dir = root / FolderName(a_index);
		std::error_code       ec;
		for (fs::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
			std::error_code ec2;
			if (it->is_regular_file(ec2) && IsMp3(it->path())) {
				out.push_back(it->path());
			}
		}
		std::sort(out.begin(), out.end());
		return out;
	}

	void Shuffle(std::vector<fs::path>& a_list, const fs::path& a_avoidFirst)
	{
		std::shuffle(a_list.begin(), a_list.end(), rng);
		if (a_list.size() > 1 && !a_avoidFirst.empty() && a_list.front() == a_avoidFirst) {
			std::swap(a_list.front(), a_list.back());
		}
	}

	void FadeOutCurrent(int a_fadeMs)
	{
		if (!cur.snd) {
			return;
		}
		if (a_fadeMs > 0) {
			ma_sound_set_fade_in_milliseconds(cur.snd.get(), -1.0f, 0.0f, static_cast<ma_uint64>(a_fadeMs));
			cur.stopAt = Clock::now() + std::chrono::milliseconds(a_fadeMs + 100);
			dying.push_back(std::move(cur));
		}
		cur = Voice{};
	}

	bool StartTrack(bool a_fadeIn, int a_fadeMs)
	{
		while (pos < playlist.size()) {
			const fs::path p = playlist[pos++];

			SoundPtr snd(new ma_sound{});
			const ma_result r = ma_sound_init_from_file_w(
				&engine, p.wstring().c_str(),
				MA_SOUND_FLAG_STREAM | MA_SOUND_FLAG_NO_SPATIALIZATION,
				nullptr, nullptr, snd.get());
			if (r != MA_SUCCESS) {
				// not initialised: release memory without uninit
				ma_sound* raw = snd.release();
				delete raw;
				Log("Could not open " + p.filename().string() + ": " + ma_result_description(r));
				continue;
			}

			ma_sound_set_volume(snd.get(), volume);
			if (a_fadeIn && a_fadeMs > 0) {
				ma_sound_set_fade_in_milliseconds(snd.get(), 0.0f, 1.0f, static_cast<ma_uint64>(a_fadeMs));
			}
			ma_sound_start(snd.get());

			cur.snd      = std::move(snd);
			curTrack     = p;
			lastStarted  = p;
			Log("Now playing: " + p.filename().string());
			return true;
		}
		return false;
	}

	void DoPlay(int a_index, float a_volume, int a_fadeMs)
	{
		volume = a_volume;

		if (a_index < 0 || a_index > kMaxType) {
			DoStop(a_fadeMs);
			return;
		}

		if (a_index == curIndex) {
			if (cur.snd) {
				ma_sound_set_volume(cur.snd.get(), volume);
				return;
			}
			if (!playlist.empty()) {
				return;  // nothing playable, do not spam retries
			}
		}

		FadeOutCurrent(a_fadeMs);

		curIndex = a_index;
		playlist = Scan(a_index);
		Shuffle(playlist, lastStarted);
		pos = 0;
		Log("Music type " + std::to_string(a_index) + " (" + FolderName(a_index) + "): " +
			std::to_string(playlist.size()) + " mp3 file(s)");

		if (playlist.empty()) {
			curTrack.clear();
			return;  // empty folder = silence, by design
		}
		StartTrack(true, a_fadeMs);
	}

	void DoStop(int a_fadeMs)
	{
		FadeOutCurrent(a_fadeMs);
		curIndex = -1;
		playlist.clear();
		pos = 0;
		curTrack.clear();
		Log("Stopped");
	}

	void Tick(Cmd a_cmd, int a_index, float a_vol, bool a_volDirty, float a_newVol, int a_fadeMs)
	{
		if (!engineOk) {
			return;
		}

		if (a_volDirty) {
			volume = a_newVol;
			if (cur.snd) {
				ma_sound_set_volume(cur.snd.get(), volume);
			}
		}

		if (a_cmd == Cmd::Play) {
			DoPlay(a_index, a_vol, a_fadeMs);
		} else if (a_cmd == Cmd::Stop) {
			DoStop(a_fadeMs);
		}

		const auto now = Clock::now();
		dying.erase(std::remove_if(dying.begin(), dying.end(), [&](const Voice& v) { return v.stopAt <= now; }), dying.end());

		if (cur.snd && ma_sound_at_end(cur.snd.get())) {
			cur.snd.reset();
			if (pos >= playlist.size()) {
				playlist = Scan(curIndex);
				Shuffle(playlist, lastStarted);
				pos = 0;
			}
			if (!playlist.empty()) {
				StartTrack(false, 0);
			}
		}

		std::lock_guard sl(smx);
		status.index   = curIndex;
		status.track   = curTrack.filename().string();
		status.playing = cur.snd && ma_sound_is_playing(cur.snd.get());
		status.volume  = volume;
	}

	void Log(const std::string& a_msg)
	{
		if (log) {
			log(a_msg);
		}
	}

	// ---------- data ----------
	fs::path root;
	LogFn    log;
	bool     useNull;

	ma_context ctx{};
	bool       ctxOk{ false };
	ma_engine  engine{};
	bool       engineOk{ false };

	std::mutex              mx;
	std::condition_variable cv;
	Cmd                     cmd{ Cmd::None };
	int                     cmdIndex{ -1 };
	float                   cmdVolume{ 1.0f };
	bool                    volumeDirty{ false };
	float                   newVolume{ 1.0f };
	int                     fadeMs{ 0 };
	bool                    quit{ false };

	// owned by the worker thread
	int                   curIndex{ -1 };
	std::vector<fs::path> playlist;
	std::size_t           pos{ 0 };
	fs::path              curTrack;
	fs::path              lastStarted;
	float                 volume{ 1.0f };
	Voice                 cur;
	std::vector<Voice>    dying;
	std::mt19937          rng{ std::random_device{}() };

	mutable std::mutex smx;
	Status             status;

	std::thread worker;
};

MusicPlayer::MusicPlayer(fs::path a_root, LogFn a_log, bool a_useNullBackend) :
	_impl(std::make_unique<Impl>(std::move(a_root), std::move(a_log), a_useNullBackend))
{}

MusicPlayer::~MusicPlayer() = default;

void MusicPlayer::Play(int a_index, float a_volume) { _impl->Post(Impl::Cmd::Play, a_index, a_volume); }
void MusicPlayer::Stop() { _impl->Post(Impl::Cmd::Stop); }
void MusicPlayer::SetVolume(float a_volume) { _impl->PostVolume(a_volume); }
void MusicPlayer::SetFadeout(int a_seconds) { _impl->SetFade(a_seconds); }

MusicPlayer::Status MusicPlayer::GetStatus() const
{
	std::lock_guard lk(_impl->smx);
	return _impl->status;
}
