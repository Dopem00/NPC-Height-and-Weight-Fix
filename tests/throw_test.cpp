// SPDX-License-Identifier: GPL-3.0-or-later (see LICENSE and NOTICE)
//
// The real Sizes.cpp on a stand-in for the game. First with exceptions thrown inside it: in SKSE's revert call, in both
// delayed jobs and while a job is handed over. None may get out (SKSE would not catch it and the game would close), and the
// fix must be off afterwards. Then what it does with the clothes of NPCs around the player, with leveled NPCs, with SPID
// dressing the same NPC, and with an Address Library that lacks something. Each case runs in a process of its own. throw_host.h is the part that differs between the single
// plugin and Dopem's Fixes - All in One.
#include "throw_host.h"
#include "Needed.h"
#include "Spid.h"
#include "Sizes.h"

#include <cstdio>
#include <cstdlib>
#include <string>

namespace
{
	using Messaging = SKSE::MessagingInterface;
	using fake::At;

	int g_checks = 0;
	int g_failures = 0;

	void Expect(bool a_ok, const char* a_what)
	{
		++g_checks;
		if (!a_ok) {
			++g_failures;
			std::printf("  FAIL: %s\n", a_what);
		}
	}

	RE::TESNPC                 g_npc;
	std::shared_ptr<RE::Actor> g_actor = std::make_shared<RE::Actor>();

	void Send(std::uint32_t a_type)
	{
		Messaging::Message message{ "SKSE", a_type, 0, nullptr };
		nhwf::sizes::OnMessage(&message);
	}

	void Revert() { SKSE::SerializationInterface::revert(nullptr); }

	void Reset()
	{
		g_npc.height = 1.0f;
		g_npc.weight = 50.0f;
	}

	bool PutBack() { return g_npc.height == 1.3f && g_npc.weight == 10.0f; }
	bool AsReset() { return g_npc.height == 1.0f && g_npc.weight == 50.0f; }

	void RunJobs()
	{
		const auto jobs = std::exchange(SKSE::TaskInterface::jobs, {});
		for (const auto& job : jobs) {
			job();
		}
	}

	void Load()
	{
		Send(Messaging::kPreLoadGame);
		Revert();
		Reset();
		Send(Messaging::kPostLoadGame);
	}

	void Appear()
	{
		const RE::TESObjectLoadedEvent event{ g_actor->id, true };
		if (auto* sink = RE::ScriptEventSourceHolder::GetSingleton()->sink) {
			sink->ProcessEvent(&event, nullptr);
		}
	}

	// runs a_func with the fault switched on. True when nothing got out
	template <class F>
	bool Holds(At a_at, F&& a_func)
	{
		fake::g_at = a_at;
		bool held = true;
		try {
			a_func();
		} catch (...) {
			held = false;
		}
		fake::g_at = At::kNowhere;
		return held;
	}

	std::size_t Count(const std::string& a_text, std::string_view a_what)
	{
		std::size_t n = 0;
		for (auto at = a_text.find(a_what); at != std::string::npos; at = a_text.find(a_what, at + 1)) {
			++n;
		}
		return n;
	}

	RE::BGSOutfit g_plain, g_new, g_script, g_bed;

	void SetUp()
	{
		g_npc.id = 0x100;
		g_actor->id = 0x200;
		g_actor->base = &g_npc;
		RE::TESForm::all = { { g_npc.id, &g_npc }, { g_actor->id, g_actor.get() } };
		RE::TESDataHandler::GetSingleton()->npcs = { &g_npc };
		RE::ProcessLists::GetSingleton()->around = { { g_actor } };
		for (const auto& needed : nhwf::kNeeded) {
			REL::Offset2ID::entries.push_back({ needed.ae, 1 });
		}
		std::filesystem::create_directories("Data/SKSE/Plugins");
		std::ofstream("Data/SKSE/Plugins/versionlib-test.bin") << "x";
		for (RE::FormID id = 0x300; auto* outfit : { &g_plain, &g_new, &g_script, &g_bed }) {
			outfit->id = id++;
			RE::TESForm::all[outfit->id] = outfit;
		}
	}

	// the load made the record new from the plugin and dressed the actor from it, on top of what the save had
	void ResetClothes()
	{
		g_npc.defaultOutfit = &g_plain;
		g_npc.sleepOutfit = nullptr;
		g_actor->carried = { g_new.id, g_plain.id };
		g_actor->worn = g_plain.id;
		g_actor->dressed = 0;
	}

	void LoadClothes()
	{
		Send(Messaging::kPreLoadGame);
		Revert();
		ResetClothes();
		Send(Messaging::kPostLoadGame);
		RunJobs();
	}

