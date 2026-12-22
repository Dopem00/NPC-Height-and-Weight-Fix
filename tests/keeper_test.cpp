// SkyPatcher Height and Weight Keeper - SPDX-License-Identifier: GPL-3.0-or-later (see LICENSE and NOTICE)
//
// Runs the rule, the log line, the settings reader and the address check without the game. scripts/test.ps1 builds and
// runs it, or: cl /std:c++latest /EHsc /W4 /utf-8 /nologo tests\keeper_test.cpp && keeper_test.exe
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

	using Records = std::map<std::uint32_t, hwk::Values>;

	// a small stand-in for the game: records, their plugin values, and a load that rebuilds the changed records
	struct FakeGame
	{
		Records                 file;
		Records                 now;
		std::set<std::uint32_t> changed;  // records the running game changed: rebuilt by the next load
		hwk::Book               book;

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

		void Set(const Records& a_values)
		{
			for (const auto& [id, values] : a_values) {
				now[id] = values;
			}
		}

		// a_saved: values the save itself carries (set by a script in that playthrough)
		hwk::Tally Load(const Records& a_saved = {}, bool a_height = true, bool a_weight = true)
		{
			if (!book.Closed()) {
				for (const auto& [id, values] : now) {
					book.NoteStart(id, values);
				}
				book.CloseStart();
			}
			for (const auto id : changed) {
				now[id] = file[id];
			}
			changed.clear();
			Set(a_saved);
			hwk::Tally tally;
			for (auto& [id, values] : now) {
				tally.Add(book.Check(id, values.height, values.weight, a_height, a_weight), std::format("NPC{}", id));
			}
			return tally;
		}
	};

	void TestJudge()
	{
		using enum hwk::Verdict;
		Expect(hwk::Judge(0.85f, 0.85f, 1.0f) == kAsNoted, "same as noted");
		Expect(hwk::Judge(1.0f, 0.85f, 1.0f) == kRevert, "back at the file value");
		Expect(hwk::Judge(1.2f, 0.85f, 1.0f) == kRuntime, "another value");
		Expect(hwk::Judge(1.0f, 1.0f, 1.0f) == kAsNoted, "never patched");
		Expect(hwk::Judge(1.1f, 1.0f, 1.0f) == kRuntime, "never patched, changed later");
		Expect(hwk::Judge(std::numeric_limits<float>::quiet_NaN(), 0.85f, 1.0f) == kRuntime, "not a number is left alone");
		Expect(hwk::Judge(0.85004f, 0.85f, 1.0f) == kAsNoted, "rounding");
	}

	void TestLoads()
	{
		FakeGame game;
		game.Start({ { 1, { 1.0f, 50.0f } }, { 2, { 1.0f, 30.0f } }, { 3, { 1.03f, 0.0f } }, { 4, { 1.0f, 20.0f } } },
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

	void TestLeavesOthersAlone()
	{
		FakeGame game;
		game.Start({ { 1, { 1.0f, 50.0f } }, { 2, { 1.0f, 50.0f } } }, { { 1, { 0.9f, 80.0f } } });
		game.Load();
		// the save carries a script's own values: other ones on NPC1, and a height on NPC2, which nothing patched
		auto tally = game.Load({ { 1, { 1.3f, 65.0f } }, { 2, { 1.2f, 50.0f } } });
		Expect(tally.npcs == 0 && tally.left == 3, "three values set by scripts are counted and left");
		Expect(Near(game.now[1].height, 1.3f) && Near(game.now[1].weight, 65.0f) && Near(game.now[2].height, 1.2f), "and not changed");

		tally = game.Load({ { 1, { 1.0f, 65.0f } } });
		Expect(tally.heights == 1 && tally.weights == 0 && Near(game.now[1].height, 0.9f) && Near(game.now[1].weight, 65.0f),
			"height and weight are judged on their own");
	}

	void TestSwitchesAndOrder()
	{
		FakeGame game;
		game.Start({ { 1, { 1.0f, 50.0f } } }, { { 1, { 0.9f, 80.0f } } });
		game.Load();
		game.changed = { 1 };
		auto tally = game.Load({}, false, true);
		Expect(tally.heights == 0 && tally.weights == 1 && Near(game.now[1].height, 1.0f), "bHeight=false leaves the height");
		tally = game.Load();
		Expect(tally.heights == 1 && Near(game.now[1].height, 0.9f), "switched on again: the next load puts it back");

		FakeGame late;
		late.Start({ { 1, { 1.0f, 50.0f } } }, { { 1, { 0.9f, 80.0f } } }, true);
		late.Load();
		late.changed = { 1 };
		tally = late.Load();
		Expect(late.book.HeightsSet() == 0 && tally.npcs == 0 && Near(late.now[1].height, 1.0f), "file values read after SkyPatcher: nothing is ever written");

		hwk::Book book;
		book.NoteStart(7, { 0.9f, 80.0f });
		float height = 1.0f;
		float weight = 50.0f;
		Expect(book.Check(7, height, weight, true, true).height == hwk::Verdict::kRuntime && Near(height, 1.0f), "no file value: never put back");
		Expect(book.Check(8, height, weight, true, true).height == hwk::Verdict::kAsNoted, "unknown record: nothing");
	}

	void TestLogLine()
	{
		hwk::Tally tally;
		Expect(hwk::LoadLine("Save loaded", tally, 0) == "Save loaded: no NPC height or weight was reset, nothing to put back.", "quiet line");
		tally.Add({ hwk::Verdict::kRevert, hwk::Verdict::kRuntime }, "Hulda 00013BA3");
		const auto one = hwk::LoadLine("Save loaded", tally, 1);
		Expect(one ==
				   "Save loaded: put back 1 height and 0 weights that the load had reset (Hulda 00013BA3). Resized 1 NPC already in the area. "
				   "Left alone 1 value set by other mods or scripts.",
			"one NPC: " + one);
		for (int i = 0; i < 6; ++i) {
			tally.Add({ hwk::Verdict::kRevert, hwk::Verdict::kRevert }, "X");
		}
		const auto seven = hwk::LoadLine("New game", tally, 0);
		Expect(seven.starts_with("New game: put back 7 heights and 6 weights that the load had reset (Hulda 00013BA3, X, X, X, X and 2 more)."),
			"seven NPCs: " + seven);
	}

	void TestSettings()
	{
		const auto read = [](const char* a_text) {
			std::istringstream in(a_text);
			return hwk::ReadSettings(in);
		};
		Expect(read("") == hwk::Settings{ true, true, false }, "empty file: defaults");
		Expect(read("[Keep]\r\nbHeight=false\r\nbWeight = 0\r\n[Log]\r\nbDetails=TRUE\r\n") == hwk::Settings{ false, false, true }, "all three");
		Expect(read("\xEF\xBB\xBF"
					"bheight=0 ; off\n") == hwk::Settings{ false, true, false },
			"UTF-8 mark, case, comment");
		Expect(read(";bHeight=false\n#bWeight=false\nbHeight=maybe\nnonsense\n") == hwk::Settings{ true, true, false }, "comments and unknown values keep the defaults");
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
		for (const auto& need : hwk::kNeeded) {
			se.push_back({ need.se, 0x1000 });
			ae.push_back({ need.ae, 0x1000 });
		}
		Expect(hwk::Missing(se, false).empty() && hwk::Missing(ae, true).empty(), "full tables: nothing missing");
		Expect(hwk::Missing(se, true).size() == hwk::kNeeded.size(), "an SE table on AE: all missing");
		ae[2].offset = 0;
		ae.pop_back();
		const auto missing = hwk::Missing(ae, true);
		Expect(missing.size() == 2 && missing[0].name == "TESObjectREFR::SetScale", "a zero offset and a missing ID are found");
	}
}

int main()
{
	TestJudge();
	TestLoads();
	TestLeavesOthersAlone();
	TestSwitchesAndOrder();
	TestLogLine();
	TestSettings();
	TestNeeded();
	std::printf("%d passed, %d failed\n", g_passed, g_failed);
	return g_failed ? 1 : 0;
}
