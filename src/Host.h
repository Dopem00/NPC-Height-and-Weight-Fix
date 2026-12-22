// NPC Height and Weight Fix - SPDX-License-Identifier: GPL-3.0-or-later (see LICENSE and NOTICE)
#pragma once
// What Sizes.cpp takes from the DLL it is built into. This is the single plugin's; Dopem's Fixes - All in One has its own.
// Book.h, Needed.h, Settings.h, Sizes.h and Sizes.cpp are the same files in both.
#include "PCH.h"
#include "Settings.h"

namespace nhwf::host
{
	inline constexpr auto kDll = "NPCHeightWeightFix.dll"sv;
	inline constexpr auto kIni = "NPCHeightWeightFix.ini"sv;

	// read again at every load
	inline Settings LoadSettings()
	{
		std::ifstream in("Data/SKSE/Plugins/NPCHeightWeightFix.ini");
		return in ? ReadSettings(in) : Settings{};
	}
}