	void StartClothes()
	{
		g_npc.defaultOutfit = &g_plain;
		Expect(nhwf::sizes::Start(), "starts");
		Send(Messaging::kDataLoaded);
		g_npc.defaultOutfit = &g_new;
		g_npc.sleepOutfit = &g_bed;
	}

	void RunOutfits()
	{
		SetUp();
		std::ofstream("Data/SKSE/Plugins/NPCHeightWeightFix.ini") << "bDetails=1\n";
		StartClothes();
		LoadClothes();
		Expect(g_npc.defaultOutfit == &g_new && g_npc.sleepOutfit == &g_bed, "both outfits are put back in the record");
		Expect(g_actor->worn == g_new.id && g_actor->carried == std::set{ g_new.id }, "the NPC has it on, and the plugin's is gone");
		Expect(g_actor->dressed == 1 && g_actor->weapons && !fake::g_wrongAddress && g_actor->scaled == 0, "dressed once, with the weapons, not sized");
		Appear();
		RunJobs();
		Expect(g_actor->dressed == 1, "not dressed again when the 3D is there: the plugin's outfit is gone already");

		LoadClothes();
		Expect(g_actor->worn == g_new.id && g_actor->dressed == 1, "the next load: the same");
		g_actor->state.drawn = true;
		LoadClothes();
		Expect(g_actor->dressed == 1 && !g_actor->weapons, "weapon drawn: the weapons are left as they are");

		Send(Messaging::kPreLoadGame);  // nothing is reset this time, and the NPC has the plugin's outfit from somewhere else
		Revert();
		g_actor->carried.insert(g_plain.id);
		Send(Messaging::kPostLoadGame);
		RunJobs();
		Expect(g_actor->dressed == 1, "a load that reset nothing: nobody is dressed");

		g_actor->loaded = false;
		LoadClothes();
		Expect(g_npc.defaultOutfit == &g_new && g_actor->dressed == 0, "no 3D yet: only the record");
		g_actor->loaded = true;
		Appear();
		RunJobs();
		Expect(g_actor->worn == g_new.id && g_actor->dressed == 1, "and dressed when the 3D is there");

		g_actor->dead = true;
		LoadClothes();
		Expect(g_npc.defaultOutfit == &g_new && g_actor->dressed == 0 && g_actor->carried.contains(g_plain.id), "a dead NPC keeps what is on the body");
		g_actor->dead = false;
		g_actor->disabled = true;
		LoadClothes();
		Expect(g_actor->dressed == 0, "nor is a disabled one dressed");
		g_actor->disabled = false;

		Send(Messaging::kPreLoadGame);
		Revert();
		ResetClothes();
		g_actor->carried = { g_script.id };
		g_actor->worn = g_script.id;
		Send(Messaging::kPostLoadGame);
		RunJobs();
		Expect(g_actor->worn == g_script.id && g_actor->dressed == 0, "an NPC another mod dressed without the record: left alone");

		auto& changes = RE::BGSSaveLoadGame::GetSingleton()->changes;
		changes[g_npc.id] = RE::TESNPC::ChangeFlags::kDefaultOutfit;
		LoadClothes();
		Expect(g_npc.defaultOutfit == &g_plain && g_npc.sleepOutfit == &g_bed && g_actor->dressed == 0, "SetOutfit in the save: that outfit stays, the sleep one is back");
		changes[g_npc.id] = RE::TESNPC::ChangeFlags::kSleepOutfit;
		LoadClothes();
		Expect(g_npc.defaultOutfit == &g_new && !g_npc.sleepOutfit && g_actor->dressed == 1, "and the other way round");
		changes.clear();

		std::ofstream("Data/SKSE/Plugins/NPCHeightWeightFix.ini") << "bOutfit=0\n";
		LoadClothes();
		Expect(g_npc.defaultOutfit == &g_plain && g_actor->dressed == 0, "bOutfit=false: nothing");
		Expect(Count(Log(), "outfit 00000300 -> 00000301") >= 1 && Count(Log(), "sleep outfit 00000000 -> 00000303") >= 1, "log: the outfits, with bDetails");
		Expect(Count(Log(), "Dressed 1 NPC again.") >= 4 && Count(Log(), "Off for this session") == 0, "log: how many were dressed again");
	}

