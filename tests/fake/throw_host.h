// SPDX-License-Identifier: GPL-3.0-or-later (see LICENSE and NOTICE)
#pragma once
// For throw_test.cpp: the log of the single plugin, which is SKSE::log here (SKSE/SKSE.h next to this file)
#include "Host.h"

inline std::string Log() { return SKSE::log::g_text; }
inline void        BreakLog(bool a_broken) { SKSE::log::g_fails = a_broken; }
