// NPC Height and Weight Fix - SPDX-License-Identifier: GPL-3.0-or-later (see LICENSE and NOTICE)
//
// Runs the rule, the log line, the settings reader and the address check without the game. scripts/test.ps1 builds and
// runs it, or: cl /std:c++latest /EHsc /W4 /utf-8 /nologo tests\sizes_test.cpp && sizes_test.exe
#include "../src/Book.h"
#include "../src/Needed.h"
#include "../src/Settings.h"

#include <cstdio>
#include <limits>
#include <map>
#include <set>
#include <sstream>

namespace
{
	int g_failed = 0;
	int g_passed = 0;

	void Expect(bool a_ok, const std::string& a_what)
	{
		++(a_ok ? g_passed : g_failed);
		if (!a_ok) {
			std::printf("FAIL: %s\n", a_what.c_str());
		}
	}

	bool Near(float a_left, float a_right) { return std::abs(a_left - a_right) < 0.00001f; }

	using Records = std::map<std::uint32_t, nhwf::Values>;

	// a small stand-in for the game: records, their plugin values, and the clean-up that rebuilds the changed records
	struct FakeGame
	{
		Records                 file;
		Records                 now;
		std::set<std::uint32_t> changed;  // records the running game changed: rebuilt by the next clean-up
		Records                 saved;    // outfits a script changed (SetOutfit) in the save that is loaded next
		nhwf::Book              book;

		// a_late: the file values are read after the patch (the two DLLs in the wrong order)
		void Start(const Records& a_file, const Records& a_patch, bool a_late = false)
		{
			file = now = a_file;
			if (!a_late) {
				NoteFile();
			}
			Set(a_patch);
			if (a_late) {
				NoteFile();
			}
		}

		void NoteFile()
		{
			for (const auto& [id, values] : now) {
				book.NoteFile(id, values);
			}
		}

		void NoteStart()
		{
			if (!book.Closed()) {
				for (const auto& [id, values] : now) {
					book.NoteStart(id, values);
				}
				book.CloseStart();
			}
		}

		// a mod or a script during play
		void Set(const Records& a_values)
		{
			for (const auto& [id, values] : a_values) {
				now[id] = values;
			}
		}

		void Look()
		{
			book.Look([this](std::uint32_t a_id, nhwf::Values& a_now) {
				const auto it = now.find(a_id);
				if (it == now.end()) {
					return false;
				}
				a_now = it->second;
				return true;
			});
		}

		// what the game does to end a session: SKSE's revert call, then the rebuild
		void CleanUp()
		{
			Look();
			for (const auto id : changed) {
				now[id] = file[id];
			}
			changed.clear();
		}

		void QuitToMainMenu() { CleanUp(); }

		nhwf::Tally PutBack(nhwf::Keep a_keep = {})
		{
			nhwf::Tally tally;
			book.PutBack(a_keep, [&](std::uint32_t a_id, auto&& a_check) {
				if (const auto it = now.find(a_id); it != now.end()) {
					tally.Add(a_check(it->second, [&](bool a_sleep) { return Saved(a_id, a_sleep); }), std::format("NPC{}", a_id));
				}
			});
			return tally;
		}

		// 0 in saved: that outfit has no change of its own in the save
		bool Saved(std::uint32_t a_id, bool a_sleep) const
		{
			const auto it = saved.find(a_id);
			return it != saved.end() && (a_sleep ? it->second.sleep : it->second.outfit) != 0;
		}

		// a_during: what other mods set from their own save data while the save loads
		nhwf::Tally Load(const Records& a_during = {}, nhwf::Keep a_keep = {})
		{
			NoteStart();  // kPreLoadGame
			Look();
			CleanUp();
			for (const auto& [id, values] : saved) {
				now[id].outfit = values.outfit ? values.outfit : now[id].outfit;
				now[id].sleep = values.sleep ? values.sleep : now[id].sleep;
			}
			Set(a_during);
			return PutBack(a_keep);  // kPostLoadGame
		}

		nhwf::Tally NewGame()
		{
			NoteStart();
			saved.clear();
			return book.Looked() ? PutBack() : nhwf::Tally{};
		}
	};

