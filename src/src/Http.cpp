// Copyright 2017-2026 SC Pug Life Studio S.R.L. MIT licence.
#include "Http.h"

#include <mutex>

#include <windows.h>
#include <winhttp.h>

#include "Options.h"
#include "Util.h"

namespace mmb
{
	namespace
	{
		HINTERNET GlobalSession()
		{
			static std::once_flag once;
			static HINTERNET session = nullptr;
			std::call_once(once, []()
			{
				const std::wstring agent = Widen(std::string("MeshMorpherMCP/") + BridgeVersion());
				session = WinHttpOpen(agent.c_str(), WINHTTP_ACCESS_TYPE_NO_PROXY, WINHTTP_NO_PROXY_NAME,
				                      WINHTTP_NO_PROXY_BYPASS, 0);
			});
			return session;
		}

		struct FHandle
		{
			HINTERNET Value = nullptr;
			explicit FHandle(HINTERNET InValue = nullptr) : Value(InValue) {}
			FHandle(const FHandle&) = delete;
			FHandle& operator=(const FHandle&) = delete;
			~FHandle()
			{
				if (Value)
				{
					WinHttpCloseHandle(Value);
				}
			}
		};

		std::string QueryText(HINTERNET request, DWORD level, const wchar_t* customName)
		{
			std::wstring buffer(512, L'\0');
			DWORD size = static_cast<DWORD>(buffer.size() * sizeof(wchar_t));
			if (customName)
			{
				buffer.assign(customName);
				buffer.resize(512, L'\0');
				size = static_cast<DWORD>(buffer.size() * sizeof(wchar_t));
			}
			if (!WinHttpQueryHeaders(request, level, customName ? customName : WINHTTP_HEADER_NAME_BY_INDEX, &buffer[0], &size,
			                         WINHTTP_NO_HEADER_INDEX))
			{
				return std::string();
			}
			buffer.resize(size / sizeof(wchar_t));
			return Narrow(buffer);
		}
	}

	HttpResponse HttpExchange(const HttpRequest& request, const HttpHeadersCallback& onHeaders, const HttpChunkCallback& onChunk)
	{
		HttpResponse out;
		out.Failure = HttpResponse::EFailure::NotReached;

		HINTERNET session = GlobalSession();
		if (!session)
		{
			out.WinError = GetLastError();
			return out;
		}

		const std::wstring url = Widen(request.Url);
		wchar_t host[256] = {};
		wchar_t path[2048] = {};
		wchar_t extra[2048] = {};
		URL_COMPONENTS components = {};
		components.dwStructSize = sizeof(components);
		components.lpszHostName = host;
		components.dwHostNameLength = 256;
		components.lpszUrlPath = path;
		components.dwUrlPathLength = 2048;
		components.lpszExtraInfo = extra;
		components.dwExtraInfoLength = 2048;
		if (!WinHttpCrackUrl(url.c_str(), 0, 0, &components))
		{
			out.WinError = GetLastError();
			return out;
		}

		FHandle connection(WinHttpConnect(session, host, components.nPort, 0));
		if (!connection.Value)
		{
			out.WinError = GetLastError();
			return out;
		}
		const std::wstring objectName = std::wstring(path, components.dwUrlPathLength) + std::wstring(extra, components.dwExtraInfoLength);
		const DWORD flags = components.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0;
		const std::wstring verb = Widen(request.Verb);
		FHandle handle(WinHttpOpenRequest(connection.Value, verb.c_str(), objectName.c_str(), nullptr, WINHTTP_NO_REFERER,
		                                  WINHTTP_DEFAULT_ACCEPT_TYPES, flags));
		if (!handle.Value)
		{
			out.WinError = GetLastError();
			return out;
		}

		WinHttpSetTimeouts(handle.Value, 5000, static_cast<int>(request.ConnectTimeoutMs), 30000,
		                   static_cast<int>(request.ReceiveTimeoutMs));

		std::wstring headers;
		for (const auto& header : request.Headers)
		{
			headers += Widen(header.first) + L": " + Widen(header.second) + L"\r\n";
		}
		if (!headers.empty())
		{
			WinHttpAddRequestHeaders(handle.Value, headers.c_str(), static_cast<DWORD>(-1L),
			                         WINHTTP_ADDREQ_FLAG_ADD | WINHTTP_ADDREQ_FLAG_REPLACE);
		}

		const DWORD bodySize = static_cast<DWORD>(request.Body.size());
		const BOOL bSent = WinHttpSendRequest(handle.Value, WINHTTP_NO_ADDITIONAL_HEADERS, 0,
		                                      bodySize ? const_cast<char*>(request.Body.data()) : WINHTTP_NO_REQUEST_DATA,
		                                      bodySize, bodySize, 0);
		if (!bSent)
		{
			out.WinError = GetLastError();
			return out;
		}

		out.Failure = HttpResponse::EFailure::Lost;
		if (!WinHttpReceiveResponse(handle.Value, nullptr))
		{
			out.WinError = GetLastError();
			return out;
		}

		DWORD status = 0;
		DWORD statusSize = sizeof(status);
		WinHttpQueryHeaders(handle.Value, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, WINHTTP_HEADER_NAME_BY_INDEX,
		                    &status, &statusSize, WINHTTP_NO_HEADER_INDEX);
		out.Status = static_cast<int>(status);
		out.ContentType = QueryText(handle.Value, WINHTTP_QUERY_CONTENT_TYPE, nullptr);
		out.SessionId = QueryText(handle.Value, WINHTTP_QUERY_CUSTOM, L"Mcp-Session-Id");
		if (onHeaders)
		{
			onHeaders(out.Status, out.ContentType);
		}

		std::string chunk;
		for (;;)
		{
			DWORD available = 0;
			if (!WinHttpQueryDataAvailable(handle.Value, &available))
			{
				out.WinError = GetLastError();
				return out;
			}
			if (available == 0)
			{
				break;
			}
			chunk.resize(available);
			DWORD read = 0;
			if (!WinHttpReadData(handle.Value, &chunk[0], available, &read))
			{
				out.WinError = GetLastError();
				return out;
			}
			if (read == 0)
			{
				break;
			}
			if (onChunk)
			{
				onChunk(chunk.data(), read);
			}
			else
			{
				out.Body.append(chunk.data(), read);
			}
		}

		out.Failure = HttpResponse::EFailure::None;
		return out;
	}
}
