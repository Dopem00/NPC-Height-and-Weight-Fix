// NPC Height and Weight Fix - SPDX-License-Identifier: GPL-3.0-or-later (see LICENSE and NOTICE)
#include "Host.h"
#include "Sizes.h"
#include "Book.h"
#include "Needed.h"

// SkyPatcher writes TESNPC::height and ::weight (height= and weight= lines, also the ones SynthEBD generates) once, at
// kDataLoaded. Loading a save or quitting to the main menu first undoes the running game: the game walks its list of
// changed forms and constructs an NPC record again from its plugin files when the record carries a change it cannot undo
// in place (README, "The cause"). The record then has the plugin's height and weight, and SkyPatcher's kPostLoadGame pass
// does not write them again. The NPC is another size than after the first load.
//
// Here:
//   kDataLoaded, before SkyPatcher   note the plugin file's values (DLLs load, and so register, in name order)
//   first kPreLoadGame / kNewGame    keep a note of each NPC the game-start patchers resized, free the rest. None: done,
//                                    nothing below runs
//   SKSE's revert call               right before the game undoes a session, for a load and for quitting to the main menu:
//   or kPreLoadGame, if earlier      remember which values are at the plugin's already. Another mod did that (Book.h)
//   kPostLoadGame / later kNewGame   put back the other values that are at the plugin's now
//   then, on the main thread         the same for the temporary records of leveled NPCs, and SetScale with the actor's
//                                    own scale on the loaded actors concerned, so the 3D takes the height
//   TESObjectLoadedEvent, 60 s       the same for an actor whose 3D finishes loading right after that
//
// The player's record is never touched (RaceMenu and the save own it). A body that is already loaded shows a weight that
// was put back from its next 3D load on: rebuilding it needs a full 3D reset, which is not worth it here.

namespace nhwf::sizes
{
	namespace
	{
		constexpr std::int64_t kArmMs = 60000;

		std::mutex                g_lock;  // g_book, g_settings
		Book                      g_book;
		Settings                  g_settings;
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

		RE::TESNPC* Record(Book::ID a_id) { return RE::TESForm::LookupByID<RE::TESNPC>(a_id); }

		// g_lock held
		void NoteStart()
		{
			ForEachRecord([](const RE::TESNPC* a_npc) { g_book.NoteStart(a_npc->GetFormID(), { a_npc->height, a_npc->weight }); });
			g_book.CloseStart();
			if (g_book.Size()) {
				logger::info("Watching {}: {} and {} were set at game start by SkyPatcher or another mod.", Count(g_book.Size(), "NPC"),
					Count(g_book.HeightsSet(), "height"), Count(g_book.WeightsSet(), "weight"));
			} else {
				logger::info("No NPC height or weight was set at game start, so there is nothing to do in this session. If you do use "
							 "SkyPatcher height= or weight= lines, check that {} and SkyPatcher.dll still have their own names.",
					host::kDll);
			}
		}

		// g_lock held
		void Look()
		{
			g_book.Look([](Book::ID a_id, Values& a_now) {
				const auto* npc = Record(a_id);
				if (npc) {
					a_now = { npc->height, npc->weight };
				}
				return npc != nullptr;
			});
		}