	void TestJudge()
	{
		using enum nhwf::Verdict;
		const nhwf::Value value{ 0.85f, 1.0f };
		Expect(value.Judge(0.85f) == kAsNoted, "same as noted");
		Expect(value.Judge(1.0f) == kRevert, "back at the file value");
		Expect(nhwf::Value{ 0.85f, 1.0f, true }.Judge(1.0f) == kLeft, "at the file value before the clean-up already");
		Expect(value.Judge(1.2f) == kRuntime, "another value");
		Expect(nhwf::Value{ 1.0f, 1.0f }.Judge(1.0f) == kAsNoted, "never patched");
		Expect(nhwf::Value{ 1.0f, 1.0f }.Judge(1.1f) == kRuntime, "never patched, changed later");
		Expect(value.Judge(std::numeric_limits<float>::quiet_NaN()) == kRuntime, "not a number is left alone");
		Expect(value.Judge(0.85004f) == kAsNoted, "rounding");
	}

	void TestLoads()
	{
		FakeGame game;
		game.Start({ { 4, { 1.0f, 20.0f } }, { 1, { 1.0f, 50.0f } }, { 2, { 1.0f, 30.0f } }, { 3, { 1.03f, 0.0f } } },
			{ { 1, { 0.8547f, 50.0f } }, { 2, { 1.1f, 100.0f } }, { 3, { 0.95f, 0.0f } } });
		auto tally = game.Load();
		Expect(game.book.HeightsSet() == 3 && game.book.WeightsSet() == 1, "game start: 3 heights, 1 weight");
		Expect(tally.npcs == 0 && tally.left == 0, "first load of a session: nothing to do");

		game.changed = { 1, 2, 4 };
		tally = game.Load();
		Expect(tally.heights == 2 && tally.weights == 1 && tally.npcs == 2 && tally.left == 0, "second load: 2 heights and 1 weight back");
		Expect(Near(game.now[1].height, 0.8547f), "NPC1 has the patched height again");
		Expect(Near(game.now[2].height, 1.1f) && Near(game.now[2].weight, 100.0f), "NPC2 has the patched height and weight again");
		Expect(Near(game.now[4].height, 1.0f) && Near(game.now[4].weight, 20.0f), "NPC4 was never patched and stays at the plugin value");
		Expect(game.book.Find(1)->heightReverted && !game.book.Find(3)->heightReverted, "only the reset NPCs are marked for a new size");

		tally = game.Load();
		Expect(tally.npcs == 0 && !game.book.Find(1)->heightReverted, "third load with no change: nothing, and the marks are cleared");
		for (int i = 0; i < 10; ++i) {
			game.changed = { 1, 2 };
			game.Load();
		}
		Expect(Near(game.now[1].height, 0.8547f) && Near(game.now[2].weight, 100.0f), "ten more loads: no drift");
	}

	// notes only for NPCs that something resized at game start
	void TestLight()
	{
		FakeGame game;
		Records  file;
		for (std::uint32_t id = 1; id <= 1000; ++id) {
			file[id] = { 1.0f, 50.0f };
		}
		game.Start(file, { { 7, { 0.9f, 50.0f } }, { 8, { 1.0f, 80.0f } } });
		Expect(game.book.FileValues() == 1000 && game.book.Size() == 0, "at data load: every plugin value");
		game.NoteStart();
		Expect(game.book.FileValues() == 0 && game.book.Size() == 2, "after the first look: two notes, the rest freed");
		Expect(game.book.Find(7) && game.book.Find(8) && !game.book.Find(9), "and they are the two resized NPCs");

		std::size_t visited = 0;
		game.Look();
		game.book.PutBack({}, [&](std::uint32_t, auto&&) { ++visited; });
		Expect(visited == 2, "a load goes over the two notes only");

		FakeGame none;
		none.Start(file, {});
		none.changed = { 1, 2 };
		none.Load();
		Expect(none.book.Closed() && none.book.Size() == 0 && none.book.FileValues() == 0, "nothing resized at game start: nothing kept");
	}

	void TestLeavesOthersAlone()
	{
		FakeGame game;
		game.Start({ { 1, { 1.0f, 50.0f } }, { 2, { 1.0f, 50.0f } } }, { { 1, { 0.9f, 80.0f } } });
		game.Load();
		auto tally = game.Load({ { 1, { 1.3f, 65.0f } }, { 2, { 1.2f, 50.0f } } });
		Expect(tally.npcs == 0 && tally.left == 2, "two values another mod set are counted and left");
		Expect(Near(game.now[1].height, 1.3f) && Near(game.now[1].weight, 65.0f) && Near(game.now[2].height, 1.2f), "and not changed");

		tally = game.Load({ { 1, { 1.0f, 65.0f } } });
		Expect(tally.heights == 1 && tally.weights == 0 && Near(game.now[1].height, 0.9f) && Near(game.now[1].weight, 65.0f),
			"what is left of the exception: the plugin value set by a mod while the save loads looks like a reset");
	}

