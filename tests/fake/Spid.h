// SPDX-License-Identifier: GPL-3.0-or-later (see LICENSE and NOTICE)
#pragma once
// For throw_test.cpp: SPID's outfit part, as the source of SPID 7.3.3 says it works (SPID/src/Outfits). Only what a load does
// to a living NPC with an outfit from SPID, and when SPID stays out of it.
#include "RE/Skyrim.h"

namespace fake::spid
{
	struct Worn
	{
		RE::BGSOutfit* distributed{ nullptr };
		bool           final{ false };
	};

	inline std::map<RE::FormID, RE::BGSOutfit*> g_initial;  // by NPC record: the plugin's outfit
	inline std::map<RE::FormID, Worn>           g_worn;     // by actor

	// the hook on TESNPC::InitItemImpl (OutfitManager+Papyrus.cpp): the first value stays, also when the game builds the
	// record again. Not for the temporary records of leveled NPCs
	inline void InitItem(const RE::TESNPC& a_npc)
	{
		if (a_npc.defaultOutfit && !a_npc.IsDynamicForm()) {
			g_initial.try_emplace(a_npc.id, a_npc.defaultOutfit);
		}
	}

	// IsSuspendedReplacement (OutfitManager.cpp)
	inline bool Suspended(const RE::Actor* a_actor)
	{
		const auto* npc = a_actor->base;
		if (npc && npc->defaultOutfit) {
			if (const auto it = g_initial.find(npc->id); it != g_initial.end()) {
				return it->second != npc->defaultOutfit;
			}
		}
		return false;
	}

	// ApplyOutfit (OutfitManager.cpp)
	inline bool Apply(RE::Actor* a_actor, const RE::BGSOutfit* a_outfit)
	{
		if (!a_actor->base || !a_actor->base->defaultOutfit || Suspended(a_actor)) {
			return false;
		}
		if (a_actor->worn == a_outfit->id) {
			return true;
		}
		a_actor->RemoveOutfitItems(nullptr);
		if (!a_actor->IsDisabled()) {
			a_actor->carried.insert(a_actor->worn = a_outfit->id);
		}
		return true;
	}

	// SKSE's load callback (OutfitManager+SaveLoad.cpp, Load): after the reset and the save's changes, before kPostLoadGame
	inline void Load()
	{
		for (const auto& [id, worn] : g_worn) {
			auto* actor = RE::TESForm::all.at(id)->As<RE::Actor>();
			if (!worn.final && !actor->IsDead()) {
				Apply(actor, worn.distributed);
			}
		}
	}

	// ProcessUpdateWornGear (OutfitManager+Equip.cpp)
	inline RE::BGSOutfit* WornGear(RE::Actor* a_actor, RE::BGSOutfit* a_outfit)
	{
		const auto it = g_worn.find(a_actor->id);
		return it != g_worn.end() && !Suspended(a_actor) ? it->second.distributed : a_outfit;
	}

	inline void Install()
	{
		g_spid = true;
		g_wornGear = WornGear;
	}
}