	// SkyPatcher gave an outfit to an NPC that has none, or took one away
	void RunNone()
	{
		SetUp();
		Expect(nhwf::sizes::Start(), "starts");
		Send(Messaging::kDataLoaded);
		g_npc.defaultOutfit = &g_new;
		Send(Messaging::kPreLoadGame);
		Revert();
		g_npc.defaultOutfit = nullptr;
		g_actor->carried = { g_new.id };
		Send(Messaging::kPostLoadGame);
		RunJobs();
		Expect(g_npc.defaultOutfit == &g_new && g_actor->worn == g_new.id && g_actor->dressed == 1, "none in the plugin: dressed in the new one");
	}

	void RunTakenAway()
	{
		SetUp();
		StartClothes();
		g_npc.defaultOutfit = nullptr;
		LoadClothes();
		Expect(!g_npc.defaultOutfit && g_actor->worn == 0 && !g_actor->carried.contains(g_plain.id), "none at game start: the plugin's is taken off");
	}

	void SpidLoad()
	{
		Send(Messaging::kPreLoadGame);
		Revert();
		ResetClothes();
		fake::spid::InitItem(g_npc);
		fake::spid::Load();
	}

	void SpidLoadClothes()
	{
		SpidLoad();
		Send(Messaging::kPostLoadGame);
		RunJobs();
	}

	// SPID has an outfit (g_script) for the same NPC. At game start it stays out: the record has another one than the plugin
	void StartSpid()
	{
		SetUp();
		g_npc.defaultOutfit = &g_plain;
		fake::spid::Install();
		fake::spid::InitItem(g_npc);
		StartClothes();
		fake::spid::g_worn[g_actor->id] = { &g_script };
		g_actor->gifts = 4;
		Expect(!fake::spid::Apply(g_actor.get(), &g_script), "SPID leaves an NPC alone who got an outfit at game start");
	}

	void RunSpid()
	{
		StartSpid();
		SpidLoad();
		Expect(g_actor->worn == g_script.id && g_actor->carried == std::set{ g_script.id }, "the load: SPID took every outfit off and put its own on");
		Send(Messaging::kPostLoadGame);
		RunJobs();
		Expect(g_npc.defaultOutfit == &g_new && g_actor->worn == g_new.id && g_actor->carried == std::set{ g_new.id },
			"the NPC has the outfit from game start on again, and SPID's is gone");
		Expect(g_actor->dressed == 1 && g_actor->gifts == 4, "dressed once, the other items are still there");
		Appear();
		RunJobs();
		Expect(g_actor->dressed == 1, "not dressed again when the 3D is there");
		SpidLoadClothes();
		Expect(g_actor->worn == g_new.id && g_actor->dressed == 1, "the next load: the same");

		g_actor->loaded = false;
		SpidLoadClothes();
		Expect(g_actor->worn == g_script.id && g_actor->dressed == 0, "no 3D yet: not dressed");
		g_actor->loaded = true;
		Appear();
		RunJobs();
		Expect(g_actor->worn == g_new.id && g_actor->carried == std::set{ g_new.id } && g_actor->dressed == 1, "and dressed when the 3D is there");

		g_actor->dead = true;
		SpidLoad();
		g_actor->carried = { g_script.id };
		Send(Messaging::kPostLoadGame);
		RunJobs();
		Expect(g_actor->carried == std::set{ g_script.id } && g_actor->dressed == 0, "a dead NPC keeps SPID's on the body");
		g_actor->dead = false;

		fake::spid::g_worn[g_actor->id].final = true;
		SpidLoadClothes();
		Expect(g_actor->worn == g_new.id && g_actor->dressed == 1, "a final outfit, which SPID does not put on in a load: as without SPID");
		fake::spid::g_worn[g_actor->id].final = false;

		Send(Messaging::kPreLoadGame);  // nothing is reset this time
		Revert();
		g_actor->carried = { g_script.id };
		g_actor->dressed = 0;
		Send(Messaging::kPostLoadGame);
		RunJobs();
		Expect(g_actor->dressed == 0 && g_actor->carried == std::set{ g_script.id }, "a load that reset nothing: nobody is dressed");

		auto& changes = RE::BGSSaveLoadGame::GetSingleton()->changes;
		changes[g_npc.id] = RE::TESNPC::ChangeFlags::kDefaultOutfit;
		SpidLoadClothes();
		Expect(g_npc.defaultOutfit == &g_plain && g_actor->worn == g_script.id && g_actor->dressed == 0,
			"SetOutfit back to the plugin's in the save, which gives the NPC to SPID: left alone");
		changes.clear();

		std::ofstream("Data/SKSE/Plugins/NPCHeightWeightFix.ini") << "bOutfit=0\n";
		SpidLoadClothes();
		Expect(g_actor->worn == g_script.id && g_actor->dressed == 0, "bOutfit=false: nothing");
	}