	// a mod sets exactly the plugin value during play
	void TestSetInPlay()
	{
		FakeGame game;
		game.Start({ { 1, { 1.0f, 50.0f } }, { 2, { 1.0f, 50.0f } }, { 3, { 1.0f, 50.0f } } },
			{ { 1, { 0.9f, 80.0f } }, { 2, { 0.9f, 80.0f } }, { 3, { 0.9f, 80.0f } } });
		game.Load();

		game.Set({ { 1, { 1.0f, 50.0f } } });  // both values, by a mod
		game.changed = { 1, 2 };               // the load rebuilds NPC1 and NPC2
		auto tally = game.Load();
		Expect(Near(game.now[1].height, 1.0f) && Near(game.now[1].weight, 50.0f), "set in play, then a load: left alone");
		Expect(Near(game.now[2].height, 0.9f) && Near(game.now[2].weight, 80.0f), "reset by the same load on another NPC: put back");
		Expect(tally.heights == 1 && tally.weights == 1 && tally.left == 2 && !game.book.Find(1)->heightReverted, "and counted so");

		game.changed = { 1, 2 };
		game.Load();
		game.changed = { 1, 2 };
		tally = game.Load();
		Expect(Near(game.now[1].height, 1.0f) && Near(game.now[2].height, 0.9f) && tally.left == 2, "second and third load after it: the same");

		game.Set({ { 1, { 0.9f, 80.0f } } });  // the mod takes its change back
		game.changed = { 1 };
		tally = game.Load();
		Expect(tally.heights == 1 && Near(game.now[1].height, 0.9f), "at the start value again: the next reset is put back");

		game.Set({ { 3, { 1.0f, 80.0f } } });  // the height by a mod, the weight still from game start
		game.changed = { 3 };
		tally = game.Load();
		Expect(Near(game.now[3].height, 1.0f) && Near(game.now[3].weight, 80.0f) && tally.heights == 0 && tally.weights == 1,
			"one NPC: height left alone, weight put back");
	}

	// quitting to the main menu resets the records before the next kPreLoadGame
	void TestMainMenu()
	{
		const Records file{ { 1, { 1.0f, 50.0f } }, { 2, { 1.0f, 50.0f } } };
		const Records patch{ { 1, { 0.9f, 80.0f } }, { 2, { 0.9f, 80.0f } } };
		FakeGame      game;
		game.CleanUp();  // the game's own clean-up while it starts: before any note
		game.Start(file, patch);
		game.CleanUp();
		game.Load();

		game.Set({ { 1, { 1.0f, 80.0f } } });
		game.changed = { 1, 2 };
		game.QuitToMainMenu();
		Expect(Near(game.now[2].height, 1.0f), "the main menu reset NPC2");
		auto tally = game.Load();
		Expect(Near(game.now[2].height, 0.9f) && Near(game.now[2].weight, 80.0f), "quit to the main menu, then a load: put back");
		Expect(Near(game.now[1].height, 1.0f) && Near(game.now[1].weight, 80.0f) && tally.left == 1, "and the height a mod set stays");

		game.changed = { 2 };
		game.QuitToMainMenu();
		tally = game.NewGame();
		Expect(tally.heights == 1 && Near(game.now[2].height, 0.9f) && Near(game.now[1].height, 1.0f), "quit to the main menu, then a new game: the same");
		game.QuitToMainMenu();
		game.QuitToMainMenu();
		game.Load();
		Expect(Near(game.now[2].height, 0.9f) && Near(game.now[1].height, 1.0f), "two clean-ups in a row: the same");

		FakeGame fresh;
		fresh.Start(file, patch);
		tally = fresh.NewGame();
		Expect(tally.npcs == 0 && fresh.book.Size() == 2, "a new game first: only the notes are taken");
		fresh.changed = { 1 };
		fresh.QuitToMainMenu();
		tally = fresh.Load();
		Expect(tally.heights == 1 && tally.weights == 1, "and the first load after it puts back what the main menu reset");
	}

