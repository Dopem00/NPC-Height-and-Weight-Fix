// NPC Height and Weight Fix - SPDX-License-Identifier: GPL-3.0-or-later (see LICENSE and NOTICE)
#include "Host.h"
#include "Sizes.h"
#include "Book.h"
#include "Needed.h"

// SkyPatcher writes TESNPC::height and ::weight (height= and weight= lines, also the ones SynthEBD generates) and the two
// outfits (outfitDefault= and outfitSleep= lines) once, at kDataLoaded. Loading a save or quitting to the main menu first undoes the running game: the game walks its list of
// changed forms and constructs an NPC record again from its plugin files when the record carries a change it cannot undo
// in place (README, "The cause"). The record then has the plugin's values, and SkyPatcher's kPostLoadGame pass does not
// write them again. The NPC is another size, or wears other clothes, than after the first load.
//
// Here:
//   kDataLoaded, before SkyPatcher   note the plugin file's values (DLLs load, and so register, in name order)
//   first kPreLoadGame / kNewGame    keep a note of each NPC the game-start patchers changed, free the rest. None: done,
//                                    nothing below runs
//   SKSE's revert call               right before the game undoes a session, for a load and for quitting to the main menu:
//   or kPreLoadGame, if earlier      remember which values are at the plugin's already. Another mod did that (Book.h)
//   kPostLoadGame / later kNewGame   put back the other values that are at the plugin's now. An outfit only when the loaded
//                                    save has no change of its own for it
//   then, on the main thread         the same for the temporary records of leveled NPCs, and on the loaded actors concerned:
//                                    SetScale with the actor's own scale, so the 3D takes the height, and the plugin's
//                                    outfit off and the right one on, as the load dressed them from the reset record.
//                                    SPID can have dressed them during the load too: the same with its outfit
//   TESObjectLoadedEvent, 60 s       the same for an actor whose 3D finishes loading right after that
//
// The player's record is never touched (RaceMenu and the save own it). A body that is already loaded shows a weight that
// was put back from its next 3D load on: rebuilding it needs a full 3D reset, which is not worth it here. A sleep outfit
// is put back in the record only: someone asleep right at the load changes at the next sleep.

namespace nhwf::sizes
{
	namespace
	{
		constexpr std::int64_t kArmMs = 60000;

		std::mutex                g_lock;  // g_book, g_keep
		Book                      g_book;
		Keep                      g_keep;
		bool                      g_outfits{ true };  // false: an address the outfits need is missing. Set once, in Start
		std::atomic<std::int64_t> g_armUntil{ 0 };
		std::atomic<bool>         g_off{ false };  // Guarded caught something: no more work in this session

		// SKSE's revert call, its tasks and the game's events have no try/catch of their own: an exception that leaves one of
		// them closes the game. Here it turns this fix off, because a look or a put back may be half done
		template <class F>
		void Guarded(const char* a_where, F&& a_func) noexcept
		{
			if (g_off.load()) {
				return;
			}
			const auto off = [&](const char* a_why) {
				g_off.store(true);
				try {
					logger::error("Off for this session: {} failed ({}).", a_where, a_why);
				} catch (...) {  // no memory for the log line either
				}
			};
			try {
				a_func();
			} catch (const std::exception& e) {
				off(e.what());
			} catch (...) {
				off("unknown exception");
			}
		}

		std::int64_t NowMs()
		{
			return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
		}

		// every NPC record of the load order but the player's
		template <class F>
		void ForEachRecord(F&& a_func)
		{
			if (auto* data = RE::TESDataHandler::GetSingleton()) {
				for (auto* npc : data->GetFormArray<RE::TESNPC>()) {
					if (npc && !npc->IsPlayer() && !npc->IsDynamicForm()) {
						a_func(npc);
					}
				}
			}
		}

		std::string Label(const RE::TESNPC* a_npc)
		{
			const char* name = a_npc->GetName();
			return std::format("{} {:08X}", name && *name ? name : "unnamed", a_npc->GetFormID());
		}

