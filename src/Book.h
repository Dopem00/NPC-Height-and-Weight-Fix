// SkyPatcher Height and Weight Keeper - SPDX-License-Identifier: GPL-3.0-or-later (see LICENSE and NOTICE)
#pragma once
// The rule and the numbers it needs, free of CommonLib so tests/keeper_test.cpp can run whole load sequences on it.
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace hwk
{
	struct Values
	{
		float height{ 1.0f };
		float weight{ 50.0f };
	};

	inline constexpr float kSame = 0.0001f;

	enum class Verdict
	{
		kAsNoted,  // still what it was at game start
		kRevert,   // back at the plugin file's value although game start had another one: put it back
		kRuntime,  // some other value: a script or another mod set it, leave it alone
	};

	// not-a-number compares unequal to everything, so it counts as kRuntime and is left alone
	inline Verdict Judge(float a_now, float a_noted, float a_file)
	{
		if (std::abs(a_now - a_noted) < kSame) {
			return Verdict::kAsNoted;
		}
		if (std::abs(a_now - a_file) < kSame) {
			return Verdict::kRevert;
		}
		return Verdict::kRuntime;
	}

	// one NPC record
	struct Note
	{
		Values noted;                    // after every game-start patcher, before the first load
		Values file;                     // as loaded from its plugin, before SkyPatcher
		bool   heightReverted{ false };  // the last load reset the height (and it was put back)
	};

	struct Outcome
	{
		Verdict height{ Verdict::kAsNoted };
		Verdict weight{ Verdict::kAsNoted };
	};

	class Book
	{
	public:
		using ID = std::uint32_t;

		// at kDataLoaded, before SkyPatcher
		void NoteFile(ID a_id, Values a_now) { _file[a_id] = a_now; }

		// before the first load or new game. No file value: file = noted, so nothing is ever put back for it
		void NoteStart(ID a_id, Values a_now)
		{
			const auto it = _file.find(a_id);
			const Note note{ a_now, it == _file.end() ? a_now : it->second };
			_heightsSet += std::abs(note.noted.height - note.file.height) >= kSame;
			_weightsSet += std::abs(note.noted.weight - note.file.weight) >= kSame;
			_notes[a_id] = note;
		}

		void CloseStart()
		{
			_file.clear();
			_closed = true;
		}

		[[nodiscard]] bool        Closed() const { return _closed; }
		[[nodiscard]] std::size_t Size() const { return _notes.size(); }
		[[nodiscard]] std::size_t HeightsSet() const { return _heightsSet; }  // at game start, by SkyPatcher or another mod
		[[nodiscard]] std::size_t WeightsSet() const { return _weightsSet; }

		[[nodiscard]] const Note* Find(ID a_id) const
		{
			const auto it = _notes.find(a_id);
			return it == _notes.end() ? nullptr : &it->second;
		}

		// after a load: judge one record, put a reverted value back, remember a reverted height for the size refresh
		Outcome Check(ID a_id, float& a_height, float& a_weight, bool a_keepHeight, bool a_keepWeight)
		{
			const auto it = _notes.find(a_id);
			if (it == _notes.end()) {
				return {};
			}
			const auto out = Apply(it->second, a_height, a_weight, a_keepHeight, a_keepWeight);
			it->second.heightReverted = out.height == Verdict::kRevert;
			return out;
		}

		// the same for a temporary record made from a_note's
		static Outcome Apply(const Note& a_note, float& a_height, float& a_weight, bool a_keepHeight, bool a_keepWeight)
		{
			Outcome out;
			if (a_keepHeight) {
				out.height = Judge(a_height, a_note.noted.height, a_note.file.height);
				if (out.height == Verdict::kRevert) {
					a_height = a_note.noted.height;
				}
			}
			if (a_keepWeight) {
				out.weight = Judge(a_weight, a_note.noted.weight, a_note.file.weight);
				if (out.weight == Verdict::kRevert) {
					a_weight = a_note.noted.weight;
				}
			}
			return out;
		}

	private:
		std::unordered_map<ID, Values> _file;
		std::unordered_map<ID, Note>   _notes;
		std::size_t                    _heightsSet{ 0 };
		std::size_t                    _weightsSet{ 0 };
		bool                           _closed{ false };
	};

	// what one load did, for the log
	struct Tally
	{
		static constexpr std::size_t kNames = 5;

		std::size_t              heights{ 0 };  // put back
		std::size_t              weights{ 0 };
		std::size_t              left{ 0 };  // values something else set, left alone
		std::size_t              npcs{ 0 };  // NPCs with a value put back
		std::vector<std::string> names;      // the first kNames of them

		void Add(const Outcome& a_out, const std::string& a_name)
		{
			const bool height = a_out.height == Verdict::kRevert;
			const bool weight = a_out.weight == Verdict::kRevert;
			heights += height;
			weights += weight;
			left += a_out.height == Verdict::kRuntime;
			left += a_out.weight == Verdict::kRuntime;
			if ((height || weight) && ++npcs <= kNames) {
				names.push_back(a_name);
			}
		}
	};

	inline std::string Count(std::size_t a_count, std::string_view a_one)
	{
		return std::format("{} {}{}", a_count, a_one, a_count == 1 ? "" : "s");
	}

	// the one line per load
	inline std::string LoadLine(std::string_view a_what, const Tally& a_tally, std::size_t a_resized)
	{
		std::string line{ a_what };
		if (a_tally.npcs == 0) {
			line += ": no NPC height or weight was reset, nothing to put back.";
		} else {
			line += std::format(": put back {} and {} that the load had reset (", Count(a_tally.heights, "height"), Count(a_tally.weights, "weight"));
			for (std::size_t i = 0; i < a_tally.names.size(); ++i) {
				line += i ? ", " : "";
				line += a_tally.names[i];
			}
			if (a_tally.npcs > a_tally.names.size()) {
				line += std::format(" and {} more", a_tally.npcs - a_tally.names.size());
			}
			line += ").";
		}
		if (a_resized) {
			line += std::format(" Resized {} already in the area.", Count(a_resized, "NPC"));
		}
		if (a_tally.left) {
			line += std::format(" Left alone {} set by other mods or scripts.", Count(a_tally.left, "value"));
		}
		return line;
	}
}
