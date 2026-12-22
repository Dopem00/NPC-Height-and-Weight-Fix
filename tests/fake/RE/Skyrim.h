// SPDX-License-Identifier: GPL-3.0-or-later (see LICENSE and NOTICE)
#pragma once
// For throw_test.cpp: the few game types src/Sizes.cpp uses, so the real file runs without the game. PCH.h finds this and
// SKSE/SKSE.h here instead of CommonLibSSE-NG's. fake::Throw() stands at the places the test makes fail.
#include <cstdint>
#include <map>
#include <memory>
#include <new>
#include <string>
#include <string_view>
#include <type_traits>
#include <vector>

namespace fake
{
	enum class At
	{
		kNowhere,
		kRecordLookup,  // the look, the put back
		kActorLookup,   // the job for one loaded NPC
		kActorList,     // the job for the NPCs around the player
		kQueue          // handing a job to SKSE
	};
	inline At   g_at = At::kNowhere;
	inline bool g_number = false;  // throw something that is no std::exception
	inline int  g_thrown = 0;

	inline void Throw(At a_here)
	{
		if (g_at == a_here) {
			++g_thrown;
			if (g_number) {
				throw 1;
			}
			throw std::bad_alloc();
		}
	}
}

namespace RE
{
	using FormID = std::uint32_t;

	enum class FormType
	{
		LeveledNPC
	};

	struct TESForm
	{
		virtual ~TESForm() = default;

		FormID id{ 0 };

		FormID GetFormID() const { return id; }
		bool   IsDynamicForm() const { return id >= 0xFF000000; }
		bool   Is(FormType) const { return false; }

		template <class T>
		T* As()
		{
			return dynamic_cast<T*>(this);
		}

		template <class T>
		static T* LookupByID(FormID a_id);

		static inline std::map<FormID, TESForm*> all;
	};

	struct ACTOR_BASE_DATA
	{
		enum class TEMPLATE_USE_FLAG
		{
			kTraits
		};
		struct Flags
		{
			bool all(TEMPLATE_USE_FLAG) const { return false; }
		};
		Flags templateUseFlags;
	};

	struct TESNPC : TESForm
	{
		float           height{ 1.0f };
		float           weight{ 50.0f };
		ACTOR_BASE_DATA actorData;
		TESForm*        baseTemplateForm{ nullptr };

		bool        IsPlayer() const { return id == 7; }
		const char* GetName() const { return "Test"; }
		TESNPC*     GetRootFaceNPC() { return this; }
	};

	struct ExtraLeveledCreature
	{
		TESForm* originalBase{ nullptr };
		TESForm* templateBase{ nullptr };
	};

	struct Actor : TESForm
	{
		struct Extra
		{
			template <class T>
			const T* GetByType() const
			{
				return nullptr;
			}
		};
		struct Runtime
		{
			std::uint16_t refScale{ 100 };
		};
		Extra   extraList;
		Runtime runtime;
		TESNPC* base{ nullptr };
		int     scaled{ 0 };  // SetScale calls

		bool     IsPlayerRef() const { return false; }
		TESNPC*  GetActorBase() { return base; }
		bool     Is3DLoaded() const { return true; }
		Runtime& GetReferenceRuntimeData() { return runtime; }
		void     SetScale(float) { ++scaled; }
	};

	template <class T>
	T* TESForm::LookupByID(FormID a_id)
	{
		fake::Throw(std::is_same_v<T, Actor> ? fake::At::kActorLookup : fake::At::kRecordLookup);
		const auto it = all.find(a_id);
		return it == all.end() ? nullptr : it->second->As<T>();
	}

	struct TESDataHandler
	{
		std::vector<TESNPC*> npcs;

		template <class T>
		std::vector<T*>& GetFormArray()
		{
			return npcs;
		}
		static TESDataHandler* GetSingleton()
		{
			static TESDataHandler data;
			return &data;
		}
	};

	struct ActorHandle
	{
		std::shared_ptr<Actor> actor;

		std::shared_ptr<Actor> get() const { return actor; }
	};

	struct ProcessLists
	{
		std::vector<ActorHandle>               around;
		std::vector<std::vector<ActorHandle>*> allProcesses{ &around, nullptr };

		static ProcessLists* GetSingleton()
		{
			fake::Throw(fake::At::kActorList);
			static ProcessLists lists;
			return &lists;
		}
	};

	enum class BSEventNotifyControl
	{
		kContinue
	};

	template <class T>
	struct BSTEventSource
	{
	};

	template <class T>
	struct BSTEventSink
	{
		virtual ~BSTEventSink() = default;
		virtual BSEventNotifyControl ProcessEvent(const T*, BSTEventSource<T>*) = 0;
	};

	struct TESObjectLoadedEvent
	{
		FormID formID;
		bool   loaded;
	};

	struct ScriptEventSourceHolder
	{
		BSTEventSink<TESObjectLoadedEvent>* sink{ nullptr };

		template <class T>
		void AddEventSink(BSTEventSink<T>* a_sink)
		{
			sink = a_sink;
		}
		static ScriptEventSourceHolder* GetSingleton()
		{
			static ScriptEventSourceHolder holder;
			return &holder;
		}
	};
}

namespace REL
{
	struct Version
	{
		std::string string(std::string_view = "-") const { return "test"; }
	};

	struct Module
	{
		static Module get() { return {}; }
		static bool   IsAE() { return true; }
		static bool   IsVR() { return false; }
		Version       version() const { return {}; }
	};

	struct Offset2ID
	{
		struct Entry
		{
			std::uint64_t id;
			std::uint64_t offset;
		};
		static inline std::vector<Entry> entries;  // the test fills in the needed ones

		auto begin() const { return entries.begin(); }
		auto end() const { return entries.end(); }
	};
}