		RE::TESNPC* Record(ID a_id) { return RE::TESForm::LookupByID<RE::TESNPC>(a_id); }

		// what the record has now. Outfits that cannot be put back read as none, so they never get a note
		Values Read(const RE::TESNPC* a_npc)
		{
			const auto id = [](const RE::BGSOutfit* a_outfit) { return g_outfits && a_outfit ? a_outfit->GetFormID() : 0; };
			return { a_npc->height, a_npc->weight, id(a_npc->defaultOutfit), id(a_npc->sleepOutfit) };
		}

		constexpr int kListDepth = 5;  // leveled lists inside leveled lists. A broken one can hold itself

		// true when the item, or every pick of the leveled list at every level, covers the body
		bool CoversBody(RE::TESForm* a_item, int a_depth = 0)
		{
			if (!a_item || a_depth > kListDepth) {
				return false;
			}
			if (const auto* armor = a_item->As<RE::TESObjectARMO>()) {
				return armor->HasPartOf(RE::BGSBipedObjectForm::BipedObjectSlot::kBody);
			}
			const auto* list = a_item->As<RE::TESLevItem>();
			if (!list || list->chanceNone || list->chanceGlobal) {
				return false;
			}
			bool first = false;  // one that covers can be picked from level 1 on
			bool all = true;
			for (const auto& entry : list->entries) {
				const bool covers = entry.count && CoversBody(entry.form, a_depth + 1);
				first = first || (covers && entry.level <= 1);
				all = all && covers;
			}
			return first && (all || (list->llFlags & RE::TESLeveledList::kUseAll));
		}

		bool CoversBody(const RE::BGSOutfit* a_outfit)
		{
			return a_outfit && std::ranges::any_of(a_outfit->outfitItems, [](auto* a_item) { return CoversBody(a_item); });
		}

		// runs a_rule(now, saved) of Book.h on the record and writes what it put back. The fields are written directly, as
		// SkyPatcher does: the game's own setters would mark the record as changed and so put it into the save
		template <class F>
		Outcome Check(RE::TESNPC* a_npc, F&& a_rule)
		{
			auto       now = Read(a_npc);
			auto       out = a_rule(now, [&](bool a_sleep) {
				using Change = RE::TESNPC::ChangeFlags::ChangeFlag;
				auto* save = RE::BGSSaveLoadGame::GetSingleton();
				return save && save->GetChange(a_npc, static_cast<std::uint32_t>(a_sleep ? Change::kSleepOutfit : Change::kDefaultOutfit));
			});
			const auto wear = [](RE::BGSOutfit*& a_field, ID a_id) {
				auto* outfit = a_id ? RE::TESForm::LookupByID<RE::BGSOutfit>(a_id) : nullptr;
				if (outfit || !a_id) {
					a_field = outfit;
				}
			};
			// a child never gets an outfit back that would leave them without clothes: the plugin's stays
			if (a_npc->race && a_npc->race->IsChildRace()) {
				const auto bare = [](ID a_id) { return !CoversBody(a_id ? RE::TESForm::LookupByID<RE::BGSOutfit>(a_id) : nullptr); };
				if (out.outfit == Verdict::kRevert && bare(now.outfit)) {
					out.outfit = Verdict::kLeft;
				}
				if (out.sleep == Verdict::kRevert && now.sleep && bare(now.sleep)) {  // none: the default outfit is worn in bed too
					out.sleep = Verdict::kLeft;
				}
			}
			if (out.height == Verdict::kRevert) {
				a_npc->height = now.height;
			}
			if (out.weight == Verdict::kRevert) {
				a_npc->weight = now.weight;
			}
			if (out.outfit == Verdict::kRevert) {
				wear(a_npc->defaultOutfit, now.outfit);
			}
			if (out.sleep == Verdict::kRevert) {
				wear(a_npc->sleepOutfit, now.sleep);
			}
			return out;
		}

