// NPC Height and Weight Fix - SPDX-License-Identifier: GPL-3.0-or-later (see LICENSE and NOTICE)
#pragma once
#include <SKSE/SKSE.h>

namespace nhwf::sizes
{
	// at SKSE plugin load: checks the addresses and asks SKSE for its revert call. False, with one log line: stay off
	bool Start();

	// every SKSE message, only after Start returned true
	void OnMessage(SKSE::MessagingInterface::Message* a_msg);
}
