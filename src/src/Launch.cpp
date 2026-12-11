// Copyright 2017-2026 SC Pug Life Studio S.R.L. MIT licence.
#include "Launch.h"

#include <windows.h>

#include "Discovery.h"
#include "Json.h"
#include "Util.h"

namespace mmb
{
	namespace
	{
		const wchar_t* const ArpSubKey = L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\MeshMorpher";
		const wchar_t* const ExeName = L"MeshMorpher.exe";

		std::wstring RegistryInstallLocation(HKEY root)
		{
			HKEY key = nullptr;
			if (RegOpenKeyExW(root, ArpSubKey, 0, KEY_QUERY_VALUE | KEY_WOW64_64KEY, &key) != ERROR_SUCCESS)
			{
				return std::wstring();
			}
			wchar_t buffer[2048] = {};
			DWORD size = sizeof(buffer);
			const LONG status = RegGetValueW(key, nullptr, L"InstallLocation", RRF_RT_REG_SZ, nullptr, buffer, &size);
			RegCloseKey(key);
			return status == ERROR_SUCCESS ? std::wstring(buffer) : std::wstring();
		}

		std::wstring QuoteArgument(const std::wstring& argument)
		{
			std::wstring out = L"\"";
			size_t backslashes = 0;
			for (const wchar_t c : argument)
			{
				if (c == L'\\')
				{
					++backslashes;
					continue;
				}
				if (c == L'"')
				{
					out.append(backslashes * 2 + 1, L'\\');
					out.push_back(L'"');
				}
				else
				{
					out.append(backslashes, L'\\');
					out.push_back(c);
				}
				backslashes = 0;
			}
			out.append(backslashes * 2, L'\\');
			out.push_back(L'"');
			return out;
		}
	}

	FAppLocation FindAppExe(const Options& Opts)
	{
		FAppLocation location;

		if (!Opts.Exe.empty())
		{
			const std::wstring exe = Widen(Opts.Exe);
			if (FileExists(exe))
			{
				location.Exe = exe;
				location.Source = "option";
				return location;
			}
			location.Error = "The configured Mesh Morpher executable does not exist: " + Opts.Exe;
			return location;
		}

		for (const std::wstring& folder : SettingsFolders(Opts.DescriptorDir))
		{
			const Json data = ParseJson(ReadTextFile(folder + L"\\app-location.json"));
			const std::wstring exe = Widen(StringOr(data, "exe"));
			if (!exe.empty() && FileExists(exe))
			{
				location.Exe = exe;
				location.Source = "app-location";
				return location;
			}
		}

		for (const HKEY root : {HKEY_CURRENT_USER, HKEY_LOCAL_MACHINE})
		{
			const std::wstring directory = RegistryInstallLocation(root);
			if (directory.empty())
			{
				continue;
			}
			std::wstring candidate = directory;
			if (candidate.back() != L'\\' && candidate.back() != L'/')
			{
				candidate.push_back(L'\\');
			}
			candidate += ExeName;
			if (FileExists(candidate))
			{
				location.Exe = candidate;
				location.Source = "registry";
				return location;
			}
		}

		wchar_t found[MAX_PATH] = {};
		if (SearchPathW(nullptr, ExeName, nullptr, MAX_PATH, found, nullptr) > 0)
		{
			location.Exe = found;
			location.Source = "path";
			return location;
		}

		location.Error = "Mesh Morpher is not installed: no MeshMorpher.exe was found through app-location.json, the installer's "
			"registry entry or PATH. Install the Mesh Morpher app and start it once, or open Unreal Editor with the Mesh Morpher "
			"plugin enabled (it publishes its own connection while it runs), or set MESHMORPHER_EXE.";
		return location;
	}

	FLaunchResult LaunchApp(const std::wstring& Exe, const std::string& Graph)
	{
		FLaunchResult result;

		std::wstring commandLine = QuoteArgument(Exe);
		if (!Graph.empty())
		{
			commandLine += L" " + QuoteArgument(Widen(Graph));
		}
		std::wstring directory = Exe;
		const size_t slash = directory.find_last_of(L"\\/");
		directory = slash == std::wstring::npos ? std::wstring() : directory.substr(0, slash);

		for (int attempt = 0; attempt < 2; ++attempt)
		{
			DWORD flags = CREATE_NEW_PROCESS_GROUP | DETACHED_PROCESS | CREATE_UNICODE_ENVIRONMENT;
			if (attempt == 0)
			{
				flags |= CREATE_BREAKAWAY_FROM_JOB;
			}
			STARTUPINFOW startup = {};
			startup.cb = sizeof(startup);
			PROCESS_INFORMATION info = {};
			std::wstring mutableLine = commandLine;
			if (CreateProcessW(Exe.c_str(), &mutableLine[0], nullptr, nullptr, FALSE, flags, nullptr,
			                   directory.empty() ? nullptr : directory.c_str(), &startup, &info))
			{
				CloseHandle(info.hThread);
				result.bLaunched = true;
				result.Pid = info.dwProcessId;
				result.ProcessHandle = info.hProcess;
				result.bJobBound = attempt == 1;
				return result;
			}
			const DWORD error = GetLastError();
			if (attempt == 0 && error == ERROR_ACCESS_DENIED)
			{
				continue;
			}
			result.Error = "Windows could not start Mesh Morpher (error " + std::to_string(error) + ").";
			return result;
		}
		return result;
	}

	bool IsProcessRunning(void* ProcessHandle)
	{
		return ProcessHandle && WaitForSingleObject(static_cast<HANDLE>(ProcessHandle), 0) == WAIT_TIMEOUT;
	}

	void CloseProcessHandle(void* ProcessHandle)
	{
		if (ProcessHandle)
		{
			CloseHandle(static_cast<HANDLE>(ProcessHandle));
		}
	}
}