		// g_lock held
		void NoteStart()
		{
			ForEachRecord([](const RE::TESNPC* a_npc) { g_book.NoteStart(a_npc->GetFormID(), Read(a_npc)); });
			g_book.CloseStart();
			if (g_book.Size()) {
				logger::info("Watching {}: {}, {} and {} were set at game start by SkyPatcher or another mod.", Count(g_book.Size(), "NPC"),
					Count(g_book.HeightsSet(), "height"), Count(g_book.WeightsSet(), "weight"), Count(g_book.OutfitsSet(), "outfit"));
			} else {
				logger::info("No NPC height, weight or outfit was set at game start, so there is nothing to do in this session. If you do use "
							 "SkyPatcher height=, weight= or outfitDefault= lines, check that {} and SkyPatcher.dll still have their own names.",
					host::kDll);
			}
		}

		// g_lock held
		void Look()
		{
			g_book.Look([](ID a_id, Values& a_now) {
				const auto* npc = Record(a_id);
				if (npc) {
					a_now = Read(npc);
				}
				return npc != nullptr;
			});
		}

		using Part = RE::ACTOR_BASE_DATA::TEMPLATE_USE_FLAG;  // height and weight are kTraits, outfits are kInventory

		// follow the template while the record takes this part from it and it is an NPC. a_list: the chain ended at a leveled list
		const RE::TESNPC* Source(const RE::TESNPC* a_npc, Part a_part, bool& a_list)
		{
			a_list = false;
			for (int i = 0; a_npc && i < 16; ++i) {
				if (!a_npc->actorData.templateUseFlags.all(a_part) || !a_npc->baseTemplateForm) {
					return a_npc;
				}
				const auto* next = a_npc->baseTemplateForm->As<RE::TESNPC>();
				if (!next) {
					a_list = a_npc->baseTemplateForm->Is(RE::FormType::LeveledNPC);
					return a_npc;
				}
				a_npc = next;
			}
			return a_npc;
		}

		// g_lock held
		const Note* Find(const RE::TESNPC* a_npc)
		{
			return a_npc && !a_npc->IsDynamicForm() ? g_book.Find(a_npc->GetFormID()) : nullptr;
		}

		// the note a loaded actor's values come from. A leveled or templated actor has a temporary record (FF......) made
		// from the placed base (originalBase) and the NPC its leveled list picked (templateBase): the placed base's template
		// chain decides, and the picked NPC's where that ends at a leveled list. g_lock held
		const Note* NoteFor(RE::Actor* a_actor, RE::TESNPC* a_npc, Part a_part)
		{
			if (!a_npc->IsDynamicForm()) {
				return Find(a_npc);
			}
			if (const auto* leveled = a_actor->extraList.GetByType<RE::ExtraLeveledCreature>()) {
				bool              list = true;
				const RE::TESNPC* source = nullptr;
				if (const auto* placed = leveled->originalBase ? leveled->originalBase->As<RE::TESNPC>() : nullptr) {
					source = Source(placed, a_part, list);
				}
				if (list) {
					bool ignored = false;
					if (const auto* picked = leveled->templateBase ? leveled->templateBase->As<RE::TESNPC>() : nullptr) {
						source = Source(picked, a_part, ignored);
					}
				}
				if (const auto* note = Find(source)) {
					return note;
				}
			}
			return a_part == Part::kTraits ? Find(a_npc->GetRootFaceNPC()) : nullptr;  // who lends the face says nothing on clothes
		}

		// SPID keeps its hands off an NPC whose record has another outfit than the plugin file, so off everyone who got one at
		// game start. But in each load it decides that after the reset and before kPostLoadGame. The record has the plugin's
		// outfit then, so SPID takes every outfit off and puts its own on (Manager::Load and ApplyOutfit, SPID 7.3.3)
		bool SpidLoaded()
		{
			static const bool loaded = REX::W32::GetModuleHandleA("po3_SpellPerkItemDistributor.dll") != nullptr;
			return loaded;
		}