	// SPID is there, but what the NPC has does not look like its load
	void RunSpidOther()
	{
		StartSpid();
		const auto load = [](std::set<RE::FormID> a_carried) {
			SpidLoad();
			g_actor->carried = std::move(a_carried);
			g_actor->worn = 0;
			Send(Messaging::kPostLoadGame);
			RunJobs();
			return g_actor->dressed;
		};
		RE::BGSOutfit other;
		RE::TESForm::all[other.id = 0x310] = &other;
		const std::set two{ g_script.id, other.id }, both{ g_new.id, g_script.id }, bed{ g_bed.id };
		Expect(load(both) == 0 && g_actor->carried == both, "the right outfit is there as well: left alone");
		Expect(load(two) == 0 && g_actor->carried == two, "two other outfits: left alone");
		Expect(load(bed) == 0 && g_actor->carried == bed, "only the sleep outfit: left alone");
		Expect(load({ g_new.id }) == 0, "the right one is on already");
		Expect(load({}) == 0 && g_actor->gifts == 4, "only items without the mark: left alone");
		RE::TESForm::all.erase(g_script.id);
		Expect(load({ g_script.id }) == 0 && g_actor->carried == std::set{ g_script.id }, "an outfit that does not exist: left alone");
	}

	// asleep right at the load: the clothes for the night are not SPID's, whichever sleep outfit they belong to
	void RunSpidAsleep()
	{
		RE::BGSOutfit plugins, saved;
		plugins.id = 0x311;
		g_npc.sleepOutfit = &plugins;
		StartSpid();
		RE::TESForm::all[plugins.id] = &plugins;
		RE::TESForm::all[saved.id = 0x312] = &saved;
		auto&      changes = RE::BGSSaveLoadGame::GetSingleton()->changes;
		const auto load = [&](RE::BGSOutfit& a_record, RE::BGSOutfit& a_on) {
			SpidLoad();
			g_npc.sleepOutfit = &a_record;
			g_actor->carried = { a_on.id };
			Send(Messaging::kPostLoadGame);
			RunJobs();
			return g_actor->carried == std::set{ a_on.id } && g_actor->dressed == 0;
		};
		Expect(load(plugins, g_bed) && g_npc.sleepOutfit == &g_bed, "the sleep outfit from game start: left alone");
		Expect(load(plugins, plugins), "the plugin's sleep outfit: left alone");
		changes[g_npc.id] = RE::TESNPC::ChangeFlags::kSleepOutfit;
		Expect(load(saved, saved) && g_npc.sleepOutfit == &saved, "a sleep outfit from the save: left alone");
		Expect(load(saved, g_bed), "the one from game start, with another in the save: left alone");
		changes.clear();
		Expect(!load(plugins, g_script) && g_actor->worn == g_new.id, "SPID's: taken off");
	}

	// SPID never stays out of a temporary record, so its outfit was on before the load too
	void RunSpidLeveled()
	{
		StartSpid();
		RE::TESNPC               made;
		RE::ExtraLeveledCreature extra{ &g_npc, nullptr };
		made.id = 0xFF000900;
		g_actor->base = &made;
		g_actor->extraList.leveled = &extra;
		Send(Messaging::kPreLoadGame);
		Revert();
		ResetClothes();
		made.defaultOutfit = &g_plain;
		fake::spid::Load();
		Send(Messaging::kPostLoadGame);
		RunJobs();
		Expect(made.defaultOutfit == &g_new && g_npc.defaultOutfit == &g_new, "the records are put back");
		Expect(g_actor->worn == g_script.id && g_actor->carried == std::set{ g_script.id } && g_actor->dressed == 0, "SPID's outfit stays on");
	}

	// nobody set an outfit for this NPC at game start: SPID's is the right one
	void RunSpidAlone()
	{
		StartSpid();
		RE::TESNPC own;
		own.id = 0x120;
		own.defaultOutfit = &g_plain;
		fake::spid::InitItem(own);
		RE::TESForm::all[own.id] = &own;
		g_actor->base = &own;
		SpidLoadClothes();
		Expect(g_npc.defaultOutfit == &g_new && g_actor->worn == g_script.id && g_actor->dressed == 0, "SPID's outfit stays on");
	}

