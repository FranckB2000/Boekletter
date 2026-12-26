// Bijwerken vanaf GitHub. Bij elke uitgave staan daar twee bestanden:
//   versie.txt            regel 1: versienummer, regel 2: sha256 van de installer
//   Boekletter-Setup.exe
// Lukt het niet (geen internet, oude Windows), dan werkt het programma gewoon door.
#pragma once
#include <windows.h>
#include <wincrypt.h>
#include <winhttp.h>

#include <cstdio>
#include <string>

#ifndef UPDATE_BASIS  // alleen de test bouwt met een ander adres
#define UPDATE_BASIS L"https://github.com/FranckB2000/Boekletter/releases"
#endif

namespace update {

struct Nieuw { std::string versie, sha256; };

struct Greep {
  HINTERNET h;
  explicit Greep(HINTERNET x) : h(x) {}
  ~Greep() { if (h) WinHttpCloseHandle(h); }
  Greep(const Greep &) = delete;
  Greep &operator=(const Greep &) = delete;
  operator HINTERNET() const { return h; }
};

// Haalt een adres op en geeft het in stukken door. Certificaten worden door Windows gecontroleerd.
template <class F>
bool haal(const std::wstring &adres, size_t max, F stuk) {
  URL_COMPONENTS u{};
  wchar_t host[256], pad[2048];
  u.dwStructSize = sizeof u;
  u.lpszHostName = host; u.dwHostNameLength = 256;
  u.lpszUrlPath = pad; u.dwUrlPathLength = 2048;
  if (!WinHttpCrackUrl(adres.c_str(), 0, 0, &u)) return false;
  Greep s(WinHttpOpen(L"Boekletter", WINHTTP_ACCESS_TYPE_DEFAULT_PROXY, nullptr, nullptr, 0));
  if (!s) return false;
  DWORD tls = 0x00000800;  // TLS 1.2; Windows 7 zet dat niet vanzelf aan
  WinHttpSetOption(s, WINHTTP_OPTION_SECURE_PROTOCOLS, &tls, sizeof tls);
  WinHttpSetTimeouts(s, 8000, 8000, 15000, 30000);
  Greep c(WinHttpConnect(s, host, u.nPort, 0));
  if (!c) return false;
  Greep r(WinHttpOpenRequest(c, L"GET", pad, nullptr, nullptr, nullptr,
                             u.nScheme == INTERNET_SCHEME_HTTPS ? WINHTTP_FLAG_SECURE : 0));
  if (!r || !WinHttpSendRequest(r, nullptr, 0, nullptr, 0, 0, 0) || !WinHttpReceiveResponse(r, nullptr)) return false;
  DWORD code = 0, n = sizeof code;
  if (!WinHttpQueryHeaders(r, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &code, &n, nullptr) || code != 200) return false;
  DWORD totaal = 0;
  n = sizeof totaal;
  WinHttpQueryHeaders(r, WINHTTP_QUERY_CONTENT_LENGTH | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &totaal, &n, nullptr);
  char buf[16384];
  size_t al = 0;
  for (;;) {
    DWORD k = 0;
    if (!WinHttpReadData(r, buf, sizeof buf, &k)) return false;
    if (!k) break;
    al += k;
    if (al > max || !stuk(buf, k, al, (size_t)totaal)) return false;
  }
  return al > 0 && (!totaal || al == totaal);
}

inline bool ontleed(const std::string &v, int d[3]) {
  int n = 0;
  return sscanf(v.c_str(), "%d.%d.%d%n", &d[0], &d[1], &d[2], &n) == 3 && n == (int)v.size();
}
inline bool is_nieuwer(const std::string &a, const std::string &b) {
  int x[3], y[3];
  if (!ontleed(a, x) || !ontleed(b, y)) return false;
  for (int i = 0; i < 3; i++) if (x[i] != y[i]) return x[i] > y[i];
  return false;
}

inline bool zoek(const char *huidig, Nieuw &uit) {
  std::string t;
  if (!haal(UPDATE_BASIS L"/latest/download/versie.txt", 1000,
            [&](const char *p, DWORD n, size_t, size_t) { t.append(p, n); return true; })) return false;
  char v[32] = "", s[80] = "";
  if (sscanf(t.c_str(), "%31s %79s", v, s) != 2) return false;
  uit = {v, s};
  return uit.sha256.size() == 64 && uit.sha256.find_first_not_of("0123456789abcdef") == std::string::npos && is_nieuwer(v, huidig);
}

// Haalt de installer op naar een eigen tijdelijke map. Leeg als het mislukt of niet klopt.
template <class V>
std::wstring download(const Nieuw &w, V voortgang) {
  wchar_t tmp[MAX_PATH];
  if (!GetTempPathW(MAX_PATH, tmp)) return L"";
  std::wstring map = std::wstring(tmp) + L"Boekletter-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount());
  if (!CreateDirectoryW(map.c_str(), nullptr)) return L"";
  std::wstring doel = map + L"\\Boekletter-Setup.exe";
  HANDLE f = CreateFileW(doel.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, 0, nullptr);
  HCRYPTPROV p = 0;
  HCRYPTHASH h = 0;
  bool ok = f != INVALID_HANDLE_VALUE &&
            CryptAcquireContextW(&p, nullptr, MS_ENH_RSA_AES_PROV_W, PROV_RSA_AES, CRYPT_VERIFYCONTEXT) &&
            CryptCreateHash(p, CALG_SHA_256, 0, 0, &h);
  if (ok)
    ok = haal(UPDATE_BASIS L"/download/v" + std::wstring(w.versie.begin(), w.versie.end()) + L"/Boekletter-Setup.exe", 200u << 20,
              [&](const char *b, DWORD n, size_t al, size_t totaal) {
                DWORD k = 0;
                if (totaal) voortgang(int(al * 100.0 / totaal));
                return WriteFile(f, b, n, &k, nullptr) && k == n && CryptHashData(h, (const BYTE *)b, n, 0);
              });
  if (ok) {
    BYTE d[32];
    DWORD n = 32;
    char hex[65] = "";
    ok = CryptGetHashParam(h, HP_HASHVAL, d, &n, 0) && n == 32;
    for (int i = 0; ok && i < 32; i++) sprintf(hex + i * 2, "%02x", d[i]);
    ok = ok && w.sha256 == hex;
  }
  if (h) CryptDestroyHash(h);
  if (p) CryptReleaseContext(p, 0);
  if (f != INVALID_HANDLE_VALUE) CloseHandle(f);
  if (ok) return doel;
  DeleteFileW(doel.c_str());
  RemoveDirectoryW(map.c_str());
  return L"";
}

}  // namespace update