		// the outfit all outfit items of the actor come from. 0: from none, or from more than one. The game marks the items it
		// makes for an outfit with its ID; gifts, loot and what a script added have no mark. Only reads
		ID OnlyOutfit(const RE::Actor* a_actor)
		{
			const auto* container = a_actor->extraList.GetByType<RE::ExtraContainerChanges>();
			if (!container || !container->changes || !container->changes->entryList) {
				return 0;
			}
			ID only = 0;
			for (const auto* entry : *container->changes->entryList) {
				if (!entry || !entry->extraLists) {
					continue;
				}
				for (const auto* extra : *entry->extraLists) {
					const auto* mark = extra ? extra->GetByType<RE::ExtraOutfitItem>() : nullptr;
					if (!mark) {
						continue;
					}
					if (only && mark->id != only) {
						return 0;
					}
					only = mark->id;
				}
			}
			return only;
		}

		// what the actor has of the items the game made for this outfit
		std::vector<RE::TESForm*> Marked(const RE::Actor* a_actor, const RE::BGSOutfit* a_outfit)
		{
			std::vector<RE::TESForm*> marked;
			const auto*               container = a_actor->extraList.GetByType<RE::ExtraContainerChanges>();
			if (!container || !container->changes || !container->changes->entryList) {
				return marked;
			}
			for (const auto* entry : *container->changes->entryList) {
				if (!entry || !entry->object || !entry->extraLists) {
					continue;
				}
				for (const auto* extra : *entry->extraLists) {
					const auto* mark = extra ? extra->GetByType<RE::ExtraOutfitItem>() : nullptr;
					if (mark && mark->id == a_outfit->GetFormID()) {
						marked.push_back(entry->object);
						break;
					}
				}
			}
			return marked;
		}

		// true when a_item is one of a_of, or a leveled list that can give one
		bool Gives(RE::TESForm* a_item, const std::vector<RE::TESForm*>& a_of, int a_depth = 0)
		{
			if (!a_item || a_depth > kListDepth) {
				return false;
			}
			if (const auto* list = a_item->As<RE::TESLevItem>()) {
				return std::ranges::any_of(list->entries, [&](const RE::LEVELED_OBJECT& a_entry) { return Gives(a_entry.form, a_of, a_depth + 1); });
			}
			return std::ranges::find(a_of, a_item) != a_of.end();
		}

		// the actor has something of the right outfit, but the load lost a piece of it: one that the outfit to take off has as well
		// (see TakeOff). Any other missing piece was stolen, sold or taken by a script, and stays away
		bool LostPiece(const RE::BGSOutfit* a_right, const std::vector<RE::TESForm*>& a_has, const std::vector<RE::TESForm*>& a_wrong)
		{
			return std::ranges::any_of(a_right->outfitItems, [&](auto* a_item) { return !Gives(a_item, a_has) && Gives(a_item, a_wrong); });
		}

		// takes off what the game made for this outfit, and nothing else. False: nothing was done. a_look: only
		// says whether it could. RemoveOutfitItems has two traps:
		// - it takes a marked item off until none is left, and never returns when more are marked than the actor has
		// - for a marked item the actor wears it takes another one of the same kind first, their own or one of another outfit. Not
		//   for one they do not wear, so those come off the body before
		bool TakeOff(RE::Actor* a_actor, const RE::TESNPC* a_npc, RE::BGSOutfit* a_outfit, bool a_look = false)
		{
			const auto* container = a_actor->extraList.GetByType<RE::ExtraContainerChanges>();
			if (!container || !container->changes || !container->changes->entryList) {
				return false;
			}
			std::vector<std::pair<RE::TESBoundObject*, RE::ExtraDataList*>> worn;
			for (const auto* entry : *container->changes->entryList) {
				if (!entry || !entry->object || !entry->extraLists) {
					continue;
				}
				const auto   has = a_npc->GetObjectCount(entry->object) + entry->countDelta;
				std::int32_t marks = 0;
				for (auto* extra : *entry->extraLists) {
					const auto* mark = extra ? extra->GetByType<RE::ExtraOutfitItem>() : nullptr;
					if (!mark || mark->id != a_outfit->GetFormID()) {
						continue;
					}
					++marks;
					if (has > 1 && extra->HasType<RE::ExtraWorn>()) {
						worn.emplace_back(entry->object, extra);
					}
				}
				if (has < marks) {
					logger::warn("  {}: the items of outfit {:08X} are left as they are, {:08X} is marked {} times and there are {}", Label(a_npc),
						a_outfit->GetFormID(), entry->object->GetFormID(), marks, has);
					return false;
				}
			}
			if (a_look) {
				return true;
			}
			for (const auto& [object, extra] : worn) {
				// (.., one, any slot, not queued, forced, no sound, now)
				RE::ActorEquipManager::GetSingleton()->UnequipObject(a_actor, object, extra, 1, nullptr, false, true, false, true);
			}
			a_actor->RemoveOutfitItems(a_outfit);  // never with none: that takes off every outfit
			return true;
		}