	// the same boots are a piece of the plugin's outfit and of the right one, and the NPC can have a pair of their own
	void RunPieces()
	{
		using Bag = std::vector<RE::Piece>;
		SetUp();
		RE::TESObjectARMO boots, robe, gown, shirt;
		for (RE::FormID id = 0x400; auto* object : { &boots, &robe, &gown, &shirt }) {
			object->id = id++;
		}
		g_plain.pieces = { &robe, &boots };
		g_new.pieces = { &gown, &boots };
		g_plain.outfitItems = { &robe, &boots };
		g_new.outfitItems = { &gown, &boots };
		StartClothes();
		const auto load = [&](Bag a_bag) {
			Send(Messaging::kPreLoadGame);
			Revert();
			ResetClothes();
			g_actor->bag = std::move(a_bag);
			g_npc.container.clear();
		};
		const auto after = [&]() {
			Send(Messaging::kPostLoadGame);
			RunJobs();
			std::ranges::stable_sort(g_actor->bag, {}, [](const RE::Piece& a_piece) { return std::pair{ a_piece.mark, a_piece.object->id }; });
			return g_actor->bag;
		};
		const auto plain = g_plain.id, right = g_new.id;
		const Bag  whole{ { &boots, right, true }, { &gown, right, true } };
		const auto with = [&](Bag a_own) {
			a_own.insert(a_own.end(), whole.begin(), whole.end());
			return a_own;
		};

		load({ { &robe, plain, true }, { &boots, plain, true } });
		Expect(after() == whole, "only the plugin's outfit: the right one is on, each piece once");
		load({ { &robe, plain, true }, { &boots, plain, true }, { &gown, right }, { &boots, right } });
		Expect(after() == whole, "both outfits in the bag: the same");
		load({ { &robe, plain, true }, { &boots, plain, true }, { &gown, right } });
		Expect(after() == whole, "the load lost the right boots: they are back");
		load({ { &robe, plain }, { &boots, plain }, { &gown, right, true } });
		Expect(after() == whole, "the right one half on, the other in the bag: the same");
		load({ { &boots }, { &shirt }, { &robe, plain, true }, { &boots, plain, true } });
		Expect(after() == with({ { &boots }, { &shirt } }), "a pair of their own from play stays");
		load({ { &boots }, { &robe, plain, true }, { &boots, plain }, { &gown, right }, { &boots, right, true } });
		Expect(after() == with({ { &boots } }), "also when the right pair was on");
		load({ { &robe, plain, true }, { &boots, plain, true } });
		g_npc.container[&boots] = 1;
		Expect(after() == whole && g_npc.container[&boots] == 1, "a pair of their own in the record stays");
		load({ { &robe, plain, true }, { &boots, plain, true }, { &shirt, g_bed.id } });
		after();
		Expect(g_actor->HasPieces(g_bed.id) && !g_actor->HasPieces(plain), "the sleep outfit stays");
		Expect(!fake::g_endless && Count(Log(), "are left as they are") == 0, "no call without an end, nothing logged");

		// what is left of the right outfit stays as it is: a piece the player stole is not made again
		load({ { &robe, plain, true }, { &boots, plain, true }, { &boots, right } });
		Expect(after() == Bag{ { &boots, right, true } }, "the gown of the right outfit was stolen: it stays stolen");
		RE::TESLevItem    list, inner;
		RE::TESObjectARMO coat;
		coat.id = 0x410;
		inner.entries = { { &coat }, { &gown } };
		list.entries = { { &inner }, { &list } };  // a list that holds itself must not hang either
		g_new.outfitItems = { &list, &boots };
		load({ { &robe, plain, true }, { &boots, plain, true }, { &coat, right }, { &boots, right } });
		auto now = after();
		Expect(std::ranges::count(now, RE::Piece{ &gown, right, true }) == 0 && now.size() == 2, "a leveled outfit is not rolled again");
		g_new.pieces = { &coat, &boots };
		load({ { &robe, plain, true }, { &boots, plain, true }, { &coat, right } });
		Expect(after() == Bag{ { &boots, right, true }, { &coat, right, true } }, "a leveled outfit that lost its boots gets them back");
		g_new.outfitItems = { &gown, &boots };
		g_new.pieces = { &gown, &boots };

		// more marks than items: the game would never come back from it
		load({ { &robe, plain, true }, { &boots, plain, true }, { &boots, plain, false, false } });
		Expect(after().size() == 3 && !fake::g_endless && g_actor->dressed == 0, "marked twice, there once: left as it is");
		Expect(g_npc.defaultOutfit == &g_new && Count(Log(), "are left as they are, 00000400 is marked 2 times and there are 1") == 1,
			"the record is put back, log: which item");
		load({ { &robe, plain, true }, { &boots, plain, true }, { &gown, right }, { &gown, right, false, false } });
		after();
		Expect(!fake::g_endless && !g_actor->HasPieces(plain) && g_actor->dressed == 1, "the same in the right outfit: only the plugin's goes");
	}

