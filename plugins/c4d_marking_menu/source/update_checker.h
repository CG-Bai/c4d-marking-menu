// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 白岛主很优秀 (baibai)
// This file is part of C4D Marking Menu, licensed under the GNU General Public License v3.0.

#ifndef MARKING_UPDATE_CHECKER_H
#define MARKING_UPDATE_CHECKER_H

#include <algorithm>
#include <atomic>
#include <cctype>
#include <cstdint>
#include <ctime>
#include <functional>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>

namespace marking
{

inline constexpr const char* kReleasesPageUrl = "https://github.com/CG-Bai/c4d-marking-menu/releases";
inline constexpr int64_t kAutoUpdateIntervalSeconds = 24 * 60 * 60; // 24 hours

struct SemVer
{
    int major = 0;
    int minor = 0;
    int patch = 0;
    bool valid = false;
};

inline SemVer ParseSemVer(std::string_view raw)
{
    SemVer v;
    size_t i = 0;
    while (i < raw.size() && (raw[i] == ' ' || raw[i] == '\t' || raw[i] == 'v' || raw[i] == 'V')) ++i;
    auto readInt = [&](int& out) -> bool
    {
        if (i >= raw.size() || !std::isdigit(static_cast<unsigned char>(raw[i]))) return false;
        int val = 0;
        while (i < raw.size() && std::isdigit(static_cast<unsigned char>(raw[i])))
        {
            val = val * 10 + (raw[i] - '0');
            if (val > 1000000) return false;
            ++i;
        }
        out = val;
        return true;
    };
    if (!readInt(v.major)) return {};
    if (i < raw.size() && raw[i] == '.')
    {
        ++i;
        if (!readInt(v.minor)) return {};
    }
    if (i < raw.size() && raw[i] == '.')
    {
        ++i;
        if (!readInt(v.patch)) return {};
    }
    v.valid = true;
    return v;
}

inline bool IsNewerVersion(std::string_view remoteRaw, std::string_view currentRaw)
{
    const SemVer r = ParseSemVer(remoteRaw);
    const SemVer c = ParseSemVer(currentRaw);
    if (!r.valid || !c.valid) return false;
    if (r.major != c.major) return r.major > c.major;
    if (r.minor != c.minor) return r.minor > c.minor;
    return r.patch > c.patch;
}

struct ReleaseInfo
{
    std::string version;        // Normalized without leading 'v', e.g. "0.23.0"
    std::string htmlUrl;        // Release page URL
    std::string setupAssetUrl;  // Optional direct -Setup.exe URL
    std::string notes;          // Cleaned release notes body
};

inline bool ExtractJsonStringAfter(std::string_view json, size_t startPos, std::string& out, size_t* outEndPos = nullptr)
{
    size_t i = startPos;
    while (i < json.size() && (json[i] == ' ' || json[i] == '\t' || json[i] == '\r' || json[i] == '\n')) ++i;
    if (i >= json.size() || json[i] != '"') return false;
    ++i;
    out.clear();
    while (i < json.size())
    {
        const char ch = json[i++];
        if (ch == '"')
        {
            if (outEndPos) *outEndPos = i;
            return true;
        }
        if (ch == '\\' && i < json.size())
        {
            const char esc = json[i++];
            switch (esc)
            {
                case '"':  out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/':  out.push_back('/'); break;
                case 'n':  out.push_back('\n'); break;
                case 'r':  break;
                case 't':  out.push_back(' '); break;
                case 'u':
                    if (i + 4 <= json.size())
                    {
                        unsigned int cp = 0;
                        bool ok = true;
                        for (int k = 0; k < 4; ++k)
                        {
                            const char h = json[i + k];
                            cp <<= 4;
                            if (h >= '0' && h <= '9') cp |= static_cast<unsigned int>(h - '0');
                            else if (h >= 'a' && h <= 'f') cp |= static_cast<unsigned int>(h - 'a' + 10);
                            else if (h >= 'A' && h <= 'F') cp |= static_cast<unsigned int>(h - 'A' + 10);
                            else ok = false;
                        }
                        if (ok)
                        {
                            if (cp < 0x80) out.push_back(static_cast<char>(cp));
                            else if (cp < 0x800)
                            {
                                out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
                                out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
                            }
                            else
                            {
                                out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
                                out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
                                out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
                            }
                        }
                        i += 4;
                    }
                    break;
                default:
                    out.push_back(esc);
                    break;
            }
        }
        else if (ch != '\r')
        {
            out.push_back(ch);
        }
    }
    return false;
}

inline bool FindJsonStringField(std::string_view json, std::string_view key, std::string& out, size_t searchFrom = 0, size_t* outNextPos = nullptr)
{
    const std::string quoted = "\"" + std::string(key) + "\"";
    size_t pos = searchFrom;
    while ((pos = json.find(quoted, pos)) != std::string_view::npos)
    {
        size_t p = pos + quoted.size();
        while (p < json.size() && (json[p] == ' ' || json[p] == '\t' || json[p] == '\r' || json[p] == '\n')) ++p;
        if (p < json.size() && json[p] == ':')
        {
            size_t endPos = p + 1;
            if (ExtractJsonStringAfter(json, p + 1, out, &endPos))
            {
                if (outNextPos) *outNextPos = endPos;
                return true;
            }
        }
        pos += quoted.size();
    }
    return false;
}

inline bool ParseGitHubReleaseJson(std::string_view json, ReleaseInfo& out)
{
    out = {};
    std::string tag;
    if (!FindJsonStringField(json, "tag_name", tag)) return false;
    const SemVer parsed = ParseSemVer(tag);
    if (!parsed.valid) return false;
    out.version = std::to_string(parsed.major) + "." + std::to_string(parsed.minor) + "." + std::to_string(parsed.patch);

    FindJsonStringField(json, "html_url", out.htmlUrl);
    if (out.htmlUrl.empty()) out.htmlUrl = kReleasesPageUrl;

    std::string body;
    if (FindJsonStringField(json, "body", body))
    {
        if (body.size() > 900)
        {
            size_t cut = 900;
            while (cut > 0 && (static_cast<unsigned char>(body[cut]) & 0xC0) == 0x80) --cut;
            body.resize(cut);
            body += "...";
        }
        out.notes = std::move(body);
    }

    // Look for a direct -Setup.exe asset URL if published.
    size_t scan = 0;
    std::string assetUrl;
    while (FindJsonStringField(json, "browser_download_url", assetUrl, scan, &scan))
    {
        if (assetUrl.find("Setup.exe") != std::string::npos || assetUrl.find("setup.exe") != std::string::npos)
        {
            out.setupAssetUrl = assetUrl;
            break;
        }
    }
    return true;
}

inline int64_t CurrentUnixEpochSeconds()
{
    return static_cast<int64_t>(std::time(nullptr));
}

} // namespace marking