		// one loaded actor whose outfit was put back: the load dressed them in a_file, the plugin's, or SPID in its own. Take that
		// off, then the game's own dressing from the record, the same call it makes at a load. Main thread
		bool Dress(RE::Actor* a_actor, RE::TESNPC* a_npc, ID a_file)
		{
			if (a_actor->IsDead() || a_actor->IsDisabled() || a_actor->IsDeleted()) {
				return false;
			}
			if (a_file) {
				auto* outfit = RE::TESForm::LookupByID<RE::BGSOutfit>(a_file);
				if (!outfit || !a_actor->HasOutfitItems(outfit)) {
					return false;  // not wearing it: another mod dresses them, or the right one is on already
				}
				auto*      right = a_npc->defaultOutfit;
				const bool child = a_actor->IsChild();
				// a child only changes when there are clothes to change into
				if (child && (!CoversBody(right) || (a_actor->HasOutfitItems(right) && !TakeOff(a_actor, a_npc, right, true)))) {
					return false;
				}
				const auto wrong = Marked(a_actor, outfit);
				if (!TakeOff(a_actor, a_npc, outfit)) {
					return false;
				}
				// The game makes the items of an outfit only when the actor has none of them, so when a piece has to come back,
				// what is left of the right one goes too. For a child that is also so when the clothes for the body are missing
				if (right && right != outfit && a_actor->HasOutfitItems(right)) {
					const auto has = Marked(a_actor, right);
					if (LostPiece(right, has, wrong) || (child && std::ranges::none_of(has, [](auto* a_item) { return CoversBody(a_item); }))) {
						TakeOff(a_actor, a_npc, right);
					}
				}
			}
			// (npc, ref, always true, the weapons too, always false, false only while the 3D is built)
			using func_t = void(RE::TESNPC*, RE::TESObjectREFR*, bool, bool, bool, bool);
			static REL::Relocation<func_t> updateWornGear{ RELOCATION_ID(24234, 418622) };
			updateWornGear(a_npc, a_actor, true, !a_actor->AsActorState()->IsWeaponDrawn(), false, true);
			return true;
		}

		struct Fixed
		{
			std::size_t resized{ 0 };
			std::size_t dressed{ 0 };
		};

