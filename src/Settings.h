// NPC Height and Weight Fix - SPDX-License-Identifier: GPL-3.0-or-later (see LICENSE and NOTICE)
#pragma once
// The settings (Host.h says from which file), kept free of CommonLib so tests/sizes_test.cpp can read it. The file is
// optional and not in the download (a mod manager update would overwrite a player's edit): missing, or a key missing or
// not understood, means the default. The repo's NPCHeightWeightFix.ini is the sample the README points to.
#include <algorithm>
#include <cctype>
#include <istream>
#include <string>
#include <string_view>

namespace nhwf
{
	struct Settings
	{
		bool height{ true };    // bHeight: put reset heights back
		bool weight{ true };    // bWeight: put reset weights back
		bool outfit{ true };    // bOutfit: put reset outfits back
		bool details{ false };  // bDetails: one more log line per NPC that was put back

		bool operator==(const Settings&) const = default;
	};

	inline std::string_view Trim(std::string_view a_text)
	{
		const auto first = a_text.find_first_not_of(" \t\r\n");
		if (first == std::string_view::npos) {
			return {};
		}
		return a_text.substr(first, a_text.find_last_not_of(" \t\r\n") - first + 1);
	}

	inline bool EqualNoCase(std::string_view a_left, std::string_view a_right)
	{
		return std::equal(a_left.begin(), a_left.end(), a_right.begin(), a_right.end(), [](char a, char b) {
			return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
		});
	}

	// [Section] lines are allowed and ignored; ; and # start a comment
	inline Settings ReadSettings(std::istream& a_in)
	{
		Settings    settings;
		std::string line;
		while (std::getline(a_in, line)) {
			std::string_view text{ line };
			if (text.starts_with("\xEF\xBB\xBF")) {
				text.remove_prefix(3);  // Notepad's UTF-8 mark
			}
			text = text.substr(0, text.find_first_of(";#"));
			const auto eq = text.find('=');
			if (eq == std::string_view::npos) {
				continue;
			}
			const auto key = Trim(text.substr(0, eq));
			const auto value = Trim(text.substr(eq + 1));
			bool*      target = nullptr;
			if (EqualNoCase(key, "bHeight")) {
				target = &settings.height;
			} else if (EqualNoCase(key, "bWeight")) {
				target = &settings.weight;
			} else if (EqualNoCase(key, "bOutfit")) {
				target = &settings.outfit;
			} else if (EqualNoCase(key, "bDetails")) {
				target = &settings.details;
			} else {
				continue;
			}
			if (EqualNoCase(value, "true") || value == "1") {
				*target = true;
			} else if (EqualNoCase(value, "false") || value == "0") {
				*target = false;
			}
		}
		return settings;
	}
}