	// a child keeps the plugin's clothes when the outfit from game start would leave the body without any
	void RunChildTakenAway()
	{
		RE::TESRace race;
		race.child = true;
		SetUp();
		g_npc.race = &race;
		StartClothes();
		g_npc.defaultOutfit = nullptr;
		LoadClothes();
		Expect(g_npc.defaultOutfit == &g_plain, "none at game start: the record keeps the plugin's outfit");
		Expect(g_actor->worn == g_plain.id && g_actor->carried.contains(g_plain.id) && g_actor->dressed == 0, "nothing is taken off");
	}

	void RunChild()
	{
		using Bag = std::vector<RE::Piece>;
		RE::TESRace race;
		race.child = true;
		RE::TESObjectARMO boots, robe, tunic;
		RE::TESLevItem    list;
		for (RE::FormID id = 0x400; auto* object : { &boots, &robe, &tunic }) {
			object->id = id++;
		}
		robe.body = tunic.body = true;
		SetUp();
		g_npc.race = &race;
		g_plain.outfitItems = { &robe, &boots };
		g_plain.pieces = { &robe, &boots };
		g_bed.outfitItems = { &boots };
		StartClothes();
		const auto load = [&](std::vector<RE::TESForm*> a_items, Bag a_left = {}) {
			g_new.outfitItems = std::move(a_items);
			g_new.pieces = { &tunic, &boots };
			Send(Messaging::kPreLoadGame);
			Revert();
			ResetClothes();
			g_actor->carried.clear();
			g_actor->worn = 0;
			g_actor->bag = { { &robe, g_plain.id, true }, { &boots, g_plain.id, true } };
			g_actor->bag.insert(g_actor->bag.end(), a_left.begin(), a_left.end());
			Send(Messaging::kPostLoadGame);
			RunJobs();
		};
		const auto dressed = [&]() { return g_actor->dressed == 0 && !g_actor->bag.empty() && g_actor->bag[0] == RE::Piece{ &robe, g_plain.id, true }; };
		const auto kept = [&]() { return g_npc.defaultOutfit == &g_plain && dressed(); };
		const auto changed = [&]() {
			return g_npc.defaultOutfit == &g_new && !g_actor->HasPieces(g_plain.id) && std::ranges::count(g_actor->bag, RE::Piece{ &tunic, g_new.id, true }) == 1;
		};
		load({});
		Expect(kept(), "an empty outfit: the plugin's stays on");
		Expect(!g_npc.sleepOutfit, "a sleep outfit of boots only is not put back");
		load({ &boots });
		Expect(kept(), "boots only: the plugin's stays on");
		load({ &tunic, &boots });
		Expect(changed(), "clothes for the body: on");
		load({ &tunic }, { { &boots, g_new.id } });
		Expect(changed(), "only boots of it are left: all of it is made again");
		load({ &tunic }, { { &boots, g_new.id, false, false }, { &boots, g_new.id, false, false } });
		Expect(dressed(), "the same and it cannot be made again: nothing is taken off");

		list.entries = { { &tunic } };
		load({ &list });
		Expect(changed(), "a leveled list that always gives clothes: on");
		list.chanceNone = 10;
		load({ &list });
		Expect(kept(), "one that can give nothing: the plugin's stays on");
		list.chanceNone = 0;
		list.entries = { { &tunic, 1, 20 } };
		load({ &list });
		Expect(kept(), "one that gives nothing at a low level: the same");
		list.entries = { { &tunic }, { &boots } };
		load({ &list });
		Expect(kept(), "one that can give boots only: the same");
		list.llFlags = RE::TESLeveledList::kUseAll;
		load({ &list });
		Expect(changed(), "one that gives both: on");
		list.llFlags = {};
		list.entries = { { &list } };
		load({ &list });
		Expect(kept(), "a list that holds only itself: the plugin's stays on");
	}

