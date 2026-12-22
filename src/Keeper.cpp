// SkyPatcher Height and Weight Keeper - SPDX-License-Identifier: GPL-3.0-or-later (see LICENSE and NOTICE)
#include "PCH.h"
#include "Keeper.h"
#include "Book.h"
#include "Settings.h"

// SkyPatcher writes TESNPC::height and ::weight (height= and weight= lines, also the ones SynthEBD generates) once, at
// kDataLoaded. Loading a save while a game is running first undoes the running game: it walks that game's list of
// changed forms and constructs an NPC record again from its plugin files when the record carries a change the game
// cannot undo in place (README, "The cause"). The record then has the plugin's height and weight, and SkyPatcher's
// kPostLoadGame pass does not write them again. The NPC is another size than after the first load.
//
// Here:
//   kDataLoaded, before SkyPatcher   note the plugin file's values (DLLs load, and so register, in name order)
//   first kPreLoadGame / kNewGame    note the values all game-start patchers left
//   kPostLoadGame / later kNewGame   a value that is back at the file's while the note differs is put back (Book.h)
//   then, on the main thread         the same for the temporary records of leveled NPCs, and SetScale with the actor's
//                                    own scale on the loaded actors concerned, so the 3D takes the height
//   TESObjectLoadedEvent, 60 s       the same for an actor whose 3D finishes loading right after that
//
// The player's record is never touched (RaceMenu and the save own it). A body that is already loaded shows a weight that
// was put back from its next 3D load on: rebuilding it needs a full 3D reset, which is not worth it here.

namespace hwk::keeper
{
	namespace
	{
		constexpr auto         kIni = "Data/SKSE/Plugins/HeightWeightKeeper.ini";
		constexpr std::int64_t kArmMs = 60000;

		std::mutex                g_lock;  // g_book, g_settings
		Book                      g_book;
		Settings                  g_settings;
		std::atomic<std::int64_t> g_armUntil{ 0 };

		std::int64_t NowMs()
		{
			return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
		}

		Settings LoadSettings()
		{
			std::ifstream in(kIni);
			return in ? ReadSettings(in) : Settings{};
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

		// g_lock held
		void NoteStart()
		{
			ForEachRecord([](const RE::TESNPC* a_npc) { g_book.NoteStart(a_npc->GetFormID(), { a_npc->height, a_npc->weight }); });
			g_book.CloseStart();
			if (g_book.HeightsSet() || g_book.WeightsSet()) {
				logger::info("Watching {}: {} and {} were set at game start by SkyPatcher or another mod.", Count(g_book.Size(), "NPC"),
					Count(g_book.HeightsSet(), "height"), Count(g_book.WeightsSet(), "weight"));
			} else {
				logger::warn("No NPC height or weight was set at game start, so there is nothing to keep. If you do use SkyPatcher height= "
							 "or weight= lines, check that HeightWeightKeeper.dll and SkyPatcher.dll still have their own names.");
			}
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
					const auto out = Book::Apply(*note, npc->height, npc->weight, g_settings.height, g_settings.weight);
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
					SKSE::GetTaskInterface()->AddTask([id = a_event->formID]() { FixActor(RE::TESForm::LookupByID<RE::Actor>(id)); });
				}
				return RE::BSEventNotifyControl::kContinue;
			}
		};

		void PutBack(std::string_view a_what)
		{
			const auto settings = LoadSettings();
			Tally      tally;
			{
				std::lock_guard lock(g_lock);
				g_settings = settings;
				if (!settings.height && !settings.weight) {
					logger::info("{}: bHeight and bWeight are both false in HeightWeightKeeper.ini, nothing checked.", a_what);
					return;
				}
				ForEachRecord([&](RE::TESNPC* a_npc) {
					const Values before{ a_npc->height, a_npc->weight };
					const auto   out = g_book.Check(a_npc->GetFormID(), a_npc->height, a_npc->weight, settings.height, settings.weight);
					if (out.height == Verdict::kAsNoted && out.weight == Verdict::kAsNoted) {
						return;
					}
					const auto label = Label(a_npc);
					tally.Add(out, label);
					if (settings.details && out.height == Verdict::kRevert) {
						logger::info("  {}: height {:.4f} -> {:.4f}", label, before.height, a_npc->height);
					}
					if (settings.details && out.weight == Verdict::kRevert) {
						logger::info("  {}: weight {:.1f} -> {:.1f}", label, before.weight, a_npc->weight);
					}
				});
			}
			if (tally.heights) {
				g_armUntil.store(NowMs() + kArmMs);
			}
			SKSE::GetTaskInterface()->AddTask([what = std::string(a_what), tally]() {
				std::size_t resized = 0;
				if (auto* lists = RE::ProcessLists::GetSingleton()) {
					// not ForAllActors: it looks up non-const handles, and VR has no address for that (ID 12785)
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
		}
	}

	void OnDataLoaded()
	{
		{
			std::lock_guard lock(g_lock);
			ForEachRecord([](const RE::TESNPC* a_npc) { g_book.NoteFile(a_npc->GetFormID(), { a_npc->height, a_npc->weight }); });
		}
		if (auto* events = RE::ScriptEventSourceHolder::GetSingleton()) {
			events->AddEventSink<RE::TESObjectLoadedEvent>(LoadedSink::Get());
		}
	}

	void OnPreLoad()
	{
		g_armUntil.store(0);
		std::lock_guard lock(g_lock);
		if (!g_book.Closed()) {
			NoteStart();
		}
	}

	void OnPostLoad()
	{
		PutBack("Save loaded");
	}

	void OnNewGame()
	{
		g_armUntil.store(0);
		{
			std::lock_guard lock(g_lock);
			if (!g_book.Closed()) {
				NoteStart();
				return;
			}
		}
		PutBack("New game");
	}
}
