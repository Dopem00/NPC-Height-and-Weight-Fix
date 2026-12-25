// NPC Height and Weight Fix - SPDX-License-Identifier: GPL-3.0-or-later (see LICENSE and NOTICE)
#pragma once
// The rule and the numbers it needs, free of CommonLib so tests/sizes_test.cpp can run whole load sequences on it.
//
// Only NPCs that something changed at game start have a note: for all others the start value is the plugin's, so there is
// nothing to put back. A value is put back only when the game itself reset it. For height and weight, Look() runs right
// before the game undoes the running session and remembers which values are at the plugin's value already. Those were set
// by another mod during play, and the load leaves them alone. An outfit needs no look: a script's SetOutfit is part of the
// save, and the game can tell for each NPC whether the loaded save has such a change.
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
	using ID = std::uint32_t;  // a form ID, 0: none

	struct Values
	{
		float height{ 1.0f };
		float weight{ 50.0f };
		ID    outfit{ 0 };  // the default outfit
		ID    sleep{ 0 };   // the sleep outfit
	};

	// what the settings allow to put back
	struct Keep
	{
		bool height{ true };
		bool weight{ true };
		bool outfit{ true };  // both outfits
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

	// an outfit made at run time (FF......) is gone after a load, so it is never one to put back
	inline constexpr ID kFirstDynamic = 0xFF000000;

	// one outfit (default or sleep) of one NPC
	struct Outfit
	{
		ID   noted{ 0 };
		ID   file{ 0 };
		bool reverted{ false };  // the last load reset it (and it was put back)

		// a_saved(): the loaded save itself has a change of this outfit. Asked only when it matters
		template <class F>
		Verdict Apply(ID& a_now, bool a_keep, F&& a_saved) const
		{
			if (!a_keep || noted == file || a_now == noted) {
				return Verdict::kAsNoted;
			}
			if (a_now != file) {
				return Verdict::kRuntime;
			}
			if (a_saved()) {
				return Verdict::kLeft;
			}
			a_now = noted;
			return Verdict::kRevert;
		}
	};

	struct Outcome
	{
		Verdict height{ Verdict::kAsNoted };
		Verdict weight{ Verdict::kAsNoted };
		Verdict outfit{ Verdict::kAsNoted };
		Verdict sleep{ Verdict::kAsNoted };

		// one of them is not what it was at game start, or was not until now
		[[nodiscard]] bool Any() const
		{
			return height != Verdict::kAsNoted || weight != Verdict::kAsNoted || outfit != Verdict::kAsNoted || sleep != Verdict::kAsNoted;
		}
	};

	// one NPC record that something changed at game start
	struct Note
	{
		Value  height;
		Value  weight;
		Outfit outfit;
		Outfit sleep;
		bool   heightReverted{ false };  // the last load reset the height (and it was put back)

		// puts reset values back. a_saved(bool a_sleep): the loaded save has a change of that outfit of this record
		template <class F>
		Outcome Apply(Values& a_now, const Keep& a_keep, F&& a_saved) const
		{
			return { height.Apply(a_now.height, a_keep.height), weight.Apply(a_now.weight, a_keep.weight),
				outfit.Apply(a_now.outfit, a_keep.outfit, [&]() { return a_saved(false); }),
				sleep.Apply(a_now.sleep, a_keep.outfit, [&]() { return a_saved(true); }) };
		}

		// the same on a temporary record made from this one while the save loaded. An outfit only when the load reset it here
		// too: if not, the temporary record does not have the plugin's outfit from here
		template <class F>
		Outcome ApplyToCopy(Values& a_now, const Keep& a_keep, F&& a_saved) const
		{
			auto note = *this;
			note.outfit.file = outfit.reverted ? outfit.file : outfit.noted;
			note.sleep.file = sleep.reverted ? sleep.file : sleep.noted;
			return note.Apply(a_now, a_keep, a_saved);
		}
	};

	class Book
	{
	public:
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
			const auto file = it->values;
			const bool outfit = a_now.outfit != file.outfit && a_now.outfit < kFirstDynamic;
			const bool sleep = a_now.sleep != file.sleep && a_now.sleep < kFirstDynamic;
			if (height || weight || outfit || sleep) {
				_notes[a_id] = { { a_now.height, file.height }, { a_now.weight, file.weight }, { outfit ? a_now.outfit : file.outfit, file.outfit },
					{ sleep ? a_now.sleep : file.sleep, file.sleep } };
				_heightsSet += height;
				_weightsSet += weight;
				_outfitsSet += outfit;
				_outfitsSet += sleep;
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
		[[nodiscard]] std::size_t OutfitsSet() const { return _outfitsSet; }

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

		// after the load or new game. a_visit(id, check) finds the record and calls check(now, saved), which puts back in now
		// what the game reset and returns the Outcome. saved: see Note::Apply
		template <class F>
		void PutBack(const Keep& a_keep, F&& a_visit)
		{
			_looked = false;
			for (auto& [id, note] : _notes) {
				note.heightReverted = false;
				note.outfit.reverted = false;
				note.sleep.reverted = false;
				a_visit(id, [&](Values& a_now, auto&& a_saved) {
					note.height.owed = !a_keep.height && note.height.Judge(a_now.height) == Verdict::kRevert;
					note.weight.owed = !a_keep.weight && note.weight.Judge(a_now.weight) == Verdict::kRevert;
					const auto out = note.Apply(a_now, a_keep, a_saved);
					note.heightReverted = out.height == Verdict::kRevert;
					note.outfit.reverted = out.outfit == Verdict::kRevert;
					note.sleep.reverted = out.sleep == Verdict::kRevert;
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
		std::size_t                  _outfitsSet{ 0 };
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
		std::size_t              outfits{ 0 };
		std::size_t              left{ 0 };  // values something else set, left alone
		std::size_t              npcs{ 0 };  // NPCs with a value put back
		std::vector<std::string> names;      // the first kNames of them

		void Add(const Outcome& a_out, const std::string& a_name)
		{
			bool any = false;
			const auto add = [&](Verdict a_verdict, std::size_t& a_count) {
				const bool back = a_verdict == Verdict::kRevert;
				a_count += back;
				left += a_verdict == Verdict::kRuntime || a_verdict == Verdict::kLeft;
				any = any || back;
			};
			add(a_out.height, heights);
			add(a_out.weight, weights);
			add(a_out.outfit, outfits);
			add(a_out.sleep, outfits);
			if (any && ++npcs <= kNames) {
				names.push_back(a_name);
			}
		}
	};

	inline std::string Count(std::size_t a_count, std::string_view a_one)
	{
		return std::format("{} {}{}", a_count, a_one, a_count == 1 ? "" : "s");
	}

	// the one line per load
	inline std::string LoadLine(std::string_view a_what, const Tally& a_tally, std::size_t a_resized, std::size_t a_dressed)
	{
		std::string line{ a_what };
		if (a_tally.npcs == 0) {
			line += ": no NPC height, weight or outfit was reset, nothing to put back.";
		} else {
			line += std::format(": put back {}, {} and {} that the load had reset (", Count(a_tally.heights, "height"), Count(a_tally.weights, "weight"),
				Count(a_tally.outfits, "outfit"));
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
		if (a_dressed) {
			line += std::format(" Dressed {} again.", Count(a_dressed, "NPC"));
		}
		if (a_tally.left) {
			line += std::format(" Left alone {} set by other mods or scripts.", Count(a_tally.left, "value"));
		}
		return line;
	}
}
