#include "MusicPlayer.h"

namespace
{
	MusicPlayer& Player()
	{
		// Created on first use and intentionally never destroyed (process exit kills the thread).
		static MusicPlayer* instance = [] {
			const auto root = std::filesystem::current_path() / "Data" / "CustomMusic";
			logs::info("Custom Music Manager folder: {}", root.string());
			return new MusicPlayer(root, [](const std::string& a_msg) { logs::info("{}", a_msg); });
		}();
		return *instance;
	}

	void PlayMusic(RE::StaticFunctionTag*, std::int32_t a_index, float a_volume)
	{
		Player().Play(a_index, a_volume);
	}

	void StopMusic(RE::StaticFunctionTag*)
	{
		Player().Stop();
	}

	void SetVolume(RE::StaticFunctionTag*, float a_volume)
	{
		Player().SetVolume(a_volume);
	}

	void SetFadeout(RE::StaticFunctionTag*, std::int32_t a_seconds)
	{
		Player().SetFadeout(a_seconds);
	}

	bool RegisterPapyrus(RE::BSScript::IVirtualMachine* a_vm)
	{
		constexpr auto cls = "fnCustomMusicManagerMCM";
		a_vm->RegisterFunction("PlayMusic", cls, PlayMusic);
		a_vm->RegisterFunction("StopMusic", cls, StopMusic);
		a_vm->RegisterFunction("SetVolume", cls, SetVolume);
		a_vm->RegisterFunction("SetFadeout", cls, SetFadeout);
		logs::info("Papyrus functions registered on {}", cls);
		return true;
	}
}

SKSE_PLUGIN_LOAD(const SKSE::LoadInterface* a_skse)
{
	SKSE::Init(a_skse);

	logs::info("Custom Music Manager (SE/AE port) loaded");

	const auto papyrus = SKSE::GetPapyrusInterface();
	if (!papyrus || !papyrus->Register(RegisterPapyrus)) {
		logs::error("Failed to register Papyrus functions");
		return false;
	}

	return true;
}