#if defined(_WIN32) && defined(C4D_H__)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <winhttp.h>
#pragma comment(lib, "winhttp.lib")
#include "maxon/utilities/undef_win_macros.h"

namespace marking
{

enum class UpdateState
{
    Idle = 0,
    Checking,
    UpdateAvailable,
    UpToDate,
    Failed
};

struct UpdateSnapshot
{
    UpdateState state = UpdateState::Idle;
    bool manual = false;
    ReleaseInfo release;
};

class UpdateManager
{
    std::mutex _mutex;
    std::thread _worker;
    std::atomic<bool> _checking{false};
    std::atomic<bool> _cancel{false};
    std::atomic<HINTERNET> _activeSession{nullptr};
    UpdateSnapshot _snapshot;
    bool _hasPendingNotification = false;

    bool FetchLatestReleaseJson(std::string& outBody)
    {
        outBody.clear();
        HINTERNET session = WinHttpOpen(
            L"C4D-Marking-Menu-Updater/1.0",
            WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
            WINHTTP_NO_PROXY_NAME,
            WINHTTP_NO_PROXY_BYPASS,
            0);
        if (!session) return false;
        _activeSession.store(session);
        WinHttpSetTimeouts(session, 4000, 4000, 4000, 5000);

        HINTERNET connect = WinHttpConnect(session, L"api.github.com", INTERNET_DEFAULT_HTTPS_PORT, 0);
        HINTERNET request = nullptr;
        bool ok = false;
        if (connect && !_cancel.load())
        {
            request = WinHttpOpenRequest(
                connect,
                L"GET",
                L"/repos/CG-Bai/c4d-marking-menu/releases/latest",
                nullptr,
                WINHTTP_NO_REFERER,
                WINHTTP_DEFAULT_ACCEPT_TYPES,
                WINHTTP_FLAG_SECURE);
            if (request && !_cancel.load())
            {
                const wchar_t* headers = L"Accept: application/vnd.github+json\r\nX-GitHub-Api-Version: 2022-11-28\r\n";
                if (WinHttpSendRequest(request, headers, static_cast<DWORD>(-1), WINHTTP_NO_REQUEST_DATA, 0, 0, 0) &&
                    WinHttpReceiveResponse(request, nullptr))
                {
                    DWORD statusCode = 0;
                    DWORD statusSize = sizeof(statusCode);
                    if (WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                        WINHTTP_HEADER_NAME_BY_INDEX, &statusCode, &statusSize, WINHTTP_NO_HEADER_INDEX) &&
                        statusCode == 200)
                    {
                        constexpr size_t kMaxBytes = 256 * 1024;
                        DWORD avail = 0;
                        while (!_cancel.load() && WinHttpQueryDataAvailable(request, &avail) && avail > 0)
                        {
                            const DWORD chunk = std::min<DWORD>(avail, 16384);
                            if (outBody.size() + chunk > kMaxBytes) break;
                            const size_t prev = outBody.size();
                            outBody.resize(prev + chunk);
                            DWORD read = 0;
                            if (!WinHttpReadData(request, outBody.data() + prev, chunk, &read))
                            {
                                outBody.resize(prev);
                                break;
                            }
                            outBody.resize(prev + read);
                            if (read == 0) break;
                        }
                        ok = !outBody.empty() && !_cancel.load();
                    }
                }
            }
        }
        if (request) WinHttpCloseHandle(request);
        if (connect) WinHttpCloseHandle(connect);
        HINTERNET expected = session;
        if (_activeSession.compare_exchange_strong(expected, nullptr))
            WinHttpCloseHandle(session);
        return ok;
    }

public:
    ~UpdateManager() { Shutdown(); }

