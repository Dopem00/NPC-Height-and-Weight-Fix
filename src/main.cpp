// SkyPatcher Height and Weight Keeper - SPDX-License-Identifier: GPL-3.0-or-later (see LICENSE and NOTICE)
#include "PCH.h"
#include "Keeper.h"
#include "Needed.h"

// Start-up and messages; the work is in Keeper.cpp, the rule in Book.h. No hook and no code patch.

namespace
{
	constexpr auto kName = "HeightWeightKeeper"sv;

	void SetupLog()
	{
		const auto path = SKSE::log::log_directory();
		if (!path) {
			return;
		}
		auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>((*path / std::format("{}.log", kName)).string(), true);
		auto log = std::make_shared<spdlog::logger>(std::string(kName), std::move(sink));
		log->set_level(spdlog::level::info);
		log->flush_on(spdlog::level::info);
		spdlog::set_default_logger(std::move(log));
		spdlog::set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%l] %v");
	}

	// CommonLib ends the game when the Address Library file or an ID is missing; here that is one log line and no work
	bool Ready()
	{
		const bool      ae = REL::Module::IsAE();
		const auto      file = std::format("Data/SKSE/Plugins/{}-{}.{}", ae ? "versionlib" : "version", REL::Module::get().version().string(),
				 REL::Module::IsVR() ? "csv" : "bin");
		std::error_code ec;
		if (!std::filesystem::exists(file, ec)) {
			logger::error("Not active: {} was not found. Install the Address Library for your game version.", file);
			return false;
		}
		const REL::Offset2ID table;
		if (const auto missing = hwk::Missing(table, ae); !missing.empty()) {
			logger::error("Not active: {} of {} needed addresses are not in {} (first: {}). Update your Address Library.", missing.size(),
				hwk::kNeeded.size(), file, missing.front().name);
			return false;
		}
		return true;
	}

	void OnMessage(SKSE::MessagingInterface::Message* a_msg)
	{
		switch (a_msg->type) {
		case SKSE::MessagingInterface::kDataLoaded:
			hwk::keeper::OnDataLoaded();
			break;
		case SKSE::MessagingInterface::kPreLoadGame:
			hwk::keeper::OnPreLoad();
			break;
		case SKSE::MessagingInterface::kPostLoadGame:
			hwk::keeper::OnPostLoad();
			break;
		case SKSE::MessagingInterface::kNewGame:
			hwk::keeper::OnNewGame();
			break;
		default:
			break;
		}
	}
}

SKSE_PLUGIN_LOAD(const SKSE::LoadInterface* a_skse)
{
	SKSE::Init(a_skse, { .log = false });
	SetupLog();
	logger::info("{} {} on Skyrim {}", kName, SKSE::GetPluginVersion().string("."sv), REL::Module::get().version().string("."sv));
	if (Ready()) {
		SKSE::GetMessagingInterface()->RegisterListener(OnMessage);
	}
	return true;
}
