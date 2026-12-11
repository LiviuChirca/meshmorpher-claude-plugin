// Copyright 2017-2026 SC Pug Life Studio S.R.L. MIT licence.
#include "Options.h"

#include <cstdlib>

#include "Util.h"

namespace mmb
{
	namespace
	{
		bool ParseSeconds(const std::string& text, double& out)
		{
			char* end = nullptr;
			const double value = std::strtod(text.c_str(), &end);
			if (end == text.c_str() || *end != '\0' || !(value >= 0.0))
			{
				return false;
			}
			out = value;
			return true;
		}
	}

	Options ParseOptions(const std::vector<std::string>& args)
	{
		Options options;
		bool bInstanceGiven = false;
		bool bDirGiven = false;
		bool bExeGiven = false;

		for (size_t index = 0; index < args.size(); ++index)
		{
			std::string name = args[index];
			std::string value;
			bool bHasValue = false;
			const size_t equals = name.find('=');
			if (StartsWith(name, "--") && equals != std::string::npos)
			{
				value = name.substr(equals + 1);
				name = name.substr(0, equals);
				bHasValue = true;
			}

			if (name == "--version")
			{
				options.bVersion = true;
				continue;
			}
			if (name == "--list")
			{
				options.bList = true;
				continue;
			}
			if (name == "--selftest")
			{
				options.bSelfTest = true;
				continue;
			}

			const bool bKnownValue = name == "--instance" || name == "--descriptor-dir" || name == "--init-wait"
				|| name == "--call-wait" || name == "--launch-wait" || name == "--heartbeat" || name == "--exe"
				|| name == "--log-file";
			if (!bKnownValue)
			{
				options.Warnings.push_back("ignored argument '" + args[index] + "'");
				continue;
			}
			if (!bHasValue)
			{
				if (index + 1 >= args.size())
				{
					options.Warnings.push_back("missing value for " + name);
					continue;
				}
				value = args[++index];
			}

			if (name == "--instance")
			{
				options.Instance = Trim(value);
				bInstanceGiven = !options.Instance.empty();
			}
			else if (name == "--descriptor-dir")
			{
				options.DescriptorDir = value;
				bDirGiven = !value.empty();
			}
			else if (name == "--exe")
			{
				options.Exe = value;
				bExeGiven = !value.empty();
			}
			else if (name == "--log-file")
			{
				options.LogFile = value;
			}
			else
			{
				double seconds = 0.0;
				if (!ParseSeconds(value, seconds))
				{
					options.Warnings.push_back("invalid value '" + value + "' for " + name);
					continue;
				}
				if (name == "--init-wait")
				{
					options.InitWaitSeconds = seconds;
				}
				else if (name == "--call-wait")
				{
					options.CallWaitSeconds = seconds;
				}
				else if (name == "--launch-wait")
				{
					options.LaunchWaitSeconds = seconds;
				}
				else
				{
					options.HeartbeatSeconds = seconds;
				}
			}
		}

		if (!bInstanceGiven)
		{
			options.Instance = Trim(GetEnv("MESHMORPHER_INSTANCE"));
		}
		if (!bDirGiven)
		{
			options.DescriptorDir = GetEnv("MESHMORPHER_MCP_DIR");
		}
		if (!bExeGiven)
		{
			options.Exe = GetEnv("MESHMORPHER_EXE");
		}
		return options;
	}
}
