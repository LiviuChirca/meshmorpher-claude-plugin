// Copyright 2017-2026 SC Pug Life Studio S.R.L. MIT licence.
#pragma once

#include <string>

#include "nlohmann/json.hpp"

using Json = nlohmann::json;

namespace mmb
{
	/** One compact line: no raw newline can appear in the output. */
	inline std::string Dump(const Json& value)
	{
		return value.dump(-1, ' ', false, Json::error_handler_t::replace);
	}

	/** A discarded value (is_discarded) when the text is not JSON. */
	inline Json ParseJson(const std::string& text)
	{
		return Json::parse(text, nullptr, false);
	}

	inline std::string StringOr(const Json& object, const char* key, const std::string& fallback = std::string())
	{
		if (object.is_object())
		{
			const auto found = object.find(key);
			if (found != object.end() && found->is_string())
			{
				return found->get<std::string>();
			}
		}
		return fallback;
	}

	inline const Json* Member(const Json& object, const char* key)
	{
		if (object.is_object())
		{
			const auto found = object.find(key);
			if (found != object.end())
			{
				return &*found;
			}
		}
		return nullptr;
	}
}
