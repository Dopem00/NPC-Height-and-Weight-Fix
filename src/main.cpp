// NPC Height and Weight Fix - SPDX-License-Identifier: GPL-3.0-or-later (see LICENSE and NOTICE)
#include "PCH.h"
#include "LogFile.h"
#include "Sizes.h"

// Start-up and messages; the work is in Sizes.cpp, the rule in Book.h. No hook and no code patch.

namespace
{
	constexpr auto kName = "NPCHeightWeightFix"sv;

	void SetupLog()
	{
		const auto path = SKSE::log::log_directory();
		if (!path) {
			return;
		}
		auto sink = std::make_shared<spdlog::sinks::ostream_sink_mt>(nhwf::OpenLog(*path / std::format("{}.log", kName)));
		auto log = std::make_shared<spdlog::logger>(std::string(kName), std::move(sink));
		log->set_level(spdlog::level::info);
		log->flush_on(spdlog::level::info);
		spdlog::set_default_logger(std::move(log));
		spdlog::set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%l] %v");
	}
}

SKSE_PLUGIN_LOAD(const SKSE::LoadInterface* a_skse)
{
	SKSE::Init(a_skse, { .log = false });
	SetupLog();
	logger::info("{} {} on Skyrim {}", kName, SKSE::GetPluginVersion().string("."sv), REL::Module::get().version().string("."sv));
	if (nhwf::sizes::Start()) {
		SKSE::GetMessagingInterface()->RegisterListener(nhwf::sizes::OnMessage);
	}
	return true;
}