	// a temporary record of a leveled NPC follows the note of the record its values come from
	void TestLeveled()
	{
		FakeGame game;
		game.Start({ { 1, { 1.0f, 50.0f } }, { 2, { 1.0f, 50.0f } } }, { { 1, { 0.9f, 80.0f } }, { 2, { 0.9f, 80.0f } } });
		game.Load();
		game.Set({ { 1, { 1.0f, 80.0f } } });
		game.changed = { 1, 2 };
		game.CleanUp();
		nhwf::Values left = game.now[1];  // the temporary records are made while the save loads
		nhwf::Values reset = game.now[2];
		game.PutBack();
		const auto none = [](bool) { return false; };
		auto       out = game.book.Find(1)->ApplyToCopy(left, {}, none);
		Expect(out.height == nhwf::Verdict::kLeft && Near(left.height, 1.0f), "leveled NPC of a record left alone: its height stays");
		Expect(out.weight == nhwf::Verdict::kRevert && Near(left.weight, 80.0f), "and its weight is put back");
		out = game.book.Find(2)->ApplyToCopy(reset, {}, none);
		Expect(out.height == nhwf::Verdict::kRevert && Near(reset.height, 0.9f) && Near(reset.weight, 80.0f), "leveled NPC of a reset record: put back");
	}

	void TestSwitchesAndOrder()
	{
		FakeGame game;
		game.Start({ { 1, { 1.0f, 50.0f } } }, { { 1, { 0.9f, 80.0f } } });
		game.Load();
		game.changed = { 1 };
		auto tally = game.Load({}, { false, true });
		Expect(tally.heights == 0 && tally.weights == 1 && Near(game.now[1].height, 1.0f), "bHeight=false leaves the height");
		tally = game.Load({}, { false, true });
		Expect(tally.heights == 0 && tally.left == 0 && Near(game.now[1].height, 1.0f), "and at the next load too");
		tally = game.Load();
		Expect(tally.heights == 1 && Near(game.now[1].height, 0.9f), "switched on again: the next load puts it back");
		game.changed = { 1 };
		tally = game.Load({}, { false, false });
		Expect(tally.npcs == 0 && Near(game.now[1].height, 1.0f) && Near(game.now[1].weight, 50.0f), "both off: nothing is written");
		game.Load();
		game.Set({ { 1, { 1.0f, 80.0f } } });
		game.Load({}, { false, true });
		game.Load();
		Expect(Near(game.now[1].height, 1.0f), "set by a mod, a load with the switch off, a load with it on: still left alone");

		FakeGame late;
		late.Start({ { 1, { 1.0f, 50.0f } } }, { { 1, { 0.9f, 80.0f } } }, true);
		late.Load();
		late.changed = { 1 };
		tally = late.Load();
		Expect(late.book.Size() == 0 && tally.npcs == 0 && Near(late.now[1].height, 1.0f), "file values read after SkyPatcher: nothing is ever written");

		nhwf::Book book;
		book.NoteStart(7, { 0.9f, 80.0f });
		Expect(!book.Find(7), "no file value: no note");

		FakeGame gone;
		gone.Start({ { 1, { 1.0f, 50.0f } } }, { { 1, { 0.9f, 80.0f } } });
		gone.Load();
		gone.now.clear();
		Expect(gone.Load().npcs == 0, "a record that is not there any more: skipped");

		// SKSE loads the DLLs, and so calls them, in the order of their file names: ours have to come before SkyPatcher's
		const auto before = [](std::string a_left, std::string a_right) {
			const auto lower = [](std::string& a_text) {
				for (auto& c : a_text) {
					c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
				}
			};
			lower(a_left);
			lower(a_right);
			return a_left < a_right;
		};
		Expect(before("NPCHeightWeightFix.dll", "SkyPatcher.dll") && before("DopemFixes.dll", "SkyPatcher.dll"), "both DLL names sort before SkyPatcher.dll");
	}

	// outfits: the plugin's, the one from game start, and what a script picked
	constexpr nhwf::ID kPlain = 0x1000, kNew = 0x2000, kScript = 0x3000, kSleep = 0x4000;