    void StartCheck(const std::string& currentVersion, bool manual, std::function<void()> onFinished)
    {
        if (_checking.exchange(true)) return;
        if (_worker.joinable()) _worker.join();
        _cancel.store(false);
        {
            std::lock_guard<std::mutex> lock(_mutex);
            _snapshot.state = UpdateState::Checking;
            _snapshot.manual = manual;
            _hasPendingNotification = false;
        }
        _worker = std::thread([this, currentVersion, manual, cb = std::move(onFinished)]()
        {
            std::string json;
            ReleaseInfo info;
            UpdateState nextState = UpdateState::Failed;
            if (FetchLatestReleaseJson(json) && ParseGitHubReleaseJson(json, info))
            {
                nextState = IsNewerVersion(info.version, currentVersion)
                    ? UpdateState::UpdateAvailable
                    : UpdateState::UpToDate;
            }
            {
                std::lock_guard<std::mutex> lock(_mutex);
                _snapshot.state = nextState;
                _snapshot.manual = manual;
                if (nextState == UpdateState::UpdateAvailable) _snapshot.release = std::move(info);
                else if (nextState == UpdateState::UpToDate) _snapshot.release = std::move(info);
                _hasPendingNotification = !_cancel.load();
            }
            _checking.store(false);
            if (!_cancel.load() && cb) cb();
        });
    }

    bool ConsumeNotification(UpdateSnapshot& out)
    {
        std::lock_guard<std::mutex> lock(_mutex);
        if (!_hasPendingNotification) return false;
        _hasPendingNotification = false;
        out = _snapshot;
        return true;
    }

    UpdateSnapshot Snapshot()
    {
        std::lock_guard<std::mutex> lock(_mutex);
        return _snapshot;
    }

    bool IsChecking() const { return _checking.load(); }

    void Shutdown()
    {
        _cancel.store(true);
        if (HINTERNET s = _activeSession.exchange(nullptr))
            WinHttpCloseHandle(s);
        if (_worker.joinable()) _worker.join();
        _checking.store(false);
    }
};

inline UpdateManager* g_updateManager = nullptr;
extern uint64_t g_updateUiRevision;
void OpenUpdateDialogFromAnywhere(bool forceOpen);
void TriggerUpdateCheck(bool manual);

} // namespace marking
#endif

#endif
