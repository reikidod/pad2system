#pragma once

#include <windows.h>
#include <winhttp.h>
#include <bcrypt.h>
#include <urlmon.h>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>
#include <algorithm>
#include <cwctype>
#include <cctype>
#include <array>

namespace pad2update {
namespace fs = std::filesystem;

struct Result {
    bool ok = false;
    bool available = false;
    std::string version;
    std::wstring downloadUrl;
    std::string expectedSha256;
    std::string error;
};

inline std::string utf8(const std::wstring& value) {
    if (value.empty()) return {};
    int n = WideCharToMultiByte(CP_UTF8, 0, value.data(), (int)value.size(), nullptr, 0, nullptr, nullptr);
    std::string out((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, value.data(), (int)value.size(), out.data(), n, nullptr, nullptr);
    return out;
}

inline std::wstring widen(const std::string& value) {
    if (value.empty()) return {};
    int n = MultiByteToWideChar(CP_UTF8, 0, value.data(), (int)value.size(), nullptr, 0);
    std::wstring out((size_t)n, L'\0');
    MultiByteToWideChar(CP_UTF8, 0, value.data(), (int)value.size(), out.data(), n);
    return out;
}

inline bool httpGet(const wchar_t* host, const wchar_t* path, std::string& body, std::string& error) {
    HINTERNET session = WinHttpOpen(L"Pad2System-Updater/1.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
    if (!session) { error = "Не удалось инициализировать сетевое соединение"; return false; }
    WinHttpSetTimeouts(session, 7000, 7000, 10000, 15000);
    HINTERNET connection = WinHttpConnect(session, host, INTERNET_DEFAULT_HTTPS_PORT, 0);
    if (!connection) { WinHttpCloseHandle(session); error = "Не удалось подключиться к GitHub"; return false; }
    HINTERNET request = WinHttpOpenRequest(connection, L"GET", path, nullptr, WINHTTP_NO_REFERER,
                                           WINHTTP_DEFAULT_ACCEPT_TYPES, WINHTTP_FLAG_SECURE);
    if (!request) {
        WinHttpCloseHandle(connection); WinHttpCloseHandle(session);
        error = "Не удалось создать HTTP-запрос"; return false;
    }
    if (!WinHttpAddRequestHeaders(request, L"Accept: application/vnd.github+json\\r\\n", -1, WINHTTP_ADDREQ_FLAG_ADD)) {
        WinHttpCloseHandle(request); WinHttpCloseHandle(connection); WinHttpCloseHandle(session);
        error = "Не удалось настроить HTTP-запрос к GitHub";
        return false;
    }
    bool ok = WinHttpSendRequest(request, WINHTTP_NO_ADDITIONAL_HEADERS, 0, WINHTTP_NO_REQUEST_DATA, 0, 0, 0)
           && WinHttpReceiveResponse(request, nullptr);
    DWORD status = 0, statusSize = sizeof(status);
    if (ok) ok = WinHttpQueryHeaders(request, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                     WINHTTP_HEADER_NAME_BY_INDEX, &status, &statusSize, WINHTTP_NO_HEADER_INDEX)
              && status >= 200 && status < 300;
    bool responseTooLarge = false;
    if (ok) {
        constexpr size_t maxResponseBytes = 4u * 1024u * 1024u;
        for (;;) {
            DWORD available = 0;
            if (!WinHttpQueryDataAvailable(request, &available)) { ok = false; break; }
            if (!available) break;
            if (body.size() > maxResponseBytes || available > maxResponseBytes - body.size()) {
                responseTooLarge = true;
                ok = false;
                break;
            }
            std::vector<char> chunk(available);
            DWORD read = 0;
            if (!WinHttpReadData(request, chunk.data(), available, &read) || read == 0) {
                ok = false;
                break;
            }
            body.append(chunk.data(), read);
        }
    }
    WinHttpCloseHandle(request); WinHttpCloseHandle(connection); WinHttpCloseHandle(session);
    if (!ok) {
        if (responseTooLarge) error = "Ответ GitHub превышает допустимый размер";
        else error = status ? ("GitHub вернул HTTP " + std::to_string(status)) : "Не удалось получить полный ответ GitHub";
    }
    return ok;
}

inline std::string jsonStringAfter(const std::string& json, size_t from, const std::string& key) {
    const std::string marker = "\"" + key + "\"";
    size_t p = json.find(marker, from);
    if (p == std::string::npos) return {};
    p = json.find(':', p + marker.size());
    if (p == std::string::npos) return {};
    p = json.find('"', p + 1);
    if (p == std::string::npos) return {};
    size_t e = json.find('"', p + 1);
    if (e == std::string::npos) return {};
    return json.substr(p + 1, e - p - 1);
}

inline std::vector<int> versionParts(std::string v) {
    if (!v.empty() && (v[0] == 'v' || v[0] == 'V')) v.erase(v.begin());
    std::vector<int> out;
    size_t p = 0;
    while (p < v.size()) {
        size_t e = v.find('.', p);
        std::string part = v.substr(p, e == std::string::npos ? e : e - p);
        size_t end = part.find_first_not_of("0123456789");
        if (end != std::string::npos) part.resize(end);
        if (part.empty()) break;
        try { out.push_back(std::stoi(part)); } catch (...) { break; }
        if (e == std::string::npos) break;
        p = e + 1;
    }
    return out;
}

inline bool newer(const std::string& remote, const std::string& current) {
    auto a = versionParts(remote), b = versionParts(current);
    if (a.empty()) return false;
    for (size_t i = 0; i < std::max(a.size(), b.size()); ++i) {
        int x = i < a.size() ? a[i] : 0;
        int y = i < b.size() ? b[i] : 0;
        if (x != y) return x > y;
    }
    return false;
}

inline bool isSha256Hex(const std::string& value) {
    if (value.size() != 64) return false;
    for (unsigned char ch : value)
        if (!((ch >= '0' && ch <= '9') || (ch >= 'a' && ch <= 'f') || (ch >= 'A' && ch <= 'F')))
            return false;
    return true;
}

inline bool sha256File(const fs::path& path, std::string& hex) {
    BCRYPT_ALG_HANDLE algorithm = nullptr;
    BCRYPT_HASH_HANDLE hash = nullptr;
    std::vector<UCHAR> hashObject;
    std::array<char, 64 * 1024> buffer{};
    bool ok = false;

    try {
        DWORD objectLength = 0, hashLength = 0, returned = 0;
        if (!BCRYPT_SUCCESS(BCryptOpenAlgorithmProvider(&algorithm, BCRYPT_SHA256_ALGORITHM, nullptr, 0)))
            return false;
        if (!BCRYPT_SUCCESS(BCryptGetProperty(algorithm, BCRYPT_OBJECT_LENGTH,
                reinterpret_cast<PUCHAR>(&objectLength), sizeof(objectLength), &returned, 0)) ||
            !BCRYPT_SUCCESS(BCryptGetProperty(algorithm, BCRYPT_HASH_LENGTH,
                reinterpret_cast<PUCHAR>(&hashLength), sizeof(hashLength), &returned, 0)) ||
            hashLength != 32) {
            BCryptCloseAlgorithmProvider(algorithm, 0);
            return false;
        }

        hashObject.resize(objectLength);
        std::array<UCHAR, 32> digest{};
        if (!BCRYPT_SUCCESS(BCryptCreateHash(algorithm, &hash, hashObject.data(), objectLength, nullptr, 0, 0))) {
            BCryptCloseAlgorithmProvider(algorithm, 0);
            return false;
        }

        std::ifstream file(path, std::ios::binary);
        if (!file) {
            BCryptDestroyHash(hash);
            BCryptCloseAlgorithmProvider(algorithm, 0);
            return false;
        }

        while (file) {
            file.read(buffer.data(), static_cast<std::streamsize>(buffer.size()));
            const std::streamsize count = file.gcount();
            if (count > 0 && !BCRYPT_SUCCESS(BCryptHashData(hash,
                    reinterpret_cast<PUCHAR>(buffer.data()), static_cast<ULONG>(count), 0))) {
                file.setstate(std::ios::badbit);
                break;
            }
        }

        if (!file.bad() && BCRYPT_SUCCESS(BCryptFinishHash(hash, digest.data(),
                static_cast<ULONG>(digest.size()), 0))) {
            static constexpr char digits[] = "0123456789abcdef";
            hex.clear();
            hex.reserve(64);
            for (UCHAR byte : digest) {
                hex.push_back(digits[byte >> 4]);
                hex.push_back(digits[byte & 0x0F]);
            }
            ok = true;
        }
    } catch (...) {
        ok = false;
    }

    if (hash) BCryptDestroyHash(hash);
    if (algorithm) BCryptCloseAlgorithmProvider(algorithm, 0);
    return ok;
}

inline bool matchesSha256(const fs::path& path, const std::string& expected) {
    if (!isSha256Hex(expected)) return false;
    std::string normalized = expected;
    std::transform(normalized.begin(), normalized.end(), normalized.begin(),
        [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    std::string actual;
    return sha256File(path, actual) && actual == normalized;
}

inline Result check(const std::string& currentVersion) {
    Result r;
    std::string json;
    if (!httpGet(L"api.github.com", L"/repos/reikidod/pad2system/releases/latest", json, r.error)) return r;
    r.version = jsonStringAfter(json, 0, "tag_name");
    if (r.version.empty()) { r.error = "В ответе GitHub не найдена версия релиза"; return r; }

    const size_t assets = json.find("\"assets\"");
    const size_t name = json.find("\"Pad2System-win-x64.zip\"", assets);
    if (assets == std::string::npos || name == std::string::npos) {
        r.error = "В последнем релизе отсутствует Pad2System-win-x64.zip";
        return r;
    }
    const size_t url = json.find("\"browser_download_url\"", name);
    const size_t digestPos = json.find("\"digest\"", name);
    if (url == std::string::npos || digestPos == std::string::npos) {
        r.error = "В релизе отсутствует ссылка или SHA-256 архива обновления";
        return r;
    }
    std::string link = jsonStringAfter(json, url, "browser_download_url");
    const std::string digest = jsonStringAfter(json, digestPos, "digest");
    const std::string requiredPrefix = "https://github.com/reikidod/pad2system/releases/download/";
    if (link.rfind(requiredPrefix, 0) != 0) {
        r.error = "Ссылка на обновление не принадлежит официальному GitHub Releases";
        return r;
    }
    if (digest.rfind("sha256:", 0) != 0 || !isSha256Hex(digest.substr(7))) {
        r.error = "GitHub не предоставил корректную SHA-256 контрольную сумму";
        return r;
    }
    r.downloadUrl = widen(link);
    r.expectedSha256 = digest.substr(7);
    std::transform(r.expectedSha256.begin(), r.expectedSha256.end(), r.expectedSha256.begin(),
        [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    r.available = newer(r.version, currentVersion);
    r.ok = true;
    return r;
}

inline bool install(const std::wstring& downloadUrl, const std::string& expectedSha256, const fs::path& exePath, DWORD processId, std::string& error) {
    const fs::path temp = fs::temp_directory_path() / L"Pad2SystemUpdate";
    std::error_code ec;
    fs::create_directories(temp, ec);
    const fs::path archive = temp / L"Pad2System-win-x64.zip";
    const fs::path script = temp / L"apply-update.ps1";
    if (!isSha256Hex(expectedSha256)) {
        error = "Отсутствует корректная SHA-256 контрольная сумма обновления";
        return false;
    }
    if (URLDownloadToFileW(nullptr, downloadUrl.c_str(), archive.c_str(), 0, nullptr) != S_OK) {
        error = "Не удалось скачать архив обновления";
        return false;
    }
    if (!matchesSha256(archive, expectedSha256)) {
        DeleteFileW(archive.c_str());
        error = "SHA-256 архива обновления не совпадает. Установка отменена";
        return false;
    }

    auto psQuote = [](const std::wstring& value) {
        std::wstring escaped;
        for (wchar_t ch : value) { escaped += ch; if (ch == 39) escaped += static_cast<wchar_t>(39); }
        return escaped;
    };
    const std::string archivePath = utf8(psQuote(archive.wstring()));
    const std::string targetPath = utf8(psQuote(exePath.wstring()));
    std::ofstream ps(script, std::ios::binary | std::ios::trunc);
    if (!ps) { error = "Не удалось создать сценарий установки обновления"; return false; }
    ps.write("\xEF\xBB\xBF", 3);
    ps << "$ErrorActionPreference = 'Stop'\n"
       << "$archive = '" << archivePath << "'\n"
       << "$target = '" << targetPath << "'\n"
       << "$pidToWait = " << processId << "\n"
       << "$work = Join-Path $env:TEMP ('Pad2SystemStage-' + [guid]::NewGuid().ToString())\n"
       << "try {\n"
       << "  while (Get-Process -Id $pidToWait -ErrorAction SilentlyContinue) { Start-Sleep -Milliseconds 400 }\n"
       << "  Expand-Archive -LiteralPath $archive -DestinationPath $work -Force\n"
       << "  $newExe = Join-Path $work 'Pad2System.exe'\n"
       << "  if (!(Test-Path -LiteralPath $newExe)) { throw 'Pad2System.exe not found in release archive' }\n"
       << "  $backup = $target + '.previous'\n"
       << "  if (Test-Path -LiteralPath $target) { Copy-Item -LiteralPath $target -Destination $backup -Force }\n"
       << "  Copy-Item -LiteralPath $newExe -Destination $target -Force\n"
       << "  Start-Process -FilePath $target\n"
       << "} catch { if (Test-Path -LiteralPath $backup) { Copy-Item -LiteralPath $backup -Destination $target -Force }; exit 1 }\n"
       << "finally { Remove-Item -LiteralPath $work -Recurse -Force -ErrorAction SilentlyContinue; Remove-Item -LiteralPath $archive -Force -ErrorAction SilentlyContinue }\n";
    ps.close();

    std::wstring command = L"powershell.exe -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File \""
                         + script.wstring() + L"\"";
    STARTUPINFOW si{}; si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    std::vector<wchar_t> cmd(command.begin(), command.end()); cmd.push_back(L'\0');
    if (!CreateProcessW(nullptr, cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi)) {
        error = "Не удалось запустить процесс установки обновления";
        return false;
    }
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    return true;
}
} // namespace pad2update