	void TestOutfits()
	{
		const nhwf::Values file{ 1.0f, 50.0f, kPlain };
		const nhwf::Values patch{ 1.0f, 50.0f, kNew, kSleep };
		FakeGame           game;
		game.Start({ { 1, file }, { 2, file }, { 3, file } }, { { 1, patch }, { 2, patch } });
		auto tally = game.Load();
		Expect(game.book.Size() == 2 && game.book.OutfitsSet() == 4 && game.book.HeightsSet() == 0, "game start: 2 NPCs with 2 outfits each");
		Expect(tally.npcs == 0 && tally.left == 0, "outfits, first load: nothing to do");

		game.changed = { 1, 3 };
		tally = game.Load();
		Expect(tally.outfits == 2 && tally.npcs == 1 && tally.left == 0 && tally.heights == 0, "second load: both outfits of NPC1 back");
		Expect(game.now[1].outfit == kNew && game.now[1].sleep == kSleep && game.now[3].outfit == kPlain, "and the NPC nobody dressed stays");
		Expect(game.book.Find(1)->outfit.reverted && !game.book.Find(2)->outfit.reverted && !game.book.Find(1)->heightReverted, "only NPC1 is dressed again");
		tally = game.Load();
		Expect(tally.npcs == 0 && !game.book.Find(1)->outfit.reverted, "third load with no change: nothing");

		// SetOutfit by a script: in the save, so it comes back with it
		game.changed = { 1, 2 };
		game.saved = { { 1, { 0, 0, kScript } }, { 2, { 0, 0, kPlain } } };
		tally = game.Load();
		Expect(game.now[1].outfit == kScript && game.now[2].outfit == kPlain, "a script's outfits from the save stay, also the plugin's own");
		Expect(game.now[1].sleep == kSleep && game.now[2].sleep == kSleep && tally.outfits == 2 && tally.left == 2, "their sleep outfits are put back");
		Expect(!game.book.Find(1)->outfit.reverted && !game.book.Find(2)->outfit.reverted, "and nobody is dressed again for it");
		auto copy = game.now[2];
		copy.sleep = 0;
		const auto none = [](bool) { return false; };
		auto       out = game.book.Find(2)->ApplyToCopy(copy, {}, none);
		Expect(out.outfit == nhwf::Verdict::kAsNoted && copy.outfit == kPlain, "a leveled NPC made from it: the script's outfit stays");
		Expect(out.sleep == nhwf::Verdict::kRevert && copy.sleep == kSleep, "and the sleep outfit is put back");

		// another save, made before the script did anything
		game.changed = { 1, 2 };
		game.saved.clear();
		tally = game.Load();
		Expect(game.now[1].outfit == kNew && game.now[2].outfit == kNew && tally.outfits == 4 && tally.left == 0, "an older save: the start outfits are back");
		copy = file;
		out = game.book.Find(2)->ApplyToCopy(copy, {}, none);
		Expect(out.outfit == nhwf::Verdict::kRevert && copy.outfit == kNew, "a leveled NPC made from it: put back");
		copy = file;
		out = game.book.Find(2)->ApplyToCopy(copy, {}, [](bool a_sleep) { return !a_sleep; });
		Expect(out.outfit == nhwf::Verdict::kLeft && copy.outfit == kPlain && copy.sleep == kSleep, "unless its own outfit is in the save");

		game.Load();
		copy = file;
		out = game.book.Find(2)->ApplyToCopy(copy, {}, none);
		Expect(!out.Any() && copy.outfit == kPlain && copy.sleep == 0, "nor when this load did not reset the record behind it");

		game.changed = { 1 };
		game.QuitToMainMenu();
		tally = game.NewGame();
		Expect(tally.outfits == 2 && game.now[1].outfit == kNew, "main menu, then a new game: put back");

		// the switch
		game.changed = { 1 };
		tally = game.Load({}, { true, true, false });
		Expect(tally.npcs == 0 && tally.left == 0 && game.now[1].outfit == kPlain && game.now[1].sleep == 0, "bOutfit=false leaves the outfits");
		tally = game.Load();
		Expect(tally.outfits == 2 && game.now[1].outfit == kNew && game.now[1].sleep == kSleep, "switched on again: the next load puts them back");
	}

	void TestOutfitsAndNone()
	{
		// from nothing to an outfit, from an outfit to nothing, a height only, and an outfit made at run time
		constexpr nhwf::ID kMade = 0xFF000800;
		FakeGame           game;
		game.Start({ { 1, { 1.0f, 50.0f, 0 } }, { 2, { 1.0f, 50.0f, kPlain } }, { 3, { 1.0f, 50.0f, kPlain } }, { 4, { 1.0f, 50.0f, kPlain } },
					   { 5, { 1.0f, 50.0f, kPlain } } },
			{ { 1, { 1.0f, 50.0f, kNew } }, { 2, { 1.0f, 50.0f, 0 } }, { 3, { 0.9f, 50.0f, kPlain } }, { 4, { 1.0f, 50.0f, kMade } },
				{ 5, { 0.9f, 50.0f, kMade } } });
		game.Load();
		Expect(game.book.Size() == 4 && !game.book.Find(4) && game.book.OutfitsSet() == 2, "an outfit made at run time gets no note");
		game.changed = { 1, 2, 3, 4, 5 };
		const auto tally = game.Load();
		Expect(game.now[1].outfit == kNew && game.now[2].outfit == 0, "none to an outfit and an outfit to none: both put back");
		Expect(Near(game.now[3].height, 0.9f) && game.now[3].outfit == kPlain && !game.book.Find(3)->outfit.reverted, "height only: the outfit is not touched");
		Expect(game.now[5].outfit == kPlain && Near(game.now[5].height, 0.9f), "nor is one made at run time put back");
		Expect(tally.outfits == 2 && tally.heights == 2 && tally.npcs == 4 && tally.left == 0, "and counted so");
		game.Set({ { 3, { 0.9f, 50.0f, kScript } } });
		Expect(game.Load().left == 0, "a script's outfit on an NPC whose outfit nobody set at game start is not our business");
	}

