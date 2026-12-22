// SPDX-License-Identifier: GPL-3.0-or-later (see LICENSE and NOTICE)
//
// The real Sizes.cpp on a stand-in for the game, with exceptions thrown inside it: in SKSE's revert call, in both delayed
// jobs and while a job is handed over. None may get out (SKSE would not catch it and the game would close), and the fix must
// be off afterwards. Each case runs in a process of its own. throw_host.h is the part that differs between the single
// plugin and Dopem's Fixes - All in One.
#include "throw_host.h"
#include "Needed.h"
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

	void RunCase(const std::string& a_case)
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
			where = "the size of the NPCs around the player failed (bad allocation)";
			Load();
			Expect(Holds(At::kActorList, RunJobs), "nothing gets out");
		} else if (a_case == "job for a loaded NPC") {
			where = "the size of a loaded NPC failed (bad allocation)";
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
		RunCase(argv[2]);
		std::printf("  %d checks, %d failed\n", g_checks, g_failures);
		return g_failures ? 1 : 0;
	}
	int        failed = 0, cases = 0;
	const auto root = std::filesystem::temp_directory_path() / std::format("nhwf_throw_test_{}", std::chrono::steady_clock::now().time_since_epoch().count());
	const auto self = std::filesystem::absolute(argv[0]).string();
	for (const std::string name : { "nothing thrown", "revert call", "revert call, no std::exception", "revert call, and the log fails too",
			 "job for the NPCs around the player", "job for a loaded NPC", "handing over a job" }) {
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