		// one loaded actor: its temporary record, then its 3D and clothes. Main thread
		void FixActor(RE::Actor* a_actor, Fixed& a_fixed)
		{
			if (!a_actor || a_actor->IsPlayerRef()) {
				return;
			}
			auto* npc = a_actor->GetActorBase();
			if (!npc) {
				return;
			}
			bool resize = false;
			bool dress = false;
			ID   file = 0;
			{
				std::lock_guard lock(g_lock);
				// what was put back for this actor: in the record its values come from, or in its temporary one
				const auto put = [&](const Note& a_note, const Keep& a_keep) {
					return npc->IsDynamicForm() ? Check(npc, [&](Values& a_now, auto&& a_saved) { return a_note.ApplyToCopy(a_now, a_keep, a_saved); }) : Outcome{};
				};
				if (const auto* note = NoteFor(a_actor, npc, Part::kTraits)) {
					const auto out = put(*note, { g_keep.height, g_keep.weight, false });
					resize = out.height == Verdict::kRevert || (g_keep.height && note->heightReverted);
				}
				if (const auto* note = g_outfits ? NoteFor(a_actor, npc, Part::kInventory) : nullptr) {
					put(*note, { false, false, g_keep.outfit });
					file = note->outfit.file;
					dress = g_keep.outfit && note->outfit.reverted && Read(npc).outfit == note->outfit.noted;
					// SPID never keeps its hands off a temporary record: what it put on there is meant to be on
					if (dress && file && !npc->IsDynamicForm() && a_actor->Is3DLoaded() && SpidLoaded()) {
						const ID on = OnlyOutfit(a_actor);
						if (on && on != note->outfit.noted && on != note->sleep.noted && on != note->sleep.file && on != Read(npc).sleep) {
							file = on;
						}
					}
				}
			}
			if (!a_actor->Is3DLoaded()) {
				return;
			}
			if (resize) {
				// the same call as Papyrus SetScale, with the scale the reference already has
				a_actor->SetScale(static_cast<float>(a_actor->GetReferenceRuntimeData().refScale) / 100.0f);
				++a_fixed.resized;
			}
			if (dress) {
				a_fixed.dressed += Dress(a_actor, npc, file);
			}
		}

		class LoadedSink final : public RE::BSTEventSink<RE::TESObjectLoadedEvent>
		{
		public:
			static LoadedSink* Get()
			{
				static LoadedSink sink;
				return &sink;
			}

