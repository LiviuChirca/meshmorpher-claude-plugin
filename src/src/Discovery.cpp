// Copyright 2017-2026 SC Pug Life Studio S.R.L. MIT licence.
#include "Discovery.h"

#include <algorithm>
#include <climits>
#include <cstdlib>
#include <set>

#include <windows.h>

#include "Util.h"

namespace mmb
{
	namespace
	{
		long long AsInteger(const Json& value)
		{
			if (value.is_number_integer())
			{
				return value.get<long long>();
			}
			if (value.is_number_float())
			{
				return static_cast<long long>(value.get<double>());
			}
			if (value.is_string())
			{
				return std::strtoll(value.get<std::string>().c_str(), nullptr, 10);
			}
			return 0;
		}

		long long IntegerOr(const Json& object, const char* key)
		{
			const Json* found = Member(object, key);
			return found ? AsInteger(*found) : 0;
		}

		bool PrimaryLess(const Instance& a, const Instance& b)
		{
			const bool bEditorA = a.Host == "editor";
			const bool bEditorB = b.Host == "editor";
			if (bEditorA != bEditorB)
			{
				return bEditorB;
			}
			const long long slotA = a.Slot > 0 ? a.Slot : LLONG_MAX;
			const long long slotB = b.Slot > 0 ? b.Slot : LLONG_MAX;
			if (slotA != slotB)
			{
				return slotA < slotB;
			}
			if (a.StartedUtc != b.StartedUtc)
			{
				return a.StartedUtc < b.StartedUtc;
			}
			return a.Pid < b.Pid;
		}

		std::vector<std::wstring> JsonFilesIn(const std::wstring& directory)
		{
			std::vector<std::wstring> files;
			WIN32_FIND_DATAW data;
			HANDLE find = FindFirstFileW((directory + L"\\*.json").c_str(), &data);
			if (find == INVALID_HANDLE_VALUE)
			{
				return files;
			}
			do
			{
				if ((data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) == 0)
				{
					files.push_back(directory + L"\\" + data.cFileName);
				}
			} while (FindNextFileW(find, &data));
			FindClose(find);
			std::sort(files.begin(), files.end());
			return files;
		}

		bool LoadInstance(const std::wstring& path, Instance& out)
		{
			const Json data = ParseJson(ReadTextFile(path));
			return !data.is_discarded() && ParseInstance(data, Narrow(path), out);
		}
	}

	std::vector<std::wstring> SettingsFolders(const std::string& dirOverride)
	{
		std::vector<std::wstring> folders;
		if (!dirOverride.empty())
		{
			folders.push_back(Widen(dirOverride));
			return folders;
		}
		const std::wstring local = Widen(GetEnv("LOCALAPPDATA"));
		if (!local.empty())
		{
			folders.push_back(local + L"\\MeshMorpher");
			// The engine switches to the LocalLow known folder when a process runs at low integrity.
			folders.push_back(local + L"Low\\MeshMorpher");
		}
		return folders;
	}

