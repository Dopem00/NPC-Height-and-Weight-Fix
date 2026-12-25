// SPDX-License-Identifier: GPL-3.0-or-later (see LICENSE and NOTICE)
#pragma once
// For throw_test.cpp: the few game types src/Sizes.cpp uses, so the real file runs without the game. PCH.h finds this and
// SKSE/SKSE.h here instead of CommonLibSSE-NG's. fake::Throw() stands at the places the test makes fail.
#include <algorithm>
#include <cstdint>
#include <map>
#include <memory>
#include <new>
#include <set>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>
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
	inline bool g_wrongAddress = false;
	inline bool g_endless = false;  // the game would hang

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

		virtual bool Is(FormType) const { return false; }

		template <class T>
		T* As()
		{
			return dynamic_cast<T*>(this);
		}

		template <class T>
		static T* LookupByID(FormID a_id);

		static inline std::map<FormID, TESForm*> all;
	};

	// stands for a leveled list where a template chain ends
	struct TESLevCharacter : TESForm
	{
		bool Is(FormType) const override { return true; }
	};

	struct TESBoundObject : TESForm
	{
	};

	struct BGSBipedObjectForm
	{
		enum class BipedObjectSlot
		{
			kBody
		};
	};

	struct TESObjectARMO : TESBoundObject
	{
		bool body{ false };  // covers the body, not only hands, feet or head

		bool HasPartOf(BGSBipedObjectForm::BipedObjectSlot) const { return body; }
	};

	struct LEVELED_OBJECT
	{
		TESForm*      form;
		std::uint16_t count{ 1 };
		std::uint16_t level{ 1 };
	};

	struct TESLeveledList
	{
		enum Flag : std::uint8_t
		{
			kUseAll = 1 << 2
		};

		std::vector<LEVELED_OBJECT> entries;
		std::int8_t                 chanceNone{ 0 };
		Flag                        llFlags{};
		TESForm*                    chanceGlobal{ nullptr };
	};

	struct TESLevItem : TESBoundObject, TESLeveledList
	{
	};

	struct BGSOutfit : TESForm
	{
		std::vector<TESForm*>        outfitItems;  // the record: items and leveled lists
		std::vector<TESBoundObject*> pieces;       // what the game makes of it. Empty in the cases that only look at which outfit is worn
	};

	struct TESRace : TESForm
	{
		bool child{ false };

		bool IsChildRace() const { return child; }
	};

	struct ACTOR_BASE_DATA
	{
		enum class TEMPLATE_USE_FLAG
		{
			kTraits,
			kInventory
		};
		struct Flags
		{
			std::set<TEMPLATE_USE_FLAG> set;

			bool all(TEMPLATE_USE_FLAG a_flag) const { return set.contains(a_flag); }
		};
		Flags templateUseFlags;
	};

	struct TESNPC : TESForm
	{
		struct ChangeFlags
		{
			enum ChangeFlag : std::uint32_t
			{
				kDefaultOutfit = 1 << 12,
				kSleepOutfit = 1 << 13
			};
		};

		float           height{ 1.0f };
		float           weight{ 50.0f };
		ACTOR_BASE_DATA actorData;
		TESForm*        baseTemplateForm{ nullptr };
		BGSOutfit*      defaultOutfit{ nullptr };
		BGSOutfit*      sleepOutfit{ nullptr };
		TESRace*        race{ nullptr };

		std::map<const TESBoundObject*, std::int32_t> container;  // the NPC's own items in the record

		std::int32_t GetObjectCount(const TESBoundObject* a_object) const
		{
			const auto it = container.find(a_object);
			return it == container.end() ? 0 : it->second;
		}
		bool        IsPlayer() const { return id == 7; }
		const char* GetName() const { return "Test"; }
		TESNPC*     GetRootFaceNPC() { return this; }
	};

	struct ExtraLeveledCreature
	{
		TESForm* originalBase{ nullptr };
		TESForm* templateBase{ nullptr };
	};

	// the mark on an item the game made for an outfit
	struct ExtraOutfitItem
	{
		FormID id{ 0 };
	};

	struct ExtraWorn
	{
	};

	// one item in the bag of an actor
	struct Piece
	{
		TESBoundObject* object;
		FormID          mark{ 0 };  // the outfit it was made for. 0: their own
		bool            worn{ false };
		bool            there{ true };  // false: only the mark is left, there is no item for it

		bool operator==(const Piece&) const = default;
	};

	struct ExtraDataList
	{
		std::unique_ptr<ExtraOutfitItem> mark;  // none on a gift, loot or what a script added
		Piece*                           piece{ nullptr };

		template <class T>
		bool HasType() const
		{
			static_assert(std::is_same_v<T, ExtraWorn>);
			return piece && piece->worn;
		}

		template <class T>
		const T* GetByType() const
		{
			static_assert(std::is_same_v<T, ExtraOutfitItem>);
			return mark.get();
		}
	};

	struct InventoryEntryData
	{
		TESBoundObject*                              object{ nullptr };
		std::int32_t                                 countDelta{ 0 };
		std::unique_ptr<std::vector<ExtraDataList*>> extraLists;
	};

	struct InventoryChanges
	{
		std::unique_ptr<std::vector<InventoryEntryData*>> entryList;
	};

	struct ExtraContainerChanges
	{
		InventoryChanges* changes{ nullptr };
	};

	struct ActorState
	{
		bool drawn{ false };

		bool IsWeaponDrawn() const { return drawn; }
	};

	struct TESObjectREFR : TESForm
	{
	};

	struct Actor : TESObjectREFR
	{
		struct Extra
		{
			const ExtraLeveledCreature* leveled{ nullptr };
			const Actor*                owner{ nullptr };

			template <class T>
			const T* GetByType() const
			{
				if constexpr (std::is_same_v<T, ExtraContainerChanges>) {
					return owner->Changes();
				} else {
					static_assert(std::is_same_v<T, ExtraLeveledCreature>);
					return leveled;
				}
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

		mutable std::vector<Piece> bag;  // single items, for outfits with pieces

		std::set<FormID> carried;           // the outfits whose items are in the inventory
		int              gifts{ 0 };        // items without the mark, half of them with other extra data
		FormID           worn{ 0 };         // the outfit the actor has on
		int              dressed{ 0 };      // UpdateWornGear calls
		bool             weapons{ false };  // the last one was for the weapons too
		bool             dead{ false };
		bool             disabled{ false };
		bool             loaded{ true };
		ActorState       state;

		Actor() { extraList.owner = this; }

		// the inventory as the game keeps it, made from carried and gifts
		const ExtraContainerChanges* Changes() const
		{
			_lists.clear();
			_entries.clear();
			_changes.entryList = std::make_unique<std::vector<InventoryEntryData*>>();
			const auto add = [&](bool a_extra, FormID a_outfit) {
				auto& entry = _entries.emplace_back(std::make_unique<InventoryEntryData>());
				if (a_extra) {
					auto& list = _lists.emplace_back(std::make_unique<ExtraDataList>());
					if (a_outfit) {
						list->mark = std::make_unique<ExtraOutfitItem>(a_outfit);
					}
					entry->extraLists = std::make_unique<std::vector<ExtraDataList*>>(1, list.get());
				}
				entry->object = &_any;
				entry->countDelta = 1;
				_changes.entryList->push_back(entry.get());
			};
			std::map<TESBoundObject*, InventoryEntryData*> kinds;
			for (auto& piece : bag) {
				auto*& entry = kinds[piece.object];
				if (!entry) {
					entry = _entries.emplace_back(std::make_unique<InventoryEntryData>()).get();
					entry->object = piece.object;
					entry->extraLists = std::make_unique<std::vector<ExtraDataList*>>();
					_changes.entryList->push_back(entry);
				}
				entry->countDelta += piece.there;
				if (piece.mark || piece.worn) {
					auto& list = _lists.emplace_back(std::make_unique<ExtraDataList>());
					list->piece = &piece;
					if (piece.mark) {
						list->mark = std::make_unique<ExtraOutfitItem>(piece.mark);
					}
					entry->extraLists->push_back(list.get());
				}
			}
			for (int i = 0; i < gifts; ++i) {
				add(i % 2 != 0, 0);
			}
			for (const auto outfit : carried) {
				add(true, outfit);
			}
			_container.changes = &_changes;
			return &_container;
		}

		bool     IsPlayerRef() const { return false; }
		TESNPC*  GetActorBase() { return base; }
		bool     Is3DLoaded() const { return loaded; }
		bool     IsDead() const { return dead; }
		bool     IsChild() const { return base && base->race && base->race->child; }
		bool     IsDisabled() const { return disabled; }
		bool     IsDeleted() const { return false; }
		Runtime& GetReferenceRuntimeData() { return runtime; }
		void     SetScale(float) { ++scaled; }

		ActorState* AsActorState() { return &state; }
		bool        HasOutfitItems(BGSOutfit* a_outfit) const { return carried.contains(a_outfit->id) || HasPieces(a_outfit->id); }
		bool        HasPieces(FormID a_mark) const
		{
			return std::ranges::any_of(bag, [&](const Piece& a_piece) { return a_piece.mark == a_mark; });
		}

		// what the game's own code did with made-up bags in an emulator (1.7.104): for a worn item another one of the same kind
		// goes first, and a mark without an item is never done
		void RemovePieces(FormID a_mark)
		{
			for (;;) {
				const auto it = std::ranges::find_if(bag, [&](const Piece& a_piece) { return a_mark ? a_piece.mark == a_mark : a_piece.mark != 0; });
				if (it == bag.end()) {
					return;
				}
				if (!it->there) {
					fake::g_endless = true;
					return;
				}
				if (std::exchange(it->worn, false)) {
					const auto other = std::ranges::find_if(bag, [&](const Piece& a_piece) { return &a_piece != &*it && a_piece.object == it->object && a_piece.there; });
					if (other != bag.end()) {
						bag.erase(other);
						continue;
					}
					if (auto own = base->container.find(it->object); own != base->container.end() && own->second > 0) {
						--own->second;
						continue;
					}
				}
				bag.erase(it);
			}
		}

		// the items are made only when none of the outfit is there, then the first one of each kind goes on
		void WearPieces(const BGSOutfit& a_outfit)
		{
			if (!HasPieces(a_outfit.id)) {
				for (auto* object : a_outfit.pieces) {
					bag.push_back({ object, a_outfit.id });
				}
			}
			for (const auto* object : a_outfit.pieces) {
				const auto it = std::ranges::find_if(bag, [&](const Piece& a_piece) { return a_piece.object == object && a_piece.mark == a_outfit.id; });
				if (it != bag.end()) {
					it->worn = true;
				}
			}
		}

		void RemoveOutfitItems(BGSOutfit* a_outfit)
		{
			RemovePieces(a_outfit ? a_outfit->id : 0);
			if (!a_outfit) {  // the items of every outfit
				carried.clear();
				worn = 0;
				return;
			}
			carried.erase(a_outfit->id);
			worn = worn == a_outfit->id ? 0 : worn;
		}

	private:
		mutable TESBoundObject                                   _any;
		mutable std::vector<std::unique_ptr<ExtraDataList>>      _lists;
		mutable std::vector<std::unique_ptr<InventoryEntryData>> _entries;
		mutable InventoryChanges                                 _changes;
		mutable ExtraContainerChanges                            _container;
	};

	struct BGSEquipSlot;

	struct ActorEquipManager
	{
		static ActorEquipManager* GetSingleton()
		{
			static ActorEquipManager manager;
			return &manager;
		}
		bool UnequipObject(Actor*, TESBoundObject* a_object, ExtraDataList* a_extra, std::uint32_t a_count, const BGSEquipSlot*, bool a_queue, bool a_force, bool, bool a_now)
		{
			const bool ok = a_extra && a_extra->piece && a_extra->piece->object == a_object && a_count == 1 && !a_queue && a_force && a_now;
			if (ok) {
				a_extra->piece->worn = false;
			}
			return ok;
		}
	};

	// the outfit changes the loaded save has
	struct BGSSaveLoadGame
	{
		std::map<FormID, std::uint32_t> changes;

		bool GetChange(TESForm* a_form, std::uint32_t a_flags) const
		{
			const auto it = changes.find(a_form->id);
			return it != changes.end() && (it->second & a_flags) != 0;
		}
		static BGSSaveLoadGame* GetSingleton()
		{
			static BGSSaveLoadGame game;
			return &game;
		}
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

namespace fake
{
	inline bool g_spid = false;  // SPID's DLL is loaded
	// SPID's place inside UpdateWornGear: gets the record's outfit, returns the one to wear
	inline RE::BGSOutfit* (*g_wornGear)(RE::Actor*, RE::BGSOutfit*) = nullptr;
}

namespace REX::W32
{
	inline void* GetModuleHandleA(const char* a_name)
	{
		return fake::g_spid && std::string_view(a_name) == "po3_SpellPerkItemDistributor.dll" ? &fake::g_spid : nullptr;
	}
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

	struct RelocationID
	{
		std::uint64_t se;
		std::uint64_t ae;
	};

	// the one game function Sizes.cpp calls by its address: the game dresses an actor from the record
	template <class F>
	struct Relocation
	{
		Relocation(RelocationID a_id) { fake::g_wrongAddress = a_id.se != 24234 || a_id.ae != 418622; }

		void operator()(RE::TESNPC* a_npc, RE::TESObjectREFR* a_ref, bool, bool a_weapons, bool, bool) const
		{
			auto* actor = static_cast<RE::Actor*>(a_ref);
			++actor->dressed;
			actor->weapons = a_weapons;
			const auto* outfit = fake::g_wornGear ? fake::g_wornGear(actor, a_npc->defaultOutfit) : a_npc->defaultOutfit;
			if (outfit) {
				actor->WearPieces(*outfit);
				actor->carried.insert(actor->worn = outfit->id);
			}
		}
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

#define RELOCATION_ID(a_se, a_ae) REL::RelocationID{ a_se, a_ae }