			RE::BSEventNotifyControl ProcessEvent(const RE::TESObjectLoadedEvent* a_event, RE::BSTEventSource<RE::TESObjectLoadedEvent>*) override
			{
				if (a_event && a_event->loaded && NowMs() <= g_armUntil.load()) {
					Guarded("a loaded NPC", [&]() {
						SKSE::GetTaskInterface()->AddTask([id = a_event->formID]() {
							Guarded("the update of a loaded NPC", [&]() {
								Fixed fixed;
								FixActor(RE::TESForm::LookupByID<RE::Actor>(id), fixed);
							});
						});
					});
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		void PutBack(std::string_view a_what)
		{
			const auto settings = host::LoadSettings();
			const Keep keep{ settings.height, settings.weight, settings.outfit };
			Tally      tally;
			{
				std::lock_guard lock(g_lock);
				g_keep = keep;
				g_book.PutBack(keep, [&](ID a_id, auto&& a_check) {
					auto* npc = Record(a_id);
					if (!npc) {
						return;
					}
					const auto before = Read(npc);
					const auto out = Check(npc, a_check);
					if (!out.Any()) {
						return;
					}
					const auto label = Label(npc);
					tally.Add(out, label);
					if (settings.details && out.height == Verdict::kRevert) {
						logger::info("  {}: height {:.4f} -> {:.4f}", label, before.height, npc->height);
					}
					if (settings.details && out.weight == Verdict::kRevert) {
						logger::info("  {}: weight {:.1f} -> {:.1f}", label, before.weight, npc->weight);
					}
					if (settings.details && out.outfit == Verdict::kRevert) {
						logger::info("  {}: outfit {:08X} -> {:08X}", label, before.outfit, Read(npc).outfit);
					}
					if (settings.details && out.sleep == Verdict::kRevert) {
						logger::info("  {}: sleep outfit {:08X} -> {:08X}", label, before.sleep, Read(npc).sleep);
					}
				});
			}
			if (!keep.height && !keep.weight && !keep.outfit) {
				logger::info("{}: bHeight, bWeight and bOutfit are all false in {}, nothing put back.", a_what, host::kIni);
				return;
			}
			if (tally.heights || tally.outfits) {
				static std::once_flag once;
				std::call_once(once, []() {
					if (auto* events = RE::ScriptEventSourceHolder::GetSingleton()) {
						events->AddEventSink<RE::TESObjectLoadedEvent>(LoadedSink::Get());
					}
				});
				g_armUntil.store(NowMs() + kArmMs);
			}
			SKSE::GetTaskInterface()->AddTask([what = std::string(a_what), tally]() {
				Guarded("the update of the NPCs around the player", [&]() {
					Fixed fixed;
					if (auto* lists = RE::ProcessLists::GetSingleton()) {
						// not ForAllActors: it looks up non-const handles, which would need one more address (ID 12785)
						for (const auto* list : lists->allProcesses) {
							if (!list) {
								continue;
							}
							for (const auto& handle : *list) {
								if (const auto actor = handle.get()) {
									FixActor(actor.get(), fixed);
								}
							}
						}
					}
					logger::info("{}", LoadLine(what, tally, fixed.resized, fixed.dressed));
				});
			});
		}

		void OnDataLoaded()
		{
			std::lock_guard lock(g_lock);
			ForEachRecord([](const RE::TESNPC* a_npc) { g_book.NoteFile(a_npc->GetFormID(), Read(a_npc)); });
		}

		void OnPreLoad()
		{
			g_armUntil.store(0);
			std::lock_guard lock(g_lock);
			if (!g_book.Closed()) {
				NoteStart();
			}
			Look();
		}

		// SKSE calls this from the game's own clean-up, right before the records are reset
		void OnRevert(SKSE::SerializationInterface*)
		{
			g_armUntil.store(0);
			Guarded("SKSE's revert call", []() {
				std::lock_guard lock(g_lock);
				Look();
			});
		}

		void OnPostLoad()
		{
			{
				std::lock_guard lock(g_lock);
				if (!g_book.Size()) {
					return;
				}
			}
			PutBack("Save loaded");
		}

		void OnNewGame()
		{
			{
				std::lock_guard lock(g_lock);
				if (!g_book.Closed()) {
					NoteStart();
					return;
				}
				if (!g_book.Size() || !g_book.Looked()) {
					return;  // nothing to watch, or the game has reset nothing since the last put back
				}
			}
			PutBack("New game");
		}

		// CommonLib ends the game when the Address Library file or an ID is missing; here that is one log line and no work
		bool Ready()
		{
			const bool      ae = REL::Module::IsAE();
			const auto      file = std::format("Data/SKSE/Plugins/{}-{}.{}", ae ? "versionlib" : "version", REL::Module::get().version().string(),
					 REL::Module::IsVR() ? "csv" : "bin");
			std::error_code ec;
			if (!std::filesystem::exists(file, ec)) {
				logger::error("Not active: {} was not found. Install the Address Library for your game version.", file);
				return false;
			}
			const REL::Offset2ID table;
			const auto           missing = Missing(table, ae);
			if (const auto first = std::ranges::find(missing, false, &Needed::outfits); first != missing.end()) {
				logger::error("Not active: {} of {} needed addresses are not in {} (first: {}). Update your Address Library.", missing.size(),
					kNeeded.size(), file, first->name);
				return false;
			}
			if (!missing.empty()) {
				g_outfits = false;
				logger::info("Heights and weights only: {} is not in {}, so outfits are not watched.", missing.front().name, file);
			}
			return true;
		}
	}

	bool Start()
	{
		if (!Ready()) {
			return false;
		}
		if (const auto* serialization = SKSE::GetSerializationInterface()) {
			serialization->SetRevertCallback(OnRevert);  // no save or load callback: nothing of this goes into a save
		}
		return true;
	}

	void OnMessage(SKSE::MessagingInterface::Message* a_msg)
	{
		if (g_off.load()) {
			return;
		}
		switch (a_msg->type) {
		case SKSE::MessagingInterface::kDataLoaded:
			OnDataLoaded();
			break;
		case SKSE::MessagingInterface::kPreLoadGame:
			OnPreLoad();
			break;
		case SKSE::MessagingInterface::kPostLoadGame:
			OnPostLoad();
			break;
		case SKSE::MessagingInterface::kNewGame:
			OnNewGame();
			break;
		default:
			break;
		}
	}
}