	bool QueryProcess(unsigned long pid, std::wstring& exe, long long& created)
	{
		exe.clear();
		created = 0;
		if (pid == 0)
		{
			return false;
		}
		HANDLE process = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, static_cast<DWORD>(pid));
		if (!process)
		{
			return false;
		}
		bool bAlive = false;
		DWORD exitCode = 0;
		if (GetExitCodeProcess(process, &exitCode) && exitCode == STILL_ACTIVE)
		{
			bAlive = true;
			std::wstring buffer(32768, L'\0');
			DWORD size = static_cast<DWORD>(buffer.size());
			if (QueryFullProcessImageNameW(process, 0, &buffer[0], &size))
			{
				buffer.resize(size);
				exe = buffer;
			}
			FILETIME createdTime, exitTime, kernelTime, userTime;
			if (GetProcessTimes(process, &createdTime, &exitTime, &kernelTime, &userTime))
			{
				created = (static_cast<long long>(createdTime.dwHighDateTime) << 32) | static_cast<long long>(createdTime.dwLowDateTime);
			}
		}
		CloseHandle(process);
		return bAlive;
	}

	bool IsLive(const Instance& instance)
	{
		std::wstring exe;
		long long created = 0;
		if (!QueryProcess(instance.Pid, exe, created))
		{
			return false;
		}
		if (!exe.empty() && !instance.Exe.empty() && NormalisePath(Narrow(exe)) != NormalisePath(instance.Exe))
		{
			return false;
		}
		if (created != 0 && instance.ProcessCreated != 0 && created != instance.ProcessCreated)
		{
			return false;
		}
		return true;
	}

	bool ParseInstance(const Json& data, const std::string& path, Instance& out)
	{
		if (!data.is_object())
		{
			return false;
		}
		Instance instance;
		instance.Url = StringOr(data, "url");
		if (instance.Url.empty())
		{
			return false;
		}
		instance.Path = path;
		instance.Token = StringOr(data, "token");
		instance.Id = StringOr(data, "instance_id");
		instance.Name = StringOr(data, "instance_name");
		instance.Host = StringOr(data, "host");
		instance.AppVersion = StringOr(data, "app_version");
		instance.EngineVersion = StringOr(data, "engine_version");
		instance.Exe = StringOr(data, "exe");
		instance.StartedUtc = StringOr(data, "started_utc");
		instance.Pid = static_cast<unsigned long>(IntegerOr(data, "pid"));
		instance.Slot = static_cast<int>(IntegerOr(data, "slot"));
		instance.Port = static_cast<int>(IntegerOr(data, "port"));
		instance.ProcessCreated = IntegerOr(data, "process_created");
		out = std::move(instance);
		return true;
	}

	std::vector<Instance> ListInstances(const std::string& dirOverride, bool bLiveOnly)
	{
		std::vector<Instance> found;
		std::set<std::string> seenIds;
		const std::vector<std::wstring> folders = SettingsFolders(dirOverride);

		for (const std::wstring& folder : folders)
		{
			for (const std::wstring& file : JsonFilesIn(folder + L"\\instances"))
			{
				Instance instance;
				if (!LoadInstance(file, instance))
				{
					continue;
				}
				if (!instance.Id.empty() && seenIds.count(instance.Id))
				{
					continue;
				}
				if (bLiveOnly && !IsLive(instance))
				{
					continue;
				}
				seenIds.insert(instance.Id);
				found.push_back(std::move(instance));
			}
		}

		if (found.empty())
		{
			for (const std::wstring& folder : folders)
			{
				Instance instance;
				const std::wstring file = folder + L"\\mcp-endpoint.json";
				if (FileExists(file) && LoadInstance(file, instance) && (!bLiveOnly || IsLive(instance)))
				{
					found.push_back(std::move(instance));
					break;
				}
			}
		}

		std::stable_sort(found.begin(), found.end(), PrimaryLess);
		return found;
	}

	int SelectInstance(const std::vector<Instance>& live, const std::string& selector, const std::string& previousName)
	{
		if (live.empty())
		{
			return -1;
		}

		const std::string text = Trim(selector);
		if (!text.empty())
		{
			const std::string lowered = LowerAscii(text);
			if (StartsWith(lowered, "pid:"))
			{
				const unsigned long wanted = std::strtoul(Trim(lowered.substr(4)).c_str(), nullptr, 10);
				for (size_t index = 0; wanted != 0 && index < live.size(); ++index)
				{
					if (live[index].Pid == wanted)
					{
						return static_cast<int>(index);
					}
				}
				return -1;
			}
			for (size_t index = 0; index < live.size(); ++index)
			{
				if (!live[index].Id.empty() && LowerAscii(live[index].Id) == lowered)
				{
					return static_cast<int>(index);
				}
			}
			for (size_t index = 0; index < live.size(); ++index)
			{
				if (!live[index].Name.empty() && LowerAscii(live[index].Name) == lowered)
				{
					return static_cast<int>(index);
				}
			}
			if (IsDigits(text))
			{
				const int wanted = std::atoi(text.c_str());
				for (size_t index = 0; index < live.size(); ++index)
				{
					if (live[index].Slot == wanted)
					{
						return static_cast<int>(index);
					}
				}
			}
			return -1;
		}

		if (!previousName.empty())
		{
			const std::string lowered = LowerAscii(previousName);
			for (size_t index = 0; index < live.size(); ++index)
			{
				if (LowerAscii(live[index].Name) == lowered)
				{
					return static_cast<int>(index);
				}
			}
		}

		size_t best = 0;
		for (size_t index = 1; index < live.size(); ++index)
		{
			if (PrimaryLess(live[index], live[best]))
			{
				best = index;
			}
		}
		return static_cast<int>(best);
	}

	Json InstanceToJson(const Instance& instance)
	{
		Json out = Json::object();
		out["name"] = instance.Name;
		out["id"] = instance.Id;
		out["slot"] = instance.Slot;
		out["pid"] = instance.Pid;
		out["host"] = instance.Host;
		out["version"] = instance.AppVersion;
		out["url"] = instance.Url;
		out["started_utc"] = instance.StartedUtc;
		return out;
	}

	std::string DescribeInstances(const std::vector<Instance>& instances)
	{
		if (instances.empty())
		{
			return "none";
		}
		std::string out;
		for (const Instance& instance : instances)
		{
			if (!out.empty())
			{
				out += ", ";
			}
			out += "'" + (instance.Name.empty() ? instance.Url : instance.Name) + "' (slot " + std::to_string(instance.Slot)
				+ ", pid " + std::to_string(instance.Pid) + ")";
		}
		return out;
	}
}
