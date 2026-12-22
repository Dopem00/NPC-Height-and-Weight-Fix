// NPC Height and Weight Fix - SPDX-License-Identifier: GPL-3.0-or-later (see LICENSE and NOTICE)
#pragma once
// The rule and the numbers it needs, free of CommonLib so tests/sizes_test.cpp can run whole load sequences on it.
//
// Only NPCs that something resized at game start have a note: for all others the start value is the plugin's, so there is
// nothing to put back. A value is put back only when the game itself reset it: Look() runs right before the game undoes
// the running session and remembers which values are at the plugin's value already. Those were set by another mod during
// play, and the load leaves them alone.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace nhwf
{
	struct Values
	{
		float height{ 1.0f };
		float weight{ 50.0f };
	};

	inline constexpr float kSame = 0.0001f;

	// not-a-number compares unequal to everything
	inline bool Same(float a_left, float a_right) { return std::abs(a_left - a_right) < kSame; }

	enum class Verdict
	{
		kAsNoted,  // still what it was at game start
		kRevert,   // the game reset it to the plugin's value: put it back
		kLeft,     // at the plugin's value, but it was there before the game reset anything: another mod did that
		kRuntime,  // some other value: a script or another mod set it, leave it alone
	};

	// one value (height or weight) of one NPC
	struct Value
	{
		float noted{ 0.0f };   // after every game-start patcher, before the first load
		float file{ 0.0f };    // as loaded from its plugin, before SkyPatcher
		bool  left{ false };   // Look: at the plugin's value before the game reset anything
		bool  owed{ false };   // reset by the game and not put back, because its switch was off

		[[nodiscard]] Verdict Judge(float a_now) const
		{
			if (Same(a_now, noted)) {
				return Verdict::kAsNoted;
			}
			if (Same(a_now, file)) {
				return left ? Verdict::kLeft : Verdict::kRevert;
			}
			return Verdict::kRuntime;
		}

		Verdict Apply(float& a_now, bool a_keep) const
		{
			const auto verdict = a_keep ? Judge(a_now) : Verdict::kAsNoted;
			if (verdict == Verdict::kRevert) {
				a_now = noted;
			}
			return verdict;
		}
	};

	struct Outcome
	{
		Verdict height{ Verdict::kAsNoted };
		Verdict weight{ Verdict::kAsNoted };
	};

	// one NPC record that something resized at game start
	struct Note
	{
		Value height;
		Value weight;
		bool  heightReverted{ false };  // the last load reset the height (and it was put back)

		// puts reset values back. Also used on a temporary record made from this one
		Outcome Apply(float& a_height, float& a_weight, bool a_keepHeight, bool a_keepWeight) const
		{
			return { height.Apply(a_height, a_keepHeight), weight.Apply(a_weight, a_keepWeight) };
		}
	};

	class Book
	{
	public:
		using ID = std::uint32_t;

		// at kDataLoaded, before SkyPatcher
		void NoteFile(ID a_id, Values a_now) { _file.push_back({ a_id, a_now }); }

		// before the first load or new game: keeps a note when the record is not what its plugin says. No file value: no note
		void NoteStart(ID a_id, Values a_now)
		{
			if (!_sorted) {
				std::ranges::sort(_file, {}, &File::id);
				_sorted = true;
			}
			const auto it = std::ranges::lower_bound(_file, a_id, {}, &File::id);
			if (it == _file.end() || it->id != a_id) {
				return;
			}
			const bool height = !Same(a_now.height, it->values.height);
			const bool weight = !Same(a_now.weight, it->values.weight);
			if (height || weight) {
				_notes[a_id] = { { a_now.height, it->values.height }, { a_now.weight, it->values.weight } };
				_heightsSet += height;
				_weightsSet += weight;
			}
		}

		// frees the file values: only the notes are needed from here on
		void CloseStart()
		{
			std::vector<File>{}.swap(_file);
			_closed = true;
		}

		[[nodiscard]] bool        Closed() const { return _closed; }
		[[nodiscard]] std::size_t FileValues() const { return _file.size(); }
		[[nodiscard]] std::size_t Size() const { return _notes.size(); }
		[[nodiscard]] std::size_t HeightsSet() const { return _heightsSet; }  // at game start, by SkyPatcher or another mod
		[[nodiscard]] std::size_t WeightsSet() const { return _weightsSet; }

		[[nodiscard]] const Note* Find(ID a_id) const
		{
			const auto it = _notes.find(a_id);
			return it == _notes.end() ? nullptr : &it->second;
		}

		// right before the game undoes the running session. a_read(id, values) fills in what the record has now and returns
		// false when there is no such record. Only the first look before a PutBack counts: after it the game may have reset
		// the records already (quitting to the main menu does, and the load that follows would look again)
		template <class F>
		void Look(F&& a_read)
		{
			if (!_closed || _looked) {
				return;
			}
			_looked = true;
			for (auto& [id, note] : _notes) {
				Values now;
				if (a_read(id, now)) {
					note.height.left = !note.height.owed && Same(now.height, note.height.file);
					note.weight.left = !note.weight.owed && Same(now.weight, note.weight.file);
				}
			}
		}

		[[nodiscard]] bool Looked() const { return _looked; }

		// after the load or new game. a_visit(id, check) finds the record and calls check(height, weight), which puts back
		// what the game reset and returns the Outcome
		template <class F>
		void PutBack(bool a_keepHeight, bool a_keepWeight, F&& a_visit)
		{
			_looked = false;
			for (auto& [id, note] : _notes) {
				note.heightReverted = false;
				a_visit(id, [&](float& a_height, float& a_weight) {
					note.height.owed = !a_keepHeight && note.height.Judge(a_height) == Verdict::kRevert;
					note.weight.owed = !a_keepWeight && note.weight.Judge(a_weight) == Verdict::kRevert;
					const auto out = note.Apply(a_height, a_weight, a_keepHeight, a_keepWeight);
					note.heightReverted = out.height == Verdict::kRevert;
					return out;
				});
			}
		}

	private:
		struct File
		{
			ID     id;
			Values values;
		};

		std::vector<File>            _file;
		std::unordered_map<ID, Note> _notes;
		std::size_t                  _heightsSet{ 0 };
		std::size_t                  _weightsSet{ 0 };
		bool                         _sorted{ false };
		bool                         _closed{ false };
		bool                         _looked{ false };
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
			left += a_out.height == Verdict::kRuntime || a_out.height == Verdict::kLeft;
			left += a_out.weight == Verdict::kRuntime || a_out.weight == Verdict::kLeft;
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
