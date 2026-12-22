// NPC Height and Weight Fix - SPDX-License-Identifier: GPL-3.0-or-later (see LICENSE and NOTICE)
//
// Measures what the notes cost, without the game: 22,000 NPC records of the game's record size, each at its own place in
// memory, found by ID through a hash map like the game's own. Prints the numbers in README, "What it costs"
// (the middle one of 15 runs).
#include "../src/Book.h"

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <new>
#include <random>

namespace
{
	std::size_t g_bytes = 0;  // on the heap right now
	std::size_t g_peak = 0;
}

void* operator new(std::size_t a_size)
{
	auto* block = static_cast<std::size_t*>(std::malloc(a_size + 16));
	if (!block) {
		throw std::bad_alloc();
	}
	*block = a_size;
	g_bytes += a_size;
	g_peak = (std::max)(g_peak, g_bytes);
	return block + 2;
}

void operator delete(void* a_ptr) noexcept
{
	if (a_ptr) {
		auto* block = static_cast<std::size_t*>(a_ptr) - 2;
		g_bytes -= *block;
		std::free(block);
	}
}

void operator delete(void* a_ptr, std::size_t) noexcept { operator delete(a_ptr); }

namespace
{
	struct Record
	{
		char         before[0x1F8];
		nhwf::Values values;
		char         after[0x68];
	};

	template <class F>
	double Ms(F&& a_what)
	{
		const auto start = std::chrono::steady_clock::now();
		a_what();
		return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
	}

	struct Cost
	{
		double      file, start, load;
		std::size_t back, peak, kept;
	};

	Cost Session(std::uint32_t a_records, std::uint32_t a_resized)
	{
		std::mt19937                                               random(1);
		std::vector<std::uint32_t>                                 order(a_records);
		std::unordered_map<std::uint32_t, std::unique_ptr<Record>> game;
		for (std::uint32_t i = 0; i < a_records; ++i) {
			order[i] = 0x13000 + i * 7;
		}
		std::ranges::shuffle(order, random);
		for (const auto id : order) {
			game[id] = std::make_unique<Record>();
			game[id]->values = { 1.0f, 50.0f };
		}

		Cost       cost{};
		nhwf::Book book;
		const auto before = g_bytes;
		g_peak = g_bytes;
		cost.file = Ms([&] {
			for (const auto id : order) {
				book.NoteFile(id, game[id]->values);
			}
		});
		for (std::uint32_t i = 0; i < a_resized; ++i) {
			game[order[i]]->values = { 0.9f, 80.0f };
		}
		cost.start = Ms([&] {
			for (const auto id : order) {
				book.NoteStart(id, game[id]->values);
			}
			book.CloseStart();
		});
		cost.peak = g_peak - before;
		cost.kept = g_bytes - before;

		cost.load = Ms([&] {
			book.Look([&](std::uint32_t a_id, nhwf::Values& a_now) {
				a_now = game[a_id]->values;
				return true;
			});
		});
		for (std::uint32_t i = 0; i < a_resized; i += 2) {
			game[order[i]]->values = { 1.0f, 50.0f };  // the load resets every second one
		}
		cost.load += Ms([&] {
			book.PutBack(true, true, [&](std::uint32_t a_id, auto&& a_check) {
				auto& values = game[a_id]->values;
				cost.back += a_check(values.height, values.weight).height == nhwf::Verdict::kRevert;
			});
		});
		return cost;
	}

	double Median(std::vector<Cost>& a_costs, double Cost::*a_part)
	{
		std::ranges::sort(a_costs, {}, a_part);
		return a_costs[a_costs.size() / 2].*a_part;
	}

	void Run(std::uint32_t a_records, std::uint32_t a_resized)
	{
		std::vector<Cost> costs;
		for (int i = 0; i < 15; ++i) {
			costs.push_back(Session(a_records, a_resized));
		}
		const auto file = Median(costs, &Cost::file);
		const auto start = Median(costs, &Cost::start);
		const auto load = Median(costs, &Cost::load);
		std::printf("%u NPCs, %u resized: data load %.2f ms, first look %.2f ms, each load %.3f ms (%zu put back); memory %zu KB until the first look, then %zu KB\n",
			a_records, a_resized, file, start, load, costs[0].back, (costs[0].peak + 1023) / 1024, (costs[0].kept + 1023) / 1024);
	}
}

int main()
{
	Run(22000, 0);
	Run(22000, 300);
	Run(22000, 3000);
	Run(22000, 22000);
}