		// height and weight are template traits: follow the template while the record uses its traits and it is an NPC.
		// a_list: the chain ended at a leveled list
		const RE::TESNPC* TraitSource(const RE::TESNPC* a_npc, bool& a_list)
		{
			a_list = false;
			for (int i = 0; a_npc && i < 16; ++i) {
				if (!a_npc->actorData.templateUseFlags.all(RE::ACTOR_BASE_DATA::TEMPLATE_USE_FLAG::kTraits) || !a_npc->baseTemplateForm) {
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
		// from the placed base (originalBase) and the NPC its leveled list picked (templateBase): the placed base's trait
		// chain decides, and the picked NPC's where that ends at a leveled list. g_lock held
		const Note* NoteFor(RE::Actor* a_actor, RE::TESNPC* a_npc)
		{
			if (!a_npc->IsDynamicForm()) {
				return Find(a_npc);
			}
			if (const auto* leveled = a_actor->extraList.GetByType<RE::ExtraLeveledCreature>()) {
				bool              list = true;
				const RE::TESNPC* source = nullptr;
				if (const auto* placed = leveled->originalBase ? leveled->originalBase->As<RE::TESNPC>() : nullptr) {
					source = TraitSource(placed, list);
				}
				if (list) {
					bool ignored = false;
					if (const auto* picked = leveled->templateBase ? leveled->templateBase->As<RE::TESNPC>() : nullptr) {
						source = TraitSource(picked, ignored);
					}
				}
				if (const auto* note = Find(source)) {
					return note;
				}
			}
			return Find(a_npc->GetRootFaceNPC());
		}

		// one loaded actor: its temporary record, then its 3D. True when the size was applied again. Main thread
		bool FixActor(RE::Actor* a_actor)
		{
			if (!a_actor || a_actor->IsPlayerRef()) {
				return false;
			}
			auto* npc = a_actor->GetActorBase();
			if (!npc) {
				return false;
			}
			bool resize = false;
			{
				std::lock_guard lock(g_lock);
				const auto*     note = NoteFor(a_actor, npc);
				if (!note) {
					return false;
				}
				resize = g_settings.height && note->heightReverted;
				if (npc->IsDynamicForm()) {
					const auto out = note->Apply(npc->height, npc->weight, g_settings.height, g_settings.weight);
					resize = resize || out.height == Verdict::kRevert;
				}
			}
			if (!resize || !a_actor->Is3DLoaded()) {
				return false;
			}
			// the same call as Papyrus SetScale, with the scale the reference already has
			a_actor->SetScale(static_cast<float>(a_actor->GetReferenceRuntimeData().refScale) / 100.0f);
			return true;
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
							Guarded("the size of a loaded NPC", [&]() { FixActor(RE::TESForm::LookupByID<RE::Actor>(id)); });
						});
					});
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		void PutBack(std::string_view a_what)
		{
			const auto settings = host::LoadSettings();
			Tally      tally;
			{
				std::lock_guard lock(g_lock);
				g_settings = settings;
				g_book.PutBack(settings.height, settings.weight, [&](Book::ID a_id, auto&& a_check) {
					auto* npc = Record(a_id);
					if (!npc) {
						return;
					}
					const Values before{ npc->height, npc->weight };
					const auto   out = a_check(npc->height, npc->weight);
					if (out.height == Verdict::kAsNoted && out.weight == Verdict::kAsNoted) {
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
				});
			}
			if (!settings.height && !settings.weight) {
				logger::info("{}: bHeight and bWeight are both false in {}, nothing put back.", a_what, host::kIni);
				return;
			}
			if (tally.heights) {
				static std::once_flag once;
				std::call_once(once, []() {
					if (auto* events = RE::ScriptEventSourceHolder::GetSingleton()) {
						events->AddEventSink<RE::TESObjectLoadedEvent>(LoadedSink::Get());
					}
				});
				g_armUntil.store(NowMs() + kArmMs);
			}
			SKSE::GetTaskInterface()->AddTask([what = std::string(a_what), tally]() {
				Guarded("the size of the NPCs around the player", [&]() {
					std::size_t resized = 0;
					if (auto* lists = RE::ProcessLists::GetSingleton()) {
						// not ForAllActors: it looks up non-const handles, which would need one more address (ID 12785)
						for (const auto* list : lists->allProcesses) {
							if (!list) {
								continue;
							}
							for (const auto& handle : *list) {
								if (const auto actor = handle.get()) {
									resized += FixActor(actor.get());
								}
							}
						}
					}
					logger::info("{}", LoadLine(what, tally, resized));
				});
			});
		}

		void OnDataLoaded()
		{
			std::lock_guard lock(g_lock);
			ForEachRecord([](const RE::TESNPC* a_npc) { g_book.NoteFile(a_npc->GetFormID(), { a_npc->height, a_npc->weight }); });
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
			if (const auto missing = Missing(table, ae); !missing.empty()) {
				logger::error("Not active: {} of {} needed addresses are not in {} (first: {}). Update your Address Library.", missing.size(),
					kNeeded.size(), file, missing.front().name);
				return false;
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