	// a leveled NPC: placed base -> leveled list -> picked NPC, sizes and clothes from different records
	void RunLeveled()
	{
		using enum RE::ACTOR_BASE_DATA::TEMPLATE_USE_FLAG;
		SetUp();
		RE::TESLevCharacter      list;
		RE::TESNPC               placed, tall, dressed, made;
		RE::ExtraLeveledCreature extra{ &placed, &g_npc };
		for (RE::FormID id = 0x110; auto* npc : { &placed, &tall, &dressed }) {
			npc->id = id++;
			npc->defaultOutfit = &g_plain;
			RE::TESForm::all[npc->id] = npc;
			RE::TESDataHandler::GetSingleton()->npcs.push_back(npc);
		}
		placed.actorData.templateUseFlags.set = { kInventory };  // its own size, the clothes from the list
		placed.baseTemplateForm = &list;
		g_npc.actorData.templateUseFlags.set = { kInventory };  // the picked NPC has its clothes from another one
		g_npc.baseTemplateForm = &dressed;
		made.id = 0xFF000900;
		g_actor->base = &made;
		g_actor->extraList.leveled = &extra;

		StartClothes();
		g_npc.defaultOutfit = &g_script;  // not what this actor gets: the picked NPC's own field is not used
		g_npc.height = 1.2f;              // nor its size
		placed.height = 0.9f;
		dressed.defaultOutfit = &g_new;
		const auto load = [&]() {
			Send(Messaging::kPreLoadGame);
			Revert();
			for (auto* npc : { &placed, &dressed, &g_npc, &made }) {
				npc->height = 1.0f;
				npc->defaultOutfit = &g_plain;
			}
			g_actor->carried = { g_plain.id };
			g_actor->worn = g_plain.id;
			g_actor->dressed = g_actor->scaled = 0;
			Send(Messaging::kPostLoadGame);
			RunJobs();
		};
		load();
		Expect(made.height == 0.9f && g_actor->scaled == 1, "its size comes from the placed record");
		Expect(made.defaultOutfit == &g_new && g_actor->worn == g_new.id && g_actor->dressed == 1, "its clothes from the end of the chain");
		RE::BGSSaveLoadGame::GetSingleton()->changes[made.id] = RE::TESNPC::ChangeFlags::kDefaultOutfit;
		load();
		Expect(made.defaultOutfit == &g_plain && dressed.defaultOutfit == &g_new && g_actor->dressed == 0 && g_actor->scaled == 1,
			"SetOutfit on this one NPC in the save: it keeps that");
		RE::BGSSaveLoadGame::GetSingleton()->changes = { { dressed.id, RE::TESNPC::ChangeFlags::kDefaultOutfit } };
		load();
		Expect(made.defaultOutfit == &g_plain && dressed.defaultOutfit == &g_plain && g_actor->dressed == 0, "or on the record behind it: the same");
	}

	// Address Library files without what the outfits need (AE 1.6.317 to 1.6.353), then without something all need
	void RunMissing(std::uint64_t a_id)
	{
		SetUp();
		std::erase_if(REL::Offset2ID::entries, [&](const auto& a_entry) { return a_entry.id == a_id; });
		if (a_id != 418622) {
			Expect(!nhwf::sizes::Start() && !SKSE::SerializationInterface::revert, "an address all need is missing: stays off");
			Expect(Count(Log(), "Not active: 1 of ") == 1, "log: which one");
			return;
		}
		StartClothes();
		g_npc.height = 1.3f;
		Send(Messaging::kPreLoadGame);
		Revert();
		g_npc.height = 1.0f;
		ResetClothes();
		Send(Messaging::kPostLoadGame);
		RunJobs();
		Expect(g_npc.height == 1.3f && g_actor->scaled == 1, "the height is put back");
		Expect(g_npc.defaultOutfit == &g_plain && g_actor->dressed == 0, "the outfit is not");
		Expect(Count(Log(), "Heights and weights only: UpdateWornGear is not in") == 1 && Count(Log(), "1 height, 0 weights and 0 outfits were set") == 1, "log: says so");
	}

