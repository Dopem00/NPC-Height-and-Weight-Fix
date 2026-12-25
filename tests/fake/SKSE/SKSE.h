// SPDX-License-Identifier: GPL-3.0-or-later (see LICENSE and NOTICE)
#pragma once
// For throw_test.cpp, see RE/Skyrim.h next to this folder. Jobs wait in a list until the test runs them, as SKSE runs them
// later on the main thread.
#include "../RE/Skyrim.h"
#include <format>
#include <functional>
#include <utility>

namespace SKSE
{
	struct MessagingInterface
	{
		// SKSE's own numbers
		enum : std::uint32_t
		{
			kPreLoadGame = 2,
			kPostLoadGame = 3,
			kNewGame = 7,
			kDataLoaded = 8
		};

		struct Message
		{
			const char*   sender;
			std::uint32_t type;
			std::uint32_t dataLen;
			void*         data;
		};
	};

	struct SerializationInterface
	{
		static inline void (*revert)(SerializationInterface*){ nullptr };

		void SetRevertCallback(void (*a_revert)(SerializationInterface*)) const { revert = a_revert; }
	};

	inline const SerializationInterface* GetSerializationInterface()
	{
		static const SerializationInterface serialization;
		return &serialization;
	}

	struct TaskInterface
	{
		static inline std::vector<std::function<void()>> jobs;

		void AddTask(std::function<void()> a_job) const
		{
			fake::Throw(fake::At::kQueue);
			jobs.push_back(std::move(a_job));
		}
	};

	inline const TaskInterface* GetTaskInterface()
	{
		static const TaskInterface tasks;
		return &tasks;
	}

	// the single plugin's log; the All in One has its own
	namespace log
	{
		inline std::string g_text;
		inline bool        g_fails = false;

		inline void Add(std::string_view a_level, const std::string& a_line)
		{
			if (g_fails) {
				throw std::bad_alloc();
			}
			g_text += std::format("[{}] {}\n", a_level, a_line);
		}

		template <class... Args>
		void info(std::format_string<Args...> a_text, Args&&... a_args)
		{
			Add("info", std::format(a_text, std::forward<Args>(a_args)...));
		}

		template <class... Args>
		void warn(std::format_string<Args...> a_text, Args&&... a_args)
		{
			Add("warn", std::format(a_text, std::forward<Args>(a_args)...));
		}

		template <class... Args>
		void error(std::format_string<Args...> a_text, Args&&... a_args)
		{
			Add("error", std::format(a_text, std::forward<Args>(a_args)...));
		}
	}
}
