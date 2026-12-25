// NPC Height and Weight Fix - SPDX-License-Identifier: GPL-3.0-or-later (see LICENSE and NOTICE)
#pragma once
// The Address Library IDs behind every game function and global the plugin uses through CommonLib. CommonLib ends the
// game with a message box on a missing ID or file; Sizes.cpp looks these up first and stays off instead.
#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace nhwf
{
	struct Needed
	{
		std::string_view name;
		std::uint64_t    se;  // SE 1.5.97 and VR 1.4.15
		std::uint64_t    ae;  // AE 1.6.x and 1.7.x
		bool             outfits{ false };  // only the outfits need it: without it they stay off, height and weight work
	};

	inline constexpr std::array kNeeded{
		Needed{ "TESDataHandler", 514141, 400269 },
		Needed{ "ProcessLists", 514167, 400315 },
		Needed{ "TESObjectREFR::SetScale", 19239, 19665 },
		Needed{ "ScriptEventSourceHolder::GetSingleton", 14108, 14298 },
		Needed{ "TESForm::allForms", 514351, 400507 },
		Needed{ "TESForm::allFormsMapLock", 514360, 400517 },
		Needed{ "LookupReferenceByHandle", 12204, 12332 },
		Needed{ "BSReadWriteLock::LockForRead", 66976, 68233 },
		Needed{ "BSReadWriteLock::UnlockForRead", 66982, 68239 },
		Needed{ "MemoryManager::GetSingleton", 11045, 11141 },
		Needed{ "MemoryManager::Allocate", 66859, 68115 },
		Needed{ "MemoryManager::Deallocate", 66861, 68117 },
		Needed{ "BGSSaveLoadGame", 516851, 403330, true },
		Needed{ "BGSSaveLoadGame::GetChange", 34655, 35577, true },
		Needed{ "Actor::HasOutfitItems", 19265, 19691, true },
		Needed{ "Actor::RemoveOutfitItems", 19264, 19690, true },
		Needed{ "ActorEquipManager::GetSingleton", 514494, 400636, true },
		Needed{ "ActorEquipManager::UnequipObject", 37945, 38901, true },
		Needed{ "UpdateWornGear", 24234, 418622, true },  // the AE ID is not in the files for 1.6.317 to 1.6.353
	};

	// the needed entries that are not in a table of { id, offset } entries such as REL::Offset2ID
	template <class Table>
	std::vector<Needed> Missing(const Table& a_table, bool a_ae)
	{
		std::array<bool, kNeeded.size()> found{};
		for (const auto& entry : a_table) {
			for (std::size_t i = 0; i < kNeeded.size(); ++i) {
				if (entry.offset != 0 && entry.id == (a_ae ? kNeeded[i].ae : kNeeded[i].se)) {
					found[i] = true;
				}
			}
		}
		std::vector<Needed> missing;
		for (std::size_t i = 0; i < kNeeded.size(); ++i) {
			if (!found[i]) {
				missing.push_back(kNeeded[i]);
			}
		}
		return missing;
	}
}