	void RunCase(const std::string& a_case)
	{
		SetUp();
		// one load without a fault first: the stand-in works, and there is something to break
		Expect(nhwf::sizes::Start() && SKSE::SerializationInterface::revert, "starts and sets the revert call");
		Send(Messaging::kDataLoaded);
		g_npc.height = 1.3f;
		g_npc.weight = 10.0f;
		Load();
		Expect(PutBack(), "a load: height and weight are put back");
		RunJobs();
		Expect(g_actor->scaled == 1, "the job for the NPCs around the player sizes the NPC");
		Appear();
		RunJobs();
		Expect(g_actor->scaled == 2, "the job for a loaded NPC sizes the NPC");
		Expect(Count(Log(), "Save loaded") == 1 && Count(Log(), "Off for this session") == 0, "log: the load, no error");

		std::string where = "SKSE's revert call failed (bad allocation)";
		if (a_case == "nothing thrown") {
			Revert();
			Reset();
			Load();
			Expect(PutBack(), "quit to the main menu, then a load: put back again");
			return;
		}
		if (a_case == "revert call") {
			Expect(Holds(At::kRecordLookup, Revert), "nothing gets out");
		} else if (a_case == "revert call, no std::exception") {
			fake::g_number = true;
			where = "SKSE's revert call failed (unknown exception)";
			Expect(Holds(At::kRecordLookup, Revert), "nothing gets out");
		} else if (a_case == "revert call, and the log fails too") {
			BreakLog(true);
			Expect(Holds(At::kRecordLookup, Revert), "nothing gets out");
			BreakLog(false);
			where.clear();
		} else if (a_case == "job for the NPCs around the player") {
			where = "the update of the NPCs around the player failed (bad allocation)";
			Load();
			Expect(Holds(At::kActorList, RunJobs), "nothing gets out");
		} else if (a_case == "job for a loaded NPC") {
			where = "the update of a loaded NPC failed (bad allocation)";
			Appear();
			Expect(Holds(At::kActorLookup, RunJobs), "nothing gets out");
		} else if (a_case == "handing over a job") {
			where = "a loaded NPC failed (bad allocation)";
			Expect(Holds(At::kQueue, Appear), "nothing gets out");
		} else {
			Expect(false, "a known case");
		}
		Expect(fake::g_thrown == 1, "the exception was thrown, once");
		Expect(Count(Log(), "Off for this session: ") == (where.empty() ? 0u : 1u) && Count(Log(), where) >= 1, "log: one line that says where");

		// off: the next loads, new games and loaded NPCs change nothing, and no lock is left behind
		const int scaled = g_actor->scaled;
		Load();
		Send(Messaging::kNewGame);
		Appear();
		Expect(SKSE::TaskInterface::jobs.empty(), "off: no more jobs");
		Expect(AsReset() && g_actor->scaled == scaled, "off: nothing is changed any more");
		Expect(Count(Log(), "Off for this session: ") <= 1, "log: no second line");
	}
}

int main(int argc, char** argv)
{
	if (argc == 3) {
		std::filesystem::current_path(argv[1]);
		if (const std::string name = argv[2]; name == "outfits") {
			RunOutfits();
		} else if (name == "an outfit for an NPC without one") {
			RunNone();
		} else if (name == "an outfit taken away") {
			RunTakenAway();
		} else if (name == "a child, an outfit taken away") {
			RunChildTakenAway();
		} else if (name == "a child, outfits without clothes") {
			RunChild();
		} else if (name == "leveled NPCs") {
			RunLeveled();
		} else if (name == "a pair in two outfits") {
			RunPieces();
		} else if (name == "SPID dresses the same NPC") {
			RunSpid();
		} else if (name == "SPID and other outfits") {
			RunSpidOther();
		} else if (name == "SPID and an NPC asleep") {
			RunSpidAsleep();
		} else if (name == "SPID and a leveled NPC") {
			RunSpidLeveled();
		} else if (name == "an outfit from SPID only") {
			RunSpidAlone();
		} else if (name == "no address for the outfits") {
			RunMissing(418622);
		} else if (name == "no address for all") {
			RunMissing(19665);
		} else {
			RunCase(name);
		}
		std::printf("  %d checks, %d failed\n", g_checks, g_failures);
		return g_failures ? 1 : 0;
	}
	int        failed = 0, cases = 0;
	const auto root = std::filesystem::temp_directory_path() / std::format("nhwf_throw_test_{}", std::chrono::steady_clock::now().time_since_epoch().count());
	const auto self = std::filesystem::absolute(argv[0]).string();
	for (const std::string name : { "nothing thrown", "revert call", "revert call, no std::exception", "revert call, and the log fails too",
			 "job for the NPCs around the player", "job for a loaded NPC", "handing over a job", "outfits", "an outfit for an NPC without one",
			 "an outfit taken away", "a child, an outfit taken away", "a child, outfits without clothes", "leveled NPCs", "a pair in two outfits", "SPID dresses the same NPC", "SPID and other outfits", "SPID and an NPC asleep", "SPID and a leveled NPC",
			 "an outfit from SPID only", "no address for the outfits", "no address for all" }) {
		const auto folder = root / std::to_string(++cases);
		std::filesystem::create_directories(folder);
		std::printf("-- %s\n", name.c_str());
		std::fflush(stdout);
		// cmd takes the outer quotes off
		failed += std::system(std::format("\"\"{}\" \"{}\" \"{}\"\"", self, folder.string(), name).c_str()) != 0;
	}
	std::error_code ec;
	std::filesystem::remove_all(root, ec);
	std::printf("%d cases, %d failed\n", cases, failed);
	return failed ? 1 : 0;
}