	void TestLogLine()
	{
		nhwf::Tally tally;
		Expect(nhwf::LoadLine("Save loaded", tally, 0, 0) == "Save loaded: no NPC height, weight or outfit was reset, nothing to put back.", "quiet line");
		tally.Add({ nhwf::Verdict::kRevert, nhwf::Verdict::kRuntime }, "Hulda 00013BA3");
		const auto one = nhwf::LoadLine("Save loaded", tally, 1, 2);
		Expect(one ==
				   "Save loaded: put back 1 height, 0 weights and 0 outfits that the load had reset (Hulda 00013BA3). Resized 1 NPC already in the "
				   "area. Dressed 2 NPCs again. Left alone 1 value set by other mods or scripts.",
			"one NPC: " + one);
		for (int i = 0; i < 6; ++i) {
			tally.Add({ nhwf::Verdict::kRevert, nhwf::Verdict::kRevert, nhwf::Verdict::kRevert, nhwf::Verdict::kRevert }, "X");
		}
		const auto seven = nhwf::LoadLine("New game", tally, 0, 0);
		Expect(seven.starts_with("New game: put back 7 heights, 6 weights and 12 outfits that the load had reset (Hulda 00013BA3, X, X, X, X and 2 more)."),
			"seven NPCs: " + seven);
	}

	void TestSettings()
	{
		const auto read = [](const char* a_text) {
			std::istringstream in(a_text);
			return nhwf::ReadSettings(in);
		};
		Expect(read("") == nhwf::Settings{ true, true, true, false }, "empty file: defaults");
		Expect(read("[Fix]\r\nbHeight=false\r\nbWeight = 0\r\nbOutfit=False\r\n[Log]\r\nbDetails=TRUE\r\n") == nhwf::Settings{ false, false, false, true },
			"all four");
		Expect(read("\xEF\xBB\xBF"
					"bheight=0 ; off\n") == nhwf::Settings{ false, true, true, false },
			"UTF-8 mark, case, comment");
		Expect(read(";bHeight=false\n#bWeight=false\nbHeight=maybe\nnonsense\n") == nhwf::Settings{ true, true, true, false }, "comments and unknown values keep the defaults");
	}

	struct Entry
	{
		std::uint64_t id;
		std::uint64_t offset;
	};

	void TestNeeded()
	{
		std::vector<Entry> se;
		std::vector<Entry> ae;
		for (const auto& need : nhwf::kNeeded) {
			se.push_back({ need.se, 0x1000 });
			ae.push_back({ need.ae, 0x1000 });
		}
		Expect(nhwf::Missing(se, false).empty() && nhwf::Missing(ae, true).empty(), "full tables: nothing missing");
		Expect(nhwf::Missing(se, true).size() == nhwf::kNeeded.size(), "an SE table on AE: all missing");
		ae[2].offset = 0;
		ae.pop_back();
		const auto missing = nhwf::Missing(ae, true);
		Expect(missing.size() == 2 && missing[0].name == "TESObjectREFR::SetScale", "a zero offset and a missing ID are found");
		Expect(!missing[0].outfits && missing[1].name == "UpdateWornGear" && missing[1].outfits, "and which of them only the outfits need");
	}
}

int main()
{
	TestJudge();
	TestLoads();
	TestLight();
	TestLeavesOthersAlone();
	TestSetInPlay();
	TestMainMenu();
	TestLeveled();
	TestSwitchesAndOrder();
	TestOutfits();
	TestOutfitsAndNone();
	TestLogLine();
	TestSettings();
	TestNeeded();
	std::printf("%d passed, %d failed\n", g_passed, g_failed);
	return g_failed ? 1 : 0;
}
