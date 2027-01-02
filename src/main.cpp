// Boekletter - oude boeken omzetten naar gewone tekst.
// Een venster, drie knoppen. 32-bit, Windows 7 en nieuwer, geen extra installaties.
#ifndef UNICODE
#define UNICODE
#define _UNICODE
#endif
#define NOMINMAX
#include <algorithm>
#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <commdlg.h>
#include <objidl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>
#include <shlwapi.h>
using std::min;
using std::max;
#include <gdiplus.h>

#include <algorithm>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <leptonica/allheaders.h>
#include <tesseract/baseapi.h>
#include <tesseract/ocrclass.h>
#include <tesseract/resultiterator.h>

#include "spelling.h"
#include "update.h"

#ifndef VERSIE
#error Bouw met bouw.sh, dat geeft het versienummer mee
#endif

using std::string;
using std::vector;
using std::wstring;

// ---------------------------------------------------------------- hulpjes

static const wchar_t *NAAM = L"Boekletter";
static const int DPI = 300, MAX_ZIJDE = 5000, PROEF = 5;
static const float TWIJFEL = 60;  // minder zeker dan dit: rood in het rtf-bestand

struct Fout { wstring tekst; bool overal = false; };  // overal: geldt voor elk boek, dus stoppen

static wstring breed(const string &s) {
  int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0);
  wstring w(n, 0);
  MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], n);
  return w;
}
static string smal(const wstring &w) {
  int n = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr);
  string s(n, 0);
  WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], n, nullptr, nullptr);
  return s;
}
static bool bestaat(const wstring &p) { return GetFileAttributesW(p.c_str()) != INVALID_FILE_ATTRIBUTES; }

static bool lees_bestand(const wstring &p, string &uit) {
  HANDLE h = CreateFileW(p.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
  if (h == INVALID_HANDLE_VALUE) return false;
  DWORD n = GetFileSize(h, nullptr), k = 0;
  uit.resize(n);
  bool ok = !n || (ReadFile(h, &uit[0], n, &k, nullptr) && k == n);
  CloseHandle(h);
  return ok;
}
// Eerst naar een tijdelijke naam: een half bestand kan zo nooit blijven staan.
static bool schrijf_bestand(const wstring &p, const string &s) {
  wstring t = p + L".tmp";
  HANDLE h = CreateFileW(t.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
  if (h == INVALID_HANDLE_VALUE) return false;
  DWORD k = 0;
  bool ok = WriteFile(h, s.data(), (DWORD)s.size(), &k, nullptr) && k == s.size();
  CloseHandle(h);
  if (ok) ok = MoveFileExW(t.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING);
  if (!ok) DeleteFileW(t.c_str());
  return ok;
}
static wstring programmamap() {
  wchar_t b[MAX_PATH * 2];
  GetModuleFileNameW(nullptr, b, MAX_PATH * 2);
  PathRemoveFileSpecW(b);
  return b;
}
static wstring speciale_map(int id) {
  wchar_t b[MAX_PATH] = L"";
  SHGetFolderPathW(nullptr, id | CSIDL_FLAG_CREATE, nullptr, 0, b);
  return b;
}
static bool is_pdf(const wstring &p) { return !lstrcmpiW(PathFindExtensionW(p.c_str()), L".pdf"); }
static bool is_invoer(const wstring &p) {
  for (auto e : {L".pdf", L".jpg", L".jpeg", L".png", L".tif", L".tiff", L".bmp"})
    if (!lstrcmpiW(PathFindExtensionW(p.c_str()), e)) return true;
  return false;
}

// ---------------------------------------------------------------- beelden

struct Beeld {
  int b = 0, h = 0;
  vector<uint8_t> px;
};

typedef void *FPDF;
struct Toegang {
  unsigned long lengte;
  int (*lees)(void *, unsigned long, unsigned char *, unsigned long);
  void *param;
};
#define PDF_FUNCTIES(X)                                                        \
  X(void, FPDF_InitLibrary, ())                                                \
  X(FPDF, FPDF_LoadCustomDocument, (Toegang *, const char *))                  \
  X(void, FPDF_CloseDocument, (FPDF))                                          \
  X(int, FPDF_GetPageCount, (FPDF))                                            \
  X(FPDF, FPDF_LoadPage, (FPDF, int))                                          \
  X(void, FPDF_ClosePage, (FPDF))                                              \
  X(float, FPDF_GetPageWidthF, (FPDF))                                         \
  X(float, FPDF_GetPageHeightF, (FPDF))                                        \
  X(FPDF, FPDFBitmap_CreateEx, (int, int, int, void *, int))                   \
  X(void, FPDFBitmap_FillRect, (FPDF, int, int, int, int, unsigned long))      \
  X(void, FPDF_RenderPageBitmap, (FPDF, FPDF, int, int, int, int, int, int))   \
  X(void, FPDFBitmap_Destroy, (FPDF))
#define X(r, n, a) static r(__stdcall *n) a;
PDF_FUNCTIES(X)
#undef X

static bool laad_pdfium() {
  HMODULE m = LoadLibraryW((programmamap() + L"\\pdfium.dll").c_str());
  if (!m) return false;
  bool ok = true;
#define X(r, n, a) ok = (n = (r(__stdcall *) a)(void *)GetProcAddress(m, #n)) && ok;
  PDF_FUNCTIES(X)
#undef X
  if (ok) FPDF_InitLibrary();
  return ok;
}

static int pdf_blok(void *h, unsigned long pos, unsigned char *buf, unsigned long n) {
  DWORD k = 0;
  LARGE_INTEGER p;
  p.QuadPart = pos;
  return SetFilePointerEx(h, p, nullptr, FILE_BEGIN) && ReadFile(h, buf, n, &k, nullptr) && k == n;
}
struct Pdf {
  HANDLE h;
  Toegang t{};
  FPDF doc = nullptr;
  explicit Pdf(const wstring &pad) {
    h = CreateFileW(pad.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h == INVALID_HANDLE_VALUE) return;
    t.lengte = GetFileSize(h, nullptr);
    t.lees = pdf_blok;
    t.param = h;
    doc = FPDF_LoadCustomDocument(&t, nullptr);
  }
  ~Pdf() {
    if (doc) FPDF_CloseDocument(doc);
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
  }
};

struct Pagina { wstring pad; int nr; };
static std::mutex lees_slot;  // pdfium mag maar door een draad tegelijk, en het spaart geheugen

static int tel_paginas(const wstring &pad) {
  if (is_pdf(pad)) {
    Pdf p(pad);
    return p.doc ? FPDF_GetPageCount(p.doc) : 0;
  }
  Gdiplus::Bitmap im(pad.c_str());
  if (im.GetLastStatus() != Gdiplus::Ok) return 0;
  GUID g = Gdiplus::FrameDimensionPage;
  return max(1u, im.GetFrameCount(&g));
}

// De stand (1-8) die een telefoon of camera in een jpg bewaart; 0 als die er niet is.
static int jpeg_stand(const wstring &pad) {
  HANDLE f = CreateFileW(pad.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
  if (f == INVALID_HANDLE_VALUE) return 0;
  vector<uint8_t> d(262144);
  DWORD n = 0;
  if (!ReadFile(f, d.data(), (DWORD)d.size(), &n, nullptr)) n = 0;
  CloseHandle(f);
  if (n < 4 || d[0] != 0xFF || d[1] != 0xD8) return 0;
  for (size_t p = 2; p + 4 <= n && d[p] == 0xFF && d[p + 1] != 0xDA;) {
    size_t len = d[p + 2] << 8 | d[p + 3], t = p + 10, eind = min(size_t(n), p + 2 + len);
    if (d[p + 1] == 0xE1 && t + 8 <= eind && !memcmp(&d[p + 4], "Exif", 4)) {
      bool klein = d[t] == 'I';
      auto g2 = [&](size_t o) { return o + 2 > eind ? 0u : klein ? d[o] | d[o + 1] << 8 : d[o] << 8 | d[o + 1]; };
      size_t dir = t + (klein ? g2(t + 4) | g2(t + 6) << 16 : g2(t + 4) << 16 | g2(t + 6));
      for (unsigned i = 0, k = g2(dir); i < k && dir + 14 + i * 12 <= eind; i++)
        if (g2(dir + 2 + i * 12) == 0x0112) {
          int o = g2(dir + 10 + i * 12);
          return o >= 1 && o <= 8 ? o : 0;
        }
      return 0;
    }
    p += 2 + len;
  }
  return 0;
}

static bool lees_pagina(const Pagina &p, Beeld &uit) {
  std::lock_guard<std::mutex> slot(lees_slot);
  if (is_pdf(p.pad)) {
    Pdf pdf(p.pad);
    FPDF blad = pdf.doc ? FPDF_LoadPage(pdf.doc, p.nr) : nullptr;
    if (!blad) return false;
    float b = FPDF_GetPageWidthF(blad), h = FPDF_GetPageHeightF(blad);
    float s = min(DPI / 72.f, MAX_ZIJDE / max(b, h));
    uit.b = max(1, int(b * s));
    uit.h = max(1, int(h * s));
    uit.px.assign(size_t(uit.b) * uit.h, 255);
    FPDF bm = FPDFBitmap_CreateEx(uit.b, uit.h, 1 /* grijs */, uit.px.data(), uit.b);
    if (bm) {
      FPDFBitmap_FillRect(bm, 0, 0, uit.b, uit.h, 0xFFFFFFFF);
      FPDF_RenderPageBitmap(bm, blad, 0, 0, uit.b, uit.h, 0, 0x01 | 0x08);
      FPDFBitmap_Destroy(bm);
    }
    FPDF_ClosePage(blad);
    return bm != nullptr;
  }
  using namespace Gdiplus;
  Bitmap im(p.pad.c_str());
  if (im.GetLastStatus() != Ok) return false;
  if (p.nr) {
    GUID g = FrameDimensionPage;
    if (im.SelectActiveFrame(&g, p.nr) != Ok) return false;
  }
  static const RotateFlipType T[9] = {RotateNoneFlipNone, RotateNoneFlipNone, RotateNoneFlipX,
      Rotate180FlipNone, RotateNoneFlipY, Rotate90FlipX, Rotate90FlipNone, Rotate270FlipX, Rotate270FlipNone};
  if (int o = jpeg_stand(p.pad)) im.RotateFlip(T[o]);  // gedraaide telefoonfoto
  const int lang = max(im.GetWidth(), im.GetHeight());
  double s = lang < 1700 ? 2.0 : min(1.0, double(MAX_ZIJDE) / lang);  // een kleine scan eerst vergroten
  uit.b = max(1, int(im.GetWidth() * s));
  uit.h = max(1, int(im.GetHeight() * s));
  Bitmap rgb(uit.b, uit.h, PixelFormat24bppRGB);
  if (rgb.GetLastStatus() != Ok) return false;
  {
    Graphics g(&rgb);
    g.Clear(Color(255, 255, 255));
    if (s != 1) g.SetInterpolationMode(s < 1 ? InterpolationModeHighQualityBilinear : InterpolationModeHighQualityBicubic);
    if (g.DrawImage(&im, Rect(0, 0, uit.b, uit.h), 0, 0, im.GetWidth(), im.GetHeight(), UnitPixel) != Ok) return false;
  }
  BitmapData d;
  Rect r(0, 0, uit.b, uit.h);
  if (rgb.LockBits(&r, ImageLockModeRead, PixelFormat24bppRGB, &d) != Ok) return false;
  uit.px.resize(size_t(uit.b) * uit.h);
  for (int y = 0; y < uit.h; y++) {
    auto *q = (uint8_t *)d.Scan0 + ptrdiff_t(y) * d.Stride;
    for (int x = 0; x < uit.b; x++, q += 3)
      uit.px[size_t(y) * uit.b + x] = uint8_t((q[0] * 29 + q[1] * 150 + q[2] * 77) >> 8);
  }
  rgb.UnlockBits(&d);
  return true;
}

// Donkere randen, vergeeld papier, schaduw bij de vouw: maak het papier overal even wit.
static void maak_wit(Beeld &im) {
  const int V = 64, bb = (im.b + V - 1) / V, hh = (im.h + V - 1) / V;
  if (bb < 3 || hh < 3) return;
  vector<int> g(size_t(bb) * hh);
  int laagst = 255;
  for (int y = 0; y < hh; y++)
    for (int x = 0; x < bb; x++) {
      int t[256] = {}, n = 0;
      for (int j = y * V; j < min(im.h, (y + 1) * V); j += 2)
        for (int i = x * V; i < min(im.b, (x + 1) * V); i += 2) t[im.px[size_t(j) * im.b + i]]++, n++;
      int k = 255, som = 0;
      while (k > 0 && (som += t[k]) < n * 15 / 100) k--;  // lichtste deel van het vak is papier
      g[size_t(y) * bb + x] = k;
    }
  // Een vak vol inkt neemt de tint van zijn buren over.
  vector<int> f(g.size());
  for (int y = 0; y < hh; y++)
    for (int x = 0; x < bb; x++) {
      int m = 0;
      for (int j = max(0, y - 1); j <= min(hh - 1, y + 1); j++) for (int i = max(0, x - 1); i <= min(bb - 1, x + 1); i++) m = max(m, g[size_t(j) * bb + i]);
      const int eigen = g[size_t(y) * bb + x];
      f[size_t(y) * bb + x] = max(60, eigen < m * 7 / 10 ? m : eigen);
      laagst = min(laagst, f[size_t(y) * bb + x]);
    }
  if (laagst >= 215) return;  // al licht genoeg
  for (int y = 0; y < im.h; y++) {
    const double v = min(hh - 1.0, max(0.0, (y + .5) / V - .5));
    const int y0 = int(v), y1 = min(hh - 1, y0 + 1);
    const double fy = v - y0;
    for (int x = 0; x < im.b; x++) {
      const double u = min(bb - 1.0, max(0.0, (x + .5) / V - .5));
      const int x0 = int(u), x1 = min(bb - 1, x0 + 1);
      const double fx = u - x0;
      const double w = (f[size_t(y0) * bb + x0] * (1 - fx) + f[size_t(y0) * bb + x1] * fx) * (1 - fy) +
                       (f[size_t(y1) * bb + x0] * (1 - fx) + f[size_t(y1) * bb + x1] * fx) * fy;
      uint8_t &p = im.px[size_t(y) * im.b + x];
      p = uint8_t(min(255.0, p * 250.0 / w));
    }
  }
}

// Een scheef ingelegde bladzijde rechtzetten.
static void zet_recht(Beeld &im) {
  PIX *p = pixCreate(im.b, im.h, 1);
  if (!p) return;
  l_uint32 *d = pixGetData(p);
  const int wpl = pixGetWpl(p);
  for (int y = 0; y < im.h; y++)
    for (int x = 0; x < im.b; x++)
      if (im.px[size_t(y) * im.b + x] < 128) SET_DATA_BIT(d + ptrdiff_t(y) * wpl, x);
  l_float32 hoek = 0, zeker = 0;
  const bool fout = pixFindSkew(p, &hoek, &zeker) != 0;
  pixDestroy(&p);
  if (fout || zeker < 3 || fabs(hoek) < .5 || fabs(hoek) > 7) return;
  const double a = hoek * 3.14159265358979 / 180, c = cos(a), q = sin(a), mx = im.b / 2.0, my = im.h / 2.0;
  Beeld uit;
  uit.b = im.b;
  uit.h = im.h;
  uit.px.assign(im.px.size(), 255);
  for (int y = 0; y < im.h; y++)
    for (int x = 0; x < im.b; x++) {
      const double u = (x - mx) * c + (y - my) * q + mx, v = -(x - mx) * q + (y - my) * c + my;
      if (u < 0 || v < 0 || u >= im.b - 1 || v >= im.h - 1) continue;
      const int i = int(u), j = int(v);
      const double fx = u - i, fy = v - j;
      const uint8_t *k = &im.px[size_t(j) * im.b + i], *l = k + im.b;
      uit.px[size_t(y) * im.b + x] = uint8_t((k[0] * (1 - fx) + k[1] * fx) * (1 - fy) + (l[0] * (1 - fx) + l[1] * fx) * fy + .5);
    }
  im = std::move(uit);
}

static Beeld gedraaid(const Beeld &im, int kwart) {  // kwartslagen met de klok mee
  Beeld u;
  u.b = kwart & 1 ? im.h : im.b;
  u.h = kwart & 1 ? im.b : im.h;
  u.px.resize(im.px.size());
  for (int y = 0; y < u.h; y++)
    for (int x = 0; x < u.b; x++) {
      const int i = kwart == 1 ? y : kwart == 2 ? im.b - 1 - x : im.b - 1 - y;
      const int j = kwart == 1 ? im.h - 1 - x : kwart == 2 ? im.h - 1 - y : x;
      u.px[size_t(y) * u.b + x] = im.px[size_t(j) * im.b + i];
    }
  return u;
}

// Een versierde beginletter is een plaatje en stoort het lezen van de regels ernaast.
// Zoek hem op en veeg hem uit; later wordt de letter uit het woord zelf afgeleid.
static vector<RECT> veeg_beginletters(Beeld &im) {
  vector<RECT> uit;
  PIX *p = pixCreate(im.b, im.h, 1);
  if (!p) return uit;
  l_uint32 *d = pixGetData(p);
  const int wpl = pixGetWpl(p);
  for (int y = 0; y < im.h; y++)
    for (int x = 0; x < im.b; x++)
      if (im.px[size_t(y) * im.b + x] < 120) SET_DATA_BIT(d + ptrdiff_t(y) * wpl, x);
  BOXA *v = pixConnCompBB(p, 8);
  vector<RECT> alle;
  for (int i = 0; v && i < boxaGetCount(v); i++) {
    l_int32 x, y, w, h;
    boxaGetBoxGeometry(v, i, &x, &y, &w, &h);
    if (h >= 40 && w >= 12) alle.push_back({x, y, x + w, y + h});
  }
  boxaDestroy(&v);
  pixDestroy(&p);
  for (auto &k : alle) {
    const int b = k.right - k.left, h = k.bottom - k.top;
    if (h < 115 || b < 60 || h > 700 || b > 700) continue;  // letters zijn kleiner, platen groter
    RECT q = k;
    for (int keer = 0; keer < 3; keer++)
      for (auto &o : alle) {  // losse delen van dezelfde versiering
        int ox = min(q.right, o.right) - max(q.left, o.left), oy = min(q.bottom, o.bottom) - max(q.top, o.top);
        if (ox > -6 && oy > (o.bottom - o.top) / 2 && o.bottom - o.top > 60 && o.right - o.left < 700 && o.bottom - o.top < 700 &&
            (o.bottom - o.top > 90 || ox > 0))
          q = {min(q.left, o.left), min(q.top, o.top), max(q.right, o.right), max(q.bottom, o.bottom)};
      }
    bool dubbel = false;
    for (auto &u : uit) dubbel |= q.left < u.right && u.left < q.right && q.top < u.bottom && u.top < q.bottom;
    const int qb = q.right - q.left, qh = q.bottom - q.top;
    if (!dubbel && qb < qh * 2 && qh < qb * 2.5) uit.push_back(q);
  }
  for (auto &q : uit)
    for (int y = max(0, (int)q.top - 8); y < min(im.h, (int)q.bottom + 3); y++)
      for (int x = max(0, (int)q.left - 14); x < min(im.b, (int)q.right + 8); x++) im.px[size_t(y) * im.b + x] = 255;
  return uit;
}

// De staart van een y raakt soms een h of l op de regel eronder. Dan lijken twee letters
// er een, en gaan beide regels fout. Knip zo'n hoog stuk door op de dunste plek.
static void knip_regels_los(Beeld &im) {
  PIX *p = pixCreate(im.b, im.h, 1);
  if (!p) return;
  l_uint32 *d = pixGetData(p);
  const int wpl = pixGetWpl(p);
  for (int y = 0; y < im.h; y++)
    for (int x = 0; x < im.b; x++)
      if (im.px[size_t(y) * im.b + x] < 128) SET_DATA_BIT(d + ptrdiff_t(y) * wpl, x);
  PIXA *delen = nullptr;
  BOXA *v = pixConnComp(p, &delen, 8);
  vector<int> hoogtes;
  const int n = v ? boxaGetCount(v) : 0;
  auto maat = [&](int i) { l_int32 x, y, w, h; boxaGetBoxGeometry(v, i, &x, &y, &w, &h); return RECT{x, y, w, h}; };  // right/bottom = breedte/hoogte
  for (int i = 0; i < n; i++) {
    RECT k = maat(i);
    if (k.bottom >= 12 && k.bottom < 200 && k.right >= 4) hoogtes.push_back(k.bottom);
  }
  if (hoogtes.size() > 100) {
    std::sort(hoogtes.begin(), hoogtes.end());
    const int H = hoogtes[hoogtes.size() * 9 / 10];  // hoogte van een letter met stok
    for (int i = 0; i < n; i++) {
      RECT k = maat(i);
      const int b = k.right, h = k.bottom;
      if (h < H * 1.5 || h > H * 2.8 || b > H * 4 || b < 6) continue;
      PIX *q = pixaGetPix(delen, i, L_CLONE);
      l_uint32 *e = pixGetData(q);
      const int w = pixGetWpl(q);
      int beste = -1, minst = max(3, H / 5) + 1;
      for (int y = h * 3 / 10; y < h * 7 / 10; y++) {
        int t = 0;
        for (int x = 0; x < b; x++) t += GET_DATA_BIT(e + ptrdiff_t(y) * w, x);
        if (t < minst) minst = t, beste = y;
      }
      if (beste > 0)
        for (int y = beste; y < min(h, beste + 2); y++)
          for (int x = 0; x < b; x++)
            if (GET_DATA_BIT(e + ptrdiff_t(y) * w, x)) im.px[size_t(k.top + y) * im.b + k.left + x] = 255;
      pixDestroy(&q);
    }
  }
  boxaDestroy(&v);
  pixaDestroy(&delen);
  pixDestroy(&p);
}

// Een gedrukte streep tussen twee kolommen: lees dan eerst links en daarna rechts.
// Boven, onder en tussen de strepen loopt de tekst (vaak een titel) over de hele breedte.
static vector<RECT> gebieden(const Beeld &im, int x0, int x1) {
  const int W = x1 - x0;
  vector<RECT> strepen, uit;
  PIX *p = W > 600 ? pixCreate(W, im.h, 1) : nullptr;
  if (p) {
    l_uint32 *d = pixGetData(p);
    const int wpl = pixGetWpl(p);
    for (int y = 0; y < im.h; y++)
      for (int x = 0; x < W; x++)
        if (im.px[size_t(y) * im.b + x0 + x] < 120) SET_DATA_BIT(d + ptrdiff_t(y) * wpl, x);
    PIX *a = pixCloseSafeBrick(nullptr, p, 3, 7);
    PIX *b = a ? pixOpenBrick(nullptr, a, 1, max(80, im.h / 30)) : nullptr;  // hoger dan een letter
    BOXA *v = b ? pixConnCompBB(b, 8) : nullptr;
    for (int i = 0; v && i < boxaGetCount(v); i++) {
      l_int32 x, y, w, h;
      boxaGetBoxGeometry(v, i, &x, &y, &w, &h);
      if (w <= 14 && x > W * .35 && x < W * .65) strepen.push_back({x0 + x, y, x0 + x + w, y + h});
    }
    boxaDestroy(&v); pixDestroy(&p); pixDestroy(&a); pixDestroy(&b);
  }
  std::sort(strepen.begin(), strepen.end(), [](const RECT &a, const RECT &b) { return a.top < b.top; });
  vector<RECT> heel;
  for (auto &r : strepen) {  // onderbroken streep: aan elkaar zolang hij in lijn ligt
    if (!heel.empty() && r.top - heel.back().bottom < 110 && abs(r.left - heel.back().left) < 25) {
      auto &h = heel.back();
      h.bottom = max(h.bottom, r.bottom);
      h.left = min(h.left, r.left);
      h.right = max(h.right, r.right);
    } else heel.push_back(r);
  }
  // Knip tussen twee tekstregels, niet erdoor.
  auto witste = [&](int y, int van, int tot) {
    int beste = y; long minst = -1;
    for (int k = max(0, van); k < min(im.h, tot); k++) {
      long t = abs(k - y) / 4;
      for (int x = x0; x < x1; x += 2) t += im.px[size_t(k) * im.b + x] < 120;
      if (minst < 0 || t < minst) minst = t, beste = k;
    }
    return beste;
  };
  int y = 0;
  for (auto &r : heel) {
    if (r.bottom - r.top < 100) continue;
    int o = max(y, witste(r.top, r.top - 35, r.top + 12)), e = witste(r.bottom, r.bottom - 12, r.bottom + 35);
    if (o - y > 25) uit.push_back({x0, y, x1, o});
    uit.push_back({x0, o, r.left - 2, e});
    uit.push_back({r.right + 2, o, x1, e});
    y = e;
  }
  if (im.h - y > 25) uit.push_back({x0, y, x1, im.h});
  return uit;
}

// Een liggende scan is meestal een opengeslagen boek: knip op de leegste plek rond het
// midden. Loopt de tekst daar gewoon door, dan is het een brede bladzijde: niet knippen.
static int snede(const Beeld &im) {
  if (im.b < im.h * 1.15 || im.b < 100) return 0;
  const int K = 400;
  uint64_t som = 0, n = 0;
  for (int y = 0; y < im.h; y += 7)
    for (int x = 0; x < im.b; x += 7) som += im.px[size_t(y) * im.b + x], n++;
  int grens = int(som / n) - 40, beste = K / 2;
  long minst = -1;
  vector<long> inkt(K, 0);
  for (int k = 0; k < K; k++)
    for (int x = int(int64_t(k) * im.b / K), e = int(int64_t(k + 1) * im.b / K); x < e; x += 2)
      for (int y = 0; y < im.h; y += 3) inkt[k] += im.px[size_t(y) * im.b + x] < grens;
  for (int k = K * 42 / 100; k <= K * 58 / 100; k++) {
    long t = abs(k - K / 2);
    for (int i = -3; i <= 3; i++) t += inkt[k + i] * 10;
    if (minst < 0 || t < minst) minst = t, beste = k;
  }
  long hier = 0, overal = 0;
  for (int i = -3; i <= 3; i++) hier += inkt[beste + i];
  for (long i : inkt) overal += i;
  if (hier / 7.0 > 0.25 * overal / K) return 0;
  return int(int64_t(beste) * im.b / K);
}

// ---------------------------------------------------------------- tekst

struct Woord {
  wstring t;
  float z;        // zekerheid 0-100
  int breuk = 0;  // in het boek na zoveel letters afgebroken
  int vak = 0;    // vak waar de rest van het afgebroken woord staat
  string bron;    // het woord zoals in het boek, kleine letters (alleen in de tekst van nu)
  bool los = false;  // het streepje was een vlek: twee woorden, gewoon een nieuwe regel
};
// Vak: 3 per strook van de bladzijde; +0 hele breedte, +1 linkerkolom, +2 rechterkolom.
struct Regel : vector<Woord> {
  int vak = 0;
  bool midden = false;
};
typedef vector<Regel> Alinea;
struct Blad : vector<Alinea> {
  bool rechts = false;  // rechterbladzijde van een opengeslagen boek
};

static Blad herken_deel(tesseract::TessBaseAPI &api, const Beeld &im, const RECT &g, const std::atomic<bool> &stop,
                         const vector<RECT> &begin = {}, int as = 0) {
  using namespace tesseract;
  Blad uit;
  Alinea regels;
  vector<RECT> plek;
  api.SetImage(im.px.data() + size_t(g.top) * im.b + g.left, g.right - g.left, g.bottom - g.top, 1, im.b);
  api.SetSourceResolution(DPI);
  ETEXT_DESC mon;
  mon.cancel = [](void *p, int) { return ((const std::atomic<bool> *)p)->load(); };
  mon.cancel_this = (void *)&stop;
  if (api.Recognize(&mon) != 0) { api.Clear(); return uit; }
  std::unique_ptr<ResultIterator> it(api.GetIterator());
  if (it) do {
    if (it->Empty(RIL_WORD)) continue;
    std::unique_ptr<char[]> t(it->GetUTF8Text(RIL_WORD));
    if (!t || !*t.get()) continue;
    if (regels.empty() || it->IsAtBeginningOf(RIL_TEXTLINE)) {
      regels.emplace_back();
      int l = 0, o = 0, r = 0, b = 0;
      it->BoundingBox(RIL_TEXTLINE, &l, &o, &r, &b);
      plek.push_back({l, o, r, b});
    }
    wstring w = breed(t.get());
    if (w.find_first_not_of(L"|\u00bb\u00ab_~^\\*\u2022\u00b0\u00a9\u00ae\"\u201c\u201d\u201e<> ") == wstring::npos) continue;  // vlekjes
    regels.back().push_back({w, it->Confidence(RIL_WORD)});
  } while (it->Next(RIL_WORD));
  api.Clear();
  for (auto &q : begin)  // teken \u25a1: hier hoort een versierde beginletter
    for (size_t i = 0; i < plek.size(); i++) {
      int m = g.top + (plek[i].top + plek[i].bottom) / 2, x = g.left + plek[i].left;
      if (regels[i].empty() || m < q.top || m > q.bottom || x < q.right - 20 || q.right < g.left || q.left > g.right) continue;
      regels[i][0].t = L"\u25a1" + regels[i][0].t;
      break;
    }
  // Alinea's bepalen uit de plaats van de regels: witregel, korte vorige regel of inspringen.
  vector<int> links, rechts, afstand;
  for (size_t i = 0; i < plek.size(); i++) {
    links.push_back(plek[i].left);
    rechts.push_back(plek[i].right);
    if (i && plek[i].top > plek[i - 1].top) afstand.push_back(plek[i].top - plek[i - 1].top);
  }
  auto deel = [](vector<int> &v, double f) {
    if (v.empty()) return 0;
    std::sort(v.begin(), v.end());
    return v[size_t((v.size() - 1) * f)];
  };
  const int L = deel(links, .3), R = deel(rechts, .8), stap = max(1, deel(afstand, .5)), W = max(1, R - L);
  // Titels staan in het midden: van de bladzijde, of van de tekst als er geen kolommen zijn.
  if (!as || (g.left < as - 50 && g.right > as + 50)) {
    const int m = as ? as : g.left + (L + R) / 2;
    for (size_t i = 0; i < plek.size(); i++)
      regels[i].midden = plek[i].right - plek[i].left < (as ? g.right - g.left : W) * .85 && abs(g.left + (plek[i].left + plek[i].right) / 2 - m) < (as ? 45 : W * .03) &&
                         (as || plek[i].left > L + W * .08);
    if (as && g.top > 0) {  // titel van meer regels tussen de kolommen: een regel die er iets naast staat hoort er ook bij
      auto kan = [&](size_t i) { return abs(g.left + (plek[i].left + plek[i].right) / 2 - m) < 130 && plek[i].right - plek[i].left < (g.right - g.left) * .85; };
      for (size_t i = regels.size(); i-- > 1;) if (regels[i].midden && kan(i - 1)) regels[i - 1].midden = true;
      for (size_t i = 1; i < regels.size(); i++) if (regels[i - 1].midden && kan(i)) regels[i].midden = true;
    }
  }
  int vorig = -1;
  for (int i = 0; i < (int)regels.size(); i++) {
    if (regels[i].empty()) continue;
    bool nieuw = vorig < 0 || regels[i][0].t[0] == L'\u25a1';
    if (!nieuw) {
      const RECT &a = plek[vorig], &b = plek[i];
      const wstring &e = uit.back().back().back().t;
      const bool loopt = e.size() > 1 && wcschr(L"-\u2e17=\u00ac", e.back()) && IsCharLowerW(regels[i][0].t[0]);
      nieuw = regels[i].midden != uit.back().back().midden || (!loopt && (b.top - a.top > stap * 1.6 || a.right < R - W * .15 ||
                         (regels[i][0].t[0] != L'\u25a1' && b.left > L + W * .03 && b.left > a.left + W * .03 && b.top > a.top)));
    }
    if (nieuw) uit.emplace_back();
    uit.back().push_back(std::move(regels[i]));
    vorig = i;
  }
  return uit;
}

static Blad herken(tesseract::TessBaseAPI &api, const Beeld &im, int x0, int x1, const std::atomic<bool> &stop, const vector<RECT> &begin) {
  Blad heel;
  auto delen = gebieden(im, x0, x1);
  int strook = -1, as = 0;
  for (auto &g : delen) if (!as && g.left == x0 && g.right - g.left < (x1 - x0) * .8) as = g.right;
  for (auto &g : delen) {
    if (stop) break;
    bool eerste = true;
    const bool kolom = g.right - g.left < (x1 - x0) * .8;
    const int soort = !kolom ? 0 : g.left == x0 ? 1 : 2;
    if (soort != 2) strook++;
    if (soort == 1) as = g.right;  // de streep is het midden van de bladzijde
    api.SetPageSegMode(kolom ? tesseract::PSM_SINGLE_COLUMN : tesseract::PSM_AUTO);
    Blad stuk = herken_deel(api, im, g, stop, begin, as);
    for (auto &a : stuk) for (auto &r : a) r.vak = strook * 3 + soort;
    for (auto &a : stuk) {
      // Loopt de zin door in de volgende kolom, dan is het dezelfde alinea.
      if (eerste && !heel.empty() && IsCharLowerW(a[0][0].t[0]) && !wcschr(L".:;!?", heel.back().back().back().t.back()))
        for (auto &r : a) heel.back().push_back(std::move(r));
      else heel.push_back(std::move(a));
      eerste = false;
    }
  }
  return heel;
}

static void vervang(wstring &s, const wchar_t *van, const wchar_t *naar) {
  for (size_t p = 0; (p = s.find(van, p)) != wstring::npos; p += lstrlenW(naar)) s.replace(p, lstrlenW(van), naar);
}

static void nabewerken(Blad &blad) {
  static const wchar_t *R[][2] = {{L"\u017f", L"s"}, {L"\ufb05", L"st"}, {L"\ufb06", L"st"}, {L"\ufb00", L"ff"}, {L"\ufb01", L"fi"},
      {L"\ufb02", L"fl"}, {L"\ufb03", L"ffi"}, {L"\ufb04", L"ffl"}, {L"\ua75b", L"r"}, {L"\u00ff", L"ij"}, {L"\u0178", L"IJ"}, {L"\u00df", L"ss"}, {L"\u2019", L"'"}, {L"\u2018", L"'"}};
  static const wstring KOPPEL = L"-\u2e17=\u00ac\u2010\u00ad";
  for (auto &a : blad) {
    for (auto &r : a) if (r.size() > 1 && r.back().t.size() == 1 && (KOPPEL + L"\u2013\u2014'`").find(r.back().t[0]) != wstring::npos) r.pop_back();  // vlekje
    for (auto &r : a) for (auto &w : r) for (auto &v : R) vervang(w.t, v[0], v[1]);
    for (size_t i = 0; i + 1 < a.size(); i++) {  // afgebroken woorden weer plakken
      if (a[i].empty() || a[i + 1].empty()) continue;
      Woord &e = a[i].back(), &b = a[i + 1].front();
      size_t n = e.t.find_last_not_of(KOPPEL);
      if (n == wstring::npos || n + 1 == e.t.size() || !IsCharAlphaW(e.t[n]) || !IsCharLowerW(b.t[0])) continue;
      e.breuk = int(n) + 1;
      e.vak = a[i + 1].vak;
      e.t = e.t.substr(0, n + 1) + b.t;
      e.z = min(e.z, b.z);
      a[i + 1].erase(a[i + 1].begin());
      while (!a[i + 1].empty() && wcschr(L"/,.;:", a[i + 1][0].t[0]) && a[i + 1][0].t.size() == 1) {
        a[i].push_back(a[i + 1][0]);  // het leesteken hoort bij het geplakte woord
        a[i + 1].erase(a[i + 1].begin());
      }
    }
    a.erase(std::remove_if(a.begin(), a.end(), [](const Regel &r) { return r.empty(); }), a.end());
  }
}

static wstring klein(wstring w) { if (!w.empty()) CharLowerBuffW(&w[0], (DWORD)w.size()); return w; }
static wstring als(const wstring &voorbeeld, wstring w) {  // hoofdletters overnemen
  if (w.empty() || !IsCharUpperW(voorbeeld[0])) return w;
  bool alles = voorbeeld.size() > 1 && klein(voorbeeld.substr(1)) != voorbeeld.substr(1) && IsCharUpperW(voorbeeld.back());
  CharUpperBuffW(&w[0], alles ? (DWORD)w.size() : 1);
  return w;
}
// Deelt "doet/Gods" op in letters en leestekens. Een teken als ! binnenin een woord is een leesfout.
static vector<wstring> stukken(const wstring &t) {
  vector<wstring> uit;
  bool vorig = false;
  for (size_t i = 0; i < t.size(); i++) {
    bool letter = IsCharAlphaW(t[i]);
    if (!letter && i && IsCharAlphaW(t[i - 1]) && wcschr(L"2!?", t[i])) letter = i + 1 < t.size() ? IsCharAlphaW(t[i + 1]) : t[i] != L'?';
    if (!letter && vorig && i + 1 < t.size() && IsCharAlphaW(t[i + 1]) && wcschr(L"-'", t[i])) letter = true;
    if (!letter && t[i] >= L'0' && t[i] <= L'9' && vorig && !IsCharAlphaW(t[i - 1])) letter = true;
    if (uit.empty() || letter != vorig) uit.emplace_back();
    uit.back() += t[i];
    vorig = letter;
  }
  return uit;
}
static vector<string> woorden_van(const Regel &r) {
  vector<string> v;
  for (auto &w : r) for (auto &s : stukken(w.t)) if (IsCharAlphaW(s[0])) v.push_back(smal(klein(s)));
  return v;
}

// Herstelt leesfouten in 'boek' en geeft dezelfde tekst in hedendaagse spelling terug.
static Blad hertaal(Blad &boek, Spelling &sp) {
  Blad nu;
  nu.rechts = boek.rechts;
  string g, n;
  for (auto &a : boek) for (auto &r : a) for (auto &w : r) {
    // Een gotische V lijkt op een U: "Uerlossinghe".
    for (size_t i = 0; i + 1 < w.t.size(); i++)
      if (w.t[i] == L'U' && (!i || !IsCharAlphaW(w.t[i - 1])) && wcschr(L"aeio", w.t[i + 1])) w.t[i] = L'V';
    if (w.t.size() > 2 && w.t.substr(w.t.size() - 2) == L"-/") w.t.erase(w.t.size() - 2, 1);
  }
  for (auto &a : boek) {
    vector<string> alles;
    for (auto &r : a) for (auto &w : woorden_van(r)) alles.push_back(w);
    const bool latijn = Spelling::is_latijn(alles);
    if (Woord &b = a[0][0]; b.t[0] == L'\u25a1') {  // versierde beginletter aanvullen
      wstring rest = klein(stukken(b.t.substr(1))[0]), staart = b.t.substr(1 + rest.size());
      char c = 0;
      if (!latijn) {
        // De hoofdletter erachter wordt vaak verkeerd gelezen, meestal is het een N.
        wstring alt = L"n" + rest.substr(1);
        c = sp.beginletter(smal(alt));
        if (c && sp.is_vast(c + smal(alt))) rest = alt;
        else c = sp.beginletter(smal(rest));
      }
      if (c) {
        b.t = wstring(1, wchar_t(c - 32)) + rest + staart;
      } else b.t = L"[?]" + b.t.substr(1);
      b.z = 0;
    }
    // Een niet gelezen koppelteken: "ees nighen" hoort "eenighen" te zijn.
    if (!latijn) for (size_t i = 0; i + 1 < a.size(); i++) {
      if (a[i].empty() || a[i + 1].empty()) continue;
      wstring e = a[i].back().t;
      Woord &b = a[i + 1].front();
      auto kop = stukken(b.t);
      if (kop.empty() || !IsCharLowerW(kop[0][0]) || stukken(e).size() != 1 || !IsCharAlphaW(e[0]) || e.size() < 2 ||
          sp.woord(smal(klein(e)), g, n) == 2) continue;
      for (wstring v : {e + kop[0], e.substr(0, e.size() - 1) + kop[0]})
        if (sp.woord(smal(klein(v)), g, n) == 2) {
          a[i].back().breuk = int(v.size() - kop[0].size());
          a[i].back().vak = a[i + 1].vak;
          a[i].back().t = v + b.t.substr(kop[0].size());
          a[i].back().z = min(a[i].back().z, 50.f);
          a[i + 1].erase(a[i + 1].begin());
          break;
        }
    }
    if (!latijn) for (size_t j = 0; j < a.size(); j++) for (size_t i = 0; i < a[j].size(); i++) {
      Woord &w = a[j][i];
      for (size_t k = 1; k + 1 < w.t.size(); k++)  // "af=grondt"
        if (w.t[k] == L'=' && IsCharAlphaW(w.t[k - 1]) && IsCharAlphaW(w.t[k + 1])) w.t[k] = L'-';
      // "doo?" midden in een zin: de ronde r van de gotische druk lijkt op een vraagteken.
      const Woord *v = i + 1 < a[j].size() ? &a[j][i + 1] : j + 1 < a.size() && !a[j + 1].empty() ? &a[j + 1][0] : nullptr;
      if (v && w.t.size() > 2 && wcschr(L"?!2", w.t.back()) && IsCharLowerW(v->t[0])) {
        auto l = stukken(w.t.substr(0, w.t.size() - 1));
        if (!l.empty() && IsCharAlphaW(l.back()[0]) && !sp.gewoon(smal(klein(l.back()))) && sp.gewoon(smal(klein(l.back())) + "r")) w.t.back() = L'r';
      }
      // Oude druk heeft geen accenten: "meest\u00e9r" is een vlekje boven de e.
      for (auto &q : stukken(w.t)) {
        if (!IsCharAlphaW(q[0]) || sp.woord(smal(klein(q)), g, n) == 2) continue;
        wstring kaal = q;
        static const wchar_t VAN[] = L"\u00e0\u00e1\u00e2\u00e3\u00e8\u00e9\u00ea\u00ec\u00ed\u00ee\u00f2\u00f3\u00f4\u00f9\u00fa\u00fb", NAAR[] = L"aaaaeeeiiiooouuu";
        for (auto &c : kaal) if (const wchar_t *p = wcschr(VAN, c)) c = NAAR[p - VAN];
        // Twee hoofdletters waar er een staat: "WMaer".
        if (kaal.size() > 3 && IsCharUpperW(kaal[0]) && IsCharUpperW(kaal[1]) && IsCharLowerW(kaal[2]))
          for (int weg : {1, 0}) {
            wstring k = kaal;
            k.erase(weg, 1);
            if (sp.gewoon(smal(klein(k)))) { kaal = k; break; }
          }
        if (kaal != q && sp.woord(smal(klein(kaal)), g, n)) {
          int d = int(q.size() - kaal.size());
          w.t.replace(w.t.find(q), q.size(), kaal);
          if (w.breuk) w.breuk = max(1, w.breuk - d);
        }
      }
    }
    // "te-" + "worden": bestaat het geplakte woord niet en de twee delen wel, dan was het streepje een vlek.
    if (!latijn) for (auto &r : a) for (auto &w : r) {
      if (!w.breuk || w.breuk >= (int)w.t.size()) continue;
      auto l = stukken(w.t.substr(0, w.breuk)), q = stukken(w.t.substr(w.breuk)), h = stukken(w.t);
      if (l.empty() || q.empty() || l.back().size() < 2 || q[0].size() < 2 || !IsCharAlphaW(l.back()[0]) || !IsCharAlphaW(q[0][0])) continue;
      size_t k = l.size() - 1;
      if (k >= h.size() || sp.woord(smal(klein(h[k])), g, n) == 2) continue;
      if (!sp.gewoon(smal(klein(l.back()))) || !sp.gewoon(smal(klein(q[0])))) continue;
      w.t.insert(w.breuk, L" ");
      w.los = true;
    }
    // "hoofde linghe": een woord dat in tweeen gelezen is.
    if (!latijn) for (auto &r : a) for (size_t i = 0; i + 1 < r.size(); i++) {
      auto l = stukken(r[i].t), q = stukken(r[i + 1].t);
      if (l.size() != 1 || q.empty() || !IsCharAlphaW(l[0][0]) || !IsCharLowerW(q[0][0]) || r[i].breuk || r[i + 1].breuk) continue;
      if (sp.woord(smal(klein(q[0])), g, n) && sp.woord(smal(klein(l[0])), g, n) == 2) continue;
      if (sp.woord(smal(klein(l[0] + q[0])), g, n) != 2) continue;
      r[i].t += r[i + 1].t;
      r[i].z = min(r[i].z, r[i + 1].z);
      r.erase(r.begin() + i + 1);
    }
    nu.emplace_back();
    const bool heden = Spelling::tegenwoordig(alles);
    bool ontkend = false;  // staat er eerder in de zin "niet" of "geen"?
    string vorig;          // het vorige woord zoals in het boek; leeg na een leesteken
    for (size_t ri = 0; ri < a.size(); ri++) {
      auto &r = a[ri];
      nu.back().emplace_back();
      Regel &doel = nu.back().back();
      doel.vak = r.vak;
      doel.midden = r.midden;
      if (latijn || Spelling::is_latijn(woorden_van(r))) { doel = r; vorig.clear(); continue; }
      for (size_t wi = 0; wi < r.size(); wi++) {
        Woord &w = r[wi];
        const Woord *erna = wi + 1 < r.size() ? &r[wi + 1] : ri + 1 < a.size() && !a[ri + 1].empty() ? &a[ri + 1][0] : nullptr;
        string volgend;
        if (erna) { auto q = stukken(erna->t); if (IsCharAlphaW(q[0][0])) volgend = smal(klein(q[0])); }
        const bool volgt_naam = erna && IsCharUpperW(erna->t[0]);
        float gok = 100;  // lager als de betekenis uit de zin geraden is
        wstring oud, nieuw;
        float z = w.z;
        bool bekend = true;
        int letters = 0;
        string plak;  // met het vorige woord samen een woord
        for (auto &s : stukken(w.t)) {
          if (!IsCharAlphaW(s[0])) {
            oud += s;
            vorig.clear();
            if (s.find_first_of(L".;:?!") != wstring::npos) ontkend = false;
            for (wchar_t c : s) {
              if (c == L'/' && !nieuw.empty() && nieuw.back() == L'-') nieuw.pop_back();
              nieuw += c == L'/' ? L',' : c;
            }
            continue;
          }
          if (!nieuw.empty() && wcschr(L",;:.", nieuw.back())) nieuw += L' ';
          wstring kaal = s, voor;
          if (s.size() > 3 && (s[0] == L'd' || s[0] == L'D') && s[1] == L'\'') {
            voor = s[0] == L'D' ? L"De " : L"de ";
            kaal = s.substr(2);
          }
          int k = kaal.size() < 2 ? 2 : sp.woord(smal(klein(kaal)), g, n);
          if (kaal.size() < 2) g = n = smal(klein(kaal));
          // Woorden die pas in de zin duidelijk worden.
          if (Spelling::in(g, " niet niets geen gheen geene gheene noyt nooit niemant niemandt niemand nergens ")) ontkend = true;
          if (g == "noch" && ontkend && !Spelling::in(volgend, " meer overich overigh eens steeds altijt heden nu toe langer een veel niet geen ")) n = "noch", gok = 50;
          if (g == "wert" && heden) n = "wordt", gok = 50;
          if (g == "werden" && heden) n = "worden", gok = 50;
          if (!nieuw.empty()) vorig.clear();
          if (string zz = voor.empty() && oud.empty() ? Spelling::zichzelf(vorig, g) : ""; !zz.empty()) plak = zz;
          else if (voor.empty() && oud.empty() && Spelling::in(vorig, " daer daar waer waar hier ") &&
                   (Spelling::in(g, " toe mede ") || (g == "door" && !volgt_naam && !volgend.empty() &&
                    !Spelling::in(volgend, " de het een den desen dese dit dat d't sijn haer hun onse alle "))))
            plak = "+" + (g == "mede" ? string("mee") : n);
          vorig = g;
          bool naam = IsCharUpperW(kaal[0]) && !k;  // onbekend met hoofdletter: vast een naam
          oud += (voor.empty() ? L"" : s.substr(0, 2)) + (naam ? kaal : als(kaal, breed(g)));
          nieuw += voor + (naam ? kaal : als(kaal, breed(n)));
          bekend &= k == 2;
          letters += (int)kaal.size();
          if (k == 1 || (!k && !naam && !sp.vaak(smal(klein(kaal))))) z = min(z, 50.f);
        }
        // Staat het woord gewoon in de woordenlijst, dan is het bijna altijd goed gelezen.
        if (bekend && z >= (letters > 3 ? 25 : 40)) z = max(z, 70.f);
        if (w.breuk) w.breuk = max(1, min(w.breuk + int(oud.size()) - int(w.t.size()), int(oud.size()) - 1));
        w.t = oud;
        w.z = z;
        if (!plak.empty()) {
          Regel *v = !doel.empty() ? &doel : nu.back().size() > 1 && !nu.back()[nu.back().size() - 2].empty() ? &nu.back()[nu.back().size() - 2] : nullptr;
          if (v) {
            Woord &q = v->back();
            size_t e = 0;
            while (e < nieuw.size() && IsCharAlphaW(nieuw[e])) e++;
            q.t = (plak[0] == '+' ? q.t + breed(plak.substr(1)) : als(q.t, breed(plak))) + nieuw.substr(e);
            q.z = min(q.z, z);
            continue;
          }
        }
        size_t lees = min(nieuw.find_first_not_of(L",;:."), nieuw.size());
        if (lees && lees < nieuw.size() && !doel.empty()) {  // "is /welcke" wordt "is, welke"
          doel.back().t += nieuw.substr(0, lees);
          nieuw = nieuw.substr(nieuw[lees] == L' ' ? lees + 1 : lees);
        }
        bool los = nieuw.find_first_not_of(L",;:.!?") == wstring::npos;  // "is /" wordt "is,"
        if (los && !doel.empty()) doel.back().t += nieuw;
        else {
          doel.push_back({nieuw, min(z, gok)});
          auto st = stukken(w.t);
          for (auto &q : st) if (IsCharAlphaW(q[0])) { doel.back().bron = smal(klein(q)); break; }
        }
      }
    }
  }
  return nu;
}

// Een regel zoals hij op papier komt; begin = start van een alinea.
struct Druk { int vak; bool midden, begin; vector<Woord> w; };

static vector<Druk> drukregels(const Blad &b, bool als_boek) {
  vector<Druk> uit;
  for (auto &a : b) {
    bool begin = true, open = false;
    for (auto &r : a) {
      if (!open && !r.empty()) uit.push_back({r.vak, r.midden, begin, {}}), begin = false;
      open = false;
      for (auto &w : r) {
        if (!als_boek || !w.breuk) { uit.back().w.push_back(w); continue; }
        Woord l = w, q = w;
        l.t = w.t.substr(0, w.breuk) + (w.los ? L"" : L"-");
        q.t = w.t.substr(w.breuk + w.los);
        uit.back().w.push_back(l);
        uit.push_back({w.vak, false, false, {q}});
        open = true;
      }
    }
  }
  return uit;
}

static string naar_txt(const vector<Blad> &boek, bool als_boek) {
  string s = "\xEF\xBB\xBF";
  for (size_t i = 0; i < boek.size(); i++) {
    s += (i ? "\r\n\r\n[bladzijde " : "[bladzijde ") + std::to_string(i + 1) + "]\r\n";
    int vak = -1;
    for (auto &d : drukregels(boek[i], als_boek)) {
      if (d.begin || d.vak != vak) s += "\r\n";
      vak = d.vak;
      for (size_t k = 0; k < d.w.size(); k++) s += (k ? " " : "") + smal(d.w[k].t);
      s += "\r\n";
    }
  }
  return s;
}
static string rtf(const wstring &w) {
  string s;
  for (wchar_t c : w)
    if (c == '\\' || c == '{' || c == '}') { s += '\\'; s += char(c); }
    else if (c < 128) s += char(c);
    else s += "\\u" + std::to_string(int(int16_t(c))) + "?";
  return s;
}
static string rtf_woorden(const vector<Woord> &v) {
  string s;
  for (size_t k = 0; k < v.size(); k++) {
    if (k) s += ' ';
    s += v[k].z < TWIJFEL ? "{\\cf1 " + rtf(v[k].t) + "}" : rtf(v[k].t);
  }
  return s;
}

// De regels van een vak. In "zoals in het boek" blijft elke regel een regel.
static string rtf_vak(const vector<Druk> &d, size_t van, size_t tot, bool als_boek, bool cel) {
  const string start = cel ? "\\pard\\intbl" : "\\pard";
  string s;
  for (size_t i = van; i < tot; i++) {
    bool nieuw = i == van || d[i].begin;
    if (nieuw) {
      if (i > van) s += "\\par\r\n";
      s += start + (d[i].midden ? "\\qc" : "\\ql") + "\\sa100 ";
    } else s += als_boek || d[i].midden ? "\\line " : " ";
    s += rtf_woorden(d[i].w);
  }
  return s.empty() ? start + " " : s;
}
static string rtf_rij(const string &l, const string &r, int breedte) {
  return "\\trowd\\trgaph140\\trleft0\\cellx" + std::to_string(breedte / 2) + "\\cellx" + std::to_string(breedte) + "\r\n" +
         l + "\\cell\r\n" + r + "\\cell\\row\r\n";
}
static string rtf_kop(size_t nr, bool cel) {
  return string(cel ? "\\pard\\intbl" : "\\pard") + "\\qc\\sa160{\\cf2 [bladzijde " + std::to_string(nr) + "]}\\par\r\n";
}
static bool heeft_kolommen(const vector<Druk> &d) {
  return std::any_of(d.begin(), d.end(), [](const Druk &x) { return x.vak % 3; });
}

// Kolommen en opengeslagen bladzijden komen naast elkaar, net als in het boek.
// kijk = voor het voorbeeldvenster: kolommen onder elkaar en zonder nummers, zodat het in een smal vak past.
static string naar_rtf(const vector<Blad> &boek, bool als_boek, bool kijk = false) {
  bool liggend = false;
  for (auto &b : boek) liggend |= b.rechts;
  const int breedte = liggend ? 14400 : 9640;
  string s = string("{\\rtf1\\ansi\\ansicpg1252\\deff0\\uc1{\\fonttbl{\\f0\\froman Times New Roman;}}"
             "{\\colortbl;\\red192\\green0\\blue0;\\red120\\green120\\blue120;}") +
             (liggend ? "\\paperw16838\\paperh11906\\landscape" : "\\paperw11906\\paperh16838") +
             "\\margl1133\\margr1133\\margt1000\\margb1000" + (liggend ? "\\lndscpsxn" : "") + (kijk ? "\\f0\\fs28\r\n" : "\\f0\\fs24\r\n");
  if (kijk) {
    for (auto &b : boek) {
      auto d = drukregels(b, als_boek);
      for (size_t k = 0, e; k < d.size(); k = e) {
        for (e = k; e < d.size() && d[e].vak == d[k].vak;) e++;
        s += rtf_vak(d, k, e, als_boek, false) + "\\par\r\n";
      }
    }
    return s + "}";
  }
  for (size_t i = 0; i < boek.size(); i++) {
    if (i) s += "\\pard\\page\r\n";
    auto d = drukregels(boek[i], als_boek);
    if (i + 1 < boek.size() && boek[i + 1].rechts) {
      auto e = drukregels(boek[i + 1], als_boek);
      if (!heeft_kolommen(d) && !heeft_kolommen(e)) {
        s += rtf_rij(rtf_kop(i + 1, true) + rtf_vak(d, 0, d.size(), als_boek, true),
                     rtf_kop(i + 2, true) + rtf_vak(e, 0, e.size(), als_boek, true), breedte);
        i++;
        continue;
      }
    }
    s += rtf_kop(i + 1, false);
    for (size_t k = 0; k < d.size();) {
      auto eind = [&](size_t van) { size_t e = van; while (e < d.size() && d[e].vak == d[van].vak) e++; return e; };
      size_t e = eind(k);
      if (d[k].vak % 3 == 0) {
        s += rtf_vak(d, k, e, als_boek, false) + "\\par\r\n";
        k = e;
        continue;
      }
      string l, r;
      if (d[k].vak % 3 == 1) {
        l = rtf_vak(d, k, e, als_boek, true);
        if (e < d.size() && d[e].vak == d[k].vak + 1) {
          size_t f = eind(e);
          r = rtf_vak(d, e, f, als_boek, true);
          e = f;
        }
      } else r = rtf_vak(d, k, e, als_boek, true);
      s += rtf_rij(l.empty() ? "\\pard\\intbl " : l, r.empty() ? "\\pard\\intbl " : r, breedte) + "\\pard\\sa60\\par\r\n";
      k = e;
    }
  }
  return s + "}";
}

#include "leesbaar.h"

// Tussenstand per scan: 'P' bladzijde, 'A' alinea, 'R' regel, anders "zekerheid<tab>woord".
static string pak_in(const vector<Blad> &v) {
  string s = "BL2\n";
  for (auto &b : v) {
    s += "P\n";
    for (auto &a : b) {
      s += "A\n";
      for (auto &r : a) {
        s += "R" + std::to_string(r.vak * 2 + r.midden) + "\n";
        for (auto &w : r) s += std::to_string(int(w.z)) + "\t" + smal(w.t) + "\n";
      }
    }
  }
  return s;
}
static bool pak_uit(const string &s, vector<Blad> &v) {
  if (s.compare(0, 4, "BL2\n")) return false;
  for (size_t p = 4, e; p < s.size() && (e = s.find('\n', p)) != string::npos; p = e + 1) {
    string l = s.substr(p, e - p);
    size_t t = l.find('\t');
    if (l.empty()) return false;
    if (l == "P") v.emplace_back();
    else if (v.empty()) return false;
    else if (l == "A") v.back().emplace_back();
    else if (v.back().empty()) return false;
    else if (l[0] == 'R' && t == string::npos) {
      int k = atoi(l.c_str() + 1);
      v.back().back().emplace_back();
      v.back().back().back().vak = k / 2;
      v.back().back().back().midden = k & 1;
    }
    else if (t == string::npos || v.back().back().empty()) return false;
    else v.back().back().back().push_back({breed(l.substr(t + 1)), (float)atoi(l.c_str())});
  }
  return !v.empty();
}

// ---------------------------------------------------------------- een heel boek

static float zekerheid(const vector<Blad> &v) {  // gemiddeld per letter
  double som = 0, n = 0;
  for (auto &b : v) for (auto &a : b) for (auto &r : a) for (auto &w : r) som += w.z * w.t.size(), n += w.t.size();
  return n ? float(som / n) : 0;
}

static double inkt(const Beeld &im) {
  size_t n = 0, t = 0;
  for (size_t i = 0; i < im.px.size(); i += 13) n += im.px[i] < 110, t++;
  return t ? double(n) / t : 0;
}

struct Kijkje { Beeld scan; string lees, nu, boek; };  // een scan met zijn tekst, voor het voorbeeldvenster
struct Uitslag { bool gestopt = false; int mislukt = 0; wstring lees, boek, nu, map; vector<Kijkje> kijkjes; size_t scans = 0, woorden = 0, rood = 0; };

// Kleiner beeld voor op het scherm; gemiddelde van de punten, zodat dunne letters blijven staan.
static void verklein(Beeld &im, int max_h) {
  const int f = (im.h + max_h - 1) / max_h;
  if (f < 2) return;
  Beeld k;
  k.b = im.b / f;
  k.h = im.h / f;
  k.px.resize(size_t(k.b) * k.h);
  for (int y = 0; y < k.h; y++)
    for (int x = 0; x < k.b; x++) {
      int som = 0;
      for (int j = 0; j < f; j++) for (int i = 0; i < f; i++) som += im.px[size_t(y * f + j) * im.b + x * f + i];
      k.px[size_t(y) * k.b + x] = uint8_t(som / (f * f));
    }
  im = std::move(k);
}

static wstring sleutel(const vector<wstring> &bestanden) {
  uint64_t h = 1469598103934665603ull;
  auto meng = [&](const void *p, size_t n) {
    for (size_t i = 0; i < n; i++) h = (h ^ ((const uint8_t *)p)[i]) * 1099511628211ull;
  };
  for (auto &f : bestanden) {
    WIN32_FILE_ATTRIBUTE_DATA d{};
    GetFileAttributesExW(f.c_str(), GetFileExInfoStandard, &d);
    meng(f.data(), f.size() * 2);
    meng(&d.ftLastWriteTime, sizeof d.ftLastWriteTime);
    meng(&d.nFileSizeLow, sizeof d.nFileSizeLow);
  }
  wchar_t b[20];
  wsprintfW(b, L"%08x%08x", (unsigned)(h >> 32), (unsigned)h);
  return b;
}

template <class V>
static Uitslag verwerk(const vector<wstring> &bestanden, bool proef, const wstring &uitmap,
                       const std::atomic<bool> &stop, V voortgang) {
  vector<Pagina> pag;
  for (auto &f : bestanden) {
    int n = tel_paginas(f);
    if (!n) throw Fout{wstring(L"Dit bestand kan niet geopend worden:\n\n") + PathFindFileNameW(f.c_str()) +
                       L"\n\nMisschien is het beschadigd of staat er een wachtwoord op."};
    for (int i = 0; i < n; i++) pag.push_back({f, i});
  }
  if (proef && pag.size() > PROEF) pag.resize(PROEF);

  string model;
  string ander;
  if (!lees_bestand(programmamap() + L"\\gotisch.traineddata", model) ||
      !lees_bestand(programmamap() + L"\\romein.traineddata", ander))
    throw Fout{L"Er ontbreekt een onderdeel. Installeer Boekletter opnieuw.", true};

  string woorden;
  Spelling sp;
  if (!lees_bestand(programmamap() + L"\\woorden.txt", woorden) || !sp.laad(std::move(woorden)))
    throw Fout{L"Er ontbreekt een onderdeel. Installeer Boekletter opnieuw.", true};

  SHCreateDirectoryExW(nullptr, uitmap.c_str(), nullptr);
  wstring werk = speciale_map(CSIDL_LOCAL_APPDATA) + L"\\Boekletter-werk\\5-" + sleutel(bestanden);
  SHCreateDirectoryExW(nullptr, werk.c_str(), nullptr);

  auto start_lezer = [](const string &m) {
    std::unique_ptr<tesseract::TessBaseAPI> api(new tesseract::TessBaseAPI);
    if (api->Init(m.data(), (int)m.size(), "boek", tesseract::OEM_LSTM_ONLY, nullptr, 0, nullptr, nullptr, false, nullptr))
      throw Fout{L"De letterlezer kan niet starten. Installeer Boekletter opnieuw."};
    api->SetVariable("debug_file", "nul");
    api->SetPageSegMode(tesseract::PSM_AUTO);
    return api;
  };
  // Gotisch of gewone letter? Lees een stukje van enkele bladzijden met beide en kies de zekerste.
  wchar_t soort = L'g';
  {
    double punt[2] = {0, 0};
    std::unique_ptr<tesseract::TessBaseAPI> l[2] = {start_lezer(model), start_lezer(ander)};
    for (size_t k = 1; k <= 3 && !stop; k++) {
      size_t i = pag.size() * k / 4;
      if (k > 1 && i == pag.size() * (k - 1) / 4) continue;
      Beeld im;
      try { if (!lees_pagina(pag[i], im)) continue; } catch (const std::bad_alloc &) { continue; }
      maak_wit(im);
      int m = snede(im);
      RECT g{m, im.h * 45 / 100, im.b, im.h * 75 / 100};
      for (int j = 0; j < 2; j++)
        for (auto &a : herken_deel(*l[j], im, g, stop)) for (auto &r : a) for (auto &w : r) punt[j] += w.z * w.t.size();
      }
    if (punt[1] > punt[0]) soort = L'r', model.swap(ander);
  }

  auto cache = [&](size_t i) { return werk + L"\\" + soort + std::to_wstring(i) + L".txt"; };
  vector<vector<Blad>> res(pag.size());
  std::atomic<size_t> volgende{0};
  std::atomic<int> klaar{0}, mislukt{0}, nieuw{0};
  std::atomic<bool> stuk{false};
  auto arbeid = [&] {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);
    std::unique_ptr<tesseract::TessBaseAPI> api, tweede;
    for (size_t i; !stop && !stuk && (i = volgende++) < pag.size();) {
      string s;
      if (!(lees_bestand(cache(i), s) && pak_uit(s, res[i]))) {
        res[i].clear();
        try {
          if (!api) api = start_lezer(model);
          Beeld im;
          if (!lees_pagina(pag[i], im)) throw Fout{L""};
          maak_wit(im);
          auto lees_zo = [&](const Beeld &bron) {
            Beeld im = bron;
            zet_recht(im);
            int m = snede(im);
            auto begin = veeg_beginletters(im);
            knip_regels_los(im);
            auto lees = [&](tesseract::TessBaseAPI &a) {
              vector<Blad> v;
              if (m) v.push_back(herken(a, im, 0, m, stop, begin));
              if (!stop) v.push_back(herken(a, im, m, im.b, stop, begin));
              return v;
            };
            auto r = lees(*api);
            // Een voorwoord of Latijns stuk staat vaak in een andere letter dan de rest van het boek.
            // Bij twijfel de bladzijde ook met het andere leesmodel lezen en het zekerste houden.
            const float z = zekerheid(r);
            if (!stop && z > 0 && z < 87) {
              if (!tweede) tweede = start_lezer(ander);
              auto v = lees(*tweede);
              if (!stop && zekerheid(v) > z) r = std::move(v);
            }
            return r;
          };
          res[i] = lees_zo(im);
          // Onleesbaar, maar wel vol inkt? Dan ligt de scan misschien op zijn kant of op zijn kop.
          const float z = zekerheid(res[i]);
          if (!stop && z < 70 && inkt(im) > .01) {
            int beste = 0;
            float top = z + 8;
            for (int k : {2, 1, 3}) {
              if (stop) break;
              Beeld d = gedraaid(im, k);
              api->SetPageSegMode(tesseract::PSM_SINGLE_BLOCK);  // AUTO leest ook tekst op zijn kant en zou elke stand goedkeuren
              RECT g{d.b / 5, d.h * 3 / 10, d.b * 4 / 5, d.h * 6 / 10};
              Blad b = herken_deel(*api, d, g, stop);
              const float q = zekerheid({b});
              if (q > top) top = q, beste = k;
            }
            if (beste && !stop) {
              auto v = lees_zo(gedraaid(im, beste));
              if (!stop && zekerheid(v) > z) res[i] = std::move(v);
            }
          }
          if (stop) return;
          schrijf_bestand(cache(i), pak_in(res[i]));
          nieuw++;
        } catch (...) {  // een slechte scan mag niet het hele boek tegenhouden
          mislukt++;
          Regel r;
          r.push_back({L"[deze scan kon niet gelezen worden]", 0});
          Blad b;
          b.push_back({r});
          res[i] = {b};
        }
      }
      voortgang(++klaar, (int)pag.size(), nieuw.load());
    }
  };
  // Oude pc's hebben weinig geheugen, dus hoogstens drie tegelijk.
  int n = max(1, min(3, (int)std::thread::hardware_concurrency() - 1));
  vector<std::thread> t;
  for (int i = 0; i < n; i++) t.emplace_back(arbeid);
  for (auto &x : t) x.join();
  if (stuk) throw Fout{L"De letterlezer kan niet starten. Installeer Boekletter opnieuw."};
  Uitslag u;
  if (stop) { u.gestopt = true; return u; }

  vector<Blad> boek, nu;
  for (auto &r : res) for (auto &b : r) {
    b.rechts = r.size() == 2 && &b == &r[1];
    nabewerken(b);
    for (auto &a : b) for (auto &q : a) for (auto &w : woorden_van(q)) sp.boekwoorden[w]++;
    boek.push_back(std::move(b));
  }
  for (auto &b : boek) nu.push_back(hertaal(b, sp));
  for (auto &b : nu) for (auto &a : b) for (auto &q : a) for (auto &w : q) u.woorden++, u.rood += w.z < TWIJFEL;
  u.scans = pag.size();
  const Leesbaar leesbaar(sp);
  if (proef) {
    size_t p = 0;
    for (size_t i = 0; i < pag.size(); i++) {
      vector<Blad> n(nu.begin() + p, nu.begin() + p + res[i].size()), o(boek.begin() + p, boek.begin() + p + res[i].size());
      p += res[i].size();
      Kijkje k;
      try { if (lees_pagina(pag[i], k.scan)) verklein(k.scan, 2600); } catch (...) { k.scan = Beeld(); }
      // Een bitmap van Windows wil regels van een veelvoud van 4 punten.
      if (int over = k.scan.b % 4) {
        Beeld q;
        q.b = k.scan.b - over;
        q.h = k.scan.h;
        q.px.resize(size_t(q.b) * q.h);
        for (int y = 0; y < q.h; y++) std::copy_n(&k.scan.px[size_t(y) * k.scan.b], q.b, &q.px[size_t(y) * q.b]);
        k.scan = std::move(q);
      }
      k.lees = leesbaar_rtf(leesbaar.boek(n), true);
      k.nu = naar_rtf(n, false, true);
      k.boek = naar_rtf(o, true, true);
      u.kijkjes.push_back(std::move(k));
    }
  }
  wchar_t kaal[MAX_PATH];
  lstrcpynW(kaal, PathFindFileNameW(bestanden[0].c_str()), MAX_PATH);
  PathRemoveExtensionW(kaal);
  // Elk boek een eigen map. Nooit een vorig resultaat overschrijven: daar kan al in verbeterd zijn.
  const wstring naam = wstring(kaal) + (proef ? L" - proef" : L""), basis = uitmap + L"\\" + naam;
  u.map = basis;
  for (int k = 2; bestaat(u.map); k++) u.map = basis + L" (" + std::to_wstring(k) + L")";
  SHCreateDirectoryExW(nullptr, u.map.c_str(), nullptr);
  const wstring doel = u.map + L"\\" + naam;
  u.lees = doel + L" - leesbaar.rtf";
  u.boek = doel + L" - zoals in het boek.rtf";
  u.nu = doel + L" - spelling van nu.rtf";
  u.mislukt = mislukt;
  const auto tekst = leesbaar.boek(nu);
  auto txt = [](wstring p) { return p.replace(p.size() - 3, 3, L"txt"); };
  if (!schrijf_bestand(u.lees, leesbaar_rtf(tekst)) || !schrijf_bestand(txt(u.lees), leesbaar_txt(tekst)) ||
      !schrijf_bestand(u.boek, naar_rtf(boek, true)) || !schrijf_bestand(txt(u.boek), naar_txt(boek, true)) ||
      !schrijf_bestand(u.nu, naar_rtf(nu, false)) || !schrijf_bestand(txt(u.nu), naar_txt(nu, false)))
    throw Fout{L"Het resultaat kan niet bewaard worden in:\n\n" + uitmap + L"\n\nIs de schijf vol, of is de USB-stick eruit? Kies anders een andere map en klik weer op knop 2; "
               L"het lezen hoeft dan niet opnieuw.", true};
  if (!proef) {
    for (size_t i = 0; i < pag.size(); i++) DeleteFileW(cache(i).c_str());
    RemoveDirectoryW(werk.c_str());
  }
  return u;
}

// ---------------------------------------------------------------- veel boeken achter elkaar

struct Oogst {
  Uitslag laatste;               // van het laatst gelukte boek
  int klaar = 0, al_klaar = 0, mislukt = 0;
  bool gestopt = false;
  wstring fouten;
};

static wstring werkmap() { return speciale_map(CSIDL_LOCAL_APPDATA) + L"\\Boekletter-werk"; }

// Een regel per boek, zodat de uitgever ziet welke boeken extra nakijken nodig hebben.
static void noteer(const wstring &uitmap, const wstring &regel) {
  HANDLE h = CreateFileW((uitmap + L"\\Overzicht.txt").c_str(), FILE_APPEND_DATA, FILE_SHARE_READ, nullptr, OPEN_ALWAYS, 0, nullptr);
  if (h == INVALID_HANDLE_VALUE) return;
  string s = (GetLastError() == ERROR_ALREADY_EXISTS ? "" : "\xEF\xBB\xBF") + smal(regel) + "\r\n";
  DWORD k;
  WriteFile(h, s.data(), (DWORD)s.size(), &k, nullptr);
  CloseHandle(h);
}

template <class B, class V>
static Oogst verwerk_alles(const vector<vector<wstring>> &boeken, bool proef, const wstring &uitmap,
                           const std::atomic<bool> &stop, B nieuw_boek, V voortgang) {
  Oogst o;
  const bool veel = boeken.size() > 1 && !proef;
  SHCreateDirectoryExW(nullptr, werkmap().c_str(), nullptr);
  for (size_t i = 0; i < boeken.size() && !stop; i++) {
    const wstring naam = PathFindFileNameW(boeken[i][0].c_str()), s = sleutel(boeken[i]);
    const wstring af = werkmap() + L"\\af-" + s + L".txt", poging = werkmap() + L"\\poging-" + s + L".txt";
    string t;
    if (veel && lees_bestand(af, t) && bestaat(breed(t))) { o.al_klaar++; continue; }
    // Viel het programma al twee keer om op dit boek, sla het dan over zodat de rest doorgaat.
    t.clear();
    if (veel && lees_bestand(poging, t) && t.size() >= 2) {
      o.mislukt++;
      o.fouten += L"\n" + naam;
      DeleteFileW(poging.c_str());
      noteer(uitmap, naam + L": overgeslagen, het programma liep hier twee keer op vast");
      continue;
    }
    if (veel) schrijf_bestand(poging, t + "x");
    nieuw_boek((int)i + 1, (int)boeken.size());
    try {
      Uitslag u = verwerk(boeken[i], proef, uitmap, stop, voortgang);
      DeleteFileW(poging.c_str());
      if (u.gestopt) { o.gestopt = true; break; }
      o.klaar++;
      if (!proef) {
        schrijf_bestand(af, smal(u.lees));
        noteer(uitmap, naam + L": " + std::to_wstring(u.scans) + L" scans, " + std::to_wstring(u.woorden ? u.rood * 100 / u.woorden : 0) +
                           L"% onzekere woorden" + (u.mislukt ? L", " + std::to_wstring(u.mislukt) + L" scans niet gelezen" : L""));
      }
      o.laatste = std::move(u);
    } catch (const Fout &f) {
      DeleteFileW(poging.c_str());
      if (!veel || f.overal) throw;
      o.mislukt++;
      o.fouten += L"\n" + naam;
      noteer(uitmap, naam + L": niet gelukt, het bestand kan niet geopend worden");
    }
    if (proef) break;  // een voorbeeld van het eerste boek is genoeg
  }
  if (stop) o.gestopt = true;
  return o;
}

// ---------------------------------------------------------------- venster

enum { KIES = 101, PROEFVAK, ZET, OPEN_LEES, OPEN_NU, OPEN_BOEK, OPEN_MAP, ANDERE_MAP };
enum { WM_STAP = WM_APP + 1, WM_KLAAR, WM_NIEUW, WM_OPGEHAALD, WM_HAALT };

static HWND opslaan, andere_map, hoofd, kopje, kies, keuze, proefvak, zet, balk, status, open_lees, open_nu, open_boek, open_map;
static HFONT gewoon, groot;
static vector<vector<wstring>> gekozen;  // elk boek is een pdf, of een rij foto's
static std::atomic<int> boek_nr{1}, boek_tal{1};
static Oogst oogst;
static std::atomic<bool> stop{false};
static bool bezig = false, wil_sluiten = false;
static bool bijwerken = false;     // er wordt een nieuwe versie opgehaald
static bool nieuw_wacht = false;   // gevonden terwijl er een boek gelezen werd
static update::Nieuw nieuwe;       // geschreven voor WM_NIEUW, daarna alleen gelezen
static wstring nieuwe_setup;
static std::atomic<DWORD> begin_tijd;
static Uitslag laatste;
static wstring laatste_fout, uitmap;
static std::thread werker;
static int dpi = 96;
static int S(int x) { return MulDiv(x, dpi, 96); }

static void zeg(const wstring &s) { SetWindowTextW(status, s.c_str()); }

static void schakel() {
  EnableWindow(kies, !bezig && !bijwerken);
  EnableWindow(proefvak, !bezig && !bijwerken);
  EnableWindow(andere_map, !bezig && !bijwerken);
  EnableWindow(zet, !bijwerken && !gekozen.empty() && !(bezig && stop));
  SetWindowTextW(zet, bezig ? L"Stoppen" : Button_GetCheck(proefvak) == BST_CHECKED ? L"2.  Bekijk een voorbeeld" : L"2.  Zet om naar tekst");
  bool er = !bezig && !laatste.nu.empty();
  EnableWindow(open_lees, er);
  EnableWindow(open_nu, er);
  EnableWindow(open_boek, er);
}

// ---- waar de teksten komen; de keuze wordt onthouden

static const wchar_t *SLEUTEL = L"Software\\Boekletter";

static wstring gewone_map() { return speciale_map(CSIDL_PERSONAL) + L"\\Boekletter"; }

static wstring onthouden_map() {
  wchar_t b[2048];
  DWORD n = sizeof b - sizeof(wchar_t), soort = 0;
  HKEY k;
  if (RegOpenKeyExW(HKEY_CURRENT_USER, SLEUTEL, 0, KEY_READ, &k)) return gewone_map();
  LONG fout = RegQueryValueExW(k, L"Map", nullptr, &soort, (BYTE *)b, &n);
  RegCloseKey(k);
  if (fout || soort != REG_SZ) return gewone_map();
  b[n / sizeof(wchar_t)] = 0;
  return *b ? wstring(b) : gewone_map();
}

static void onthoud_map() {
  HKEY k;
  if (RegCreateKeyExW(HKEY_CURRENT_USER, SLEUTEL, 0, nullptr, 0, KEY_WRITE, nullptr, &k, nullptr)) return;
  RegSetValueExW(k, L"Map", 0, REG_SZ, (const BYTE *)uitmap.c_str(), DWORD((uitmap.size() + 1) * sizeof(wchar_t)));
  RegCloseKey(k);
}

static bool kan_bewaren(const wstring &map) {
  SHCreateDirectoryExW(nullptr, map.c_str(), nullptr);
  wstring p = map + L"\\boekletter-" + std::to_wstring(GetCurrentProcessId()) + L".tmp";
  HANDLE h = CreateFileW(p.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_NEW, FILE_FLAG_DELETE_ON_CLOSE, nullptr);
  if (h == INVALID_HANDLE_VALUE) return false;
  CloseHandle(h);
  return true;
}

static void toon_map() {
  wstring doc = speciale_map(CSIDL_PERSONAL), m = uitmap;
  if (m.size() > doc.size() && !StrCmpNIW(m.c_str(), doc.c_str(), (int)doc.size()) && m[doc.size()] == L'\\')
    m = L"Documenten" + m.substr(doc.size());
  SetWindowTextW(opslaan, (L"Opslaan in:  " + m + (m.back() == L':' ? L"\\" : L"")).c_str());
}

static void kies_map() {
  IFileOpenDialog *d = nullptr;
  if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&d)))) return;
  DWORD o = 0;
  d->GetOptions(&o);
  d->SetOptions(o | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_PATHMUSTEXIST);
  d->SetTitle(L"Waar moeten de teksten komen?");
  d->SetOkButtonLabel(L"Hier opslaan");
  IShellItem *begin = nullptr;
  wstring b = bestaat(uitmap + L"\\") ? uitmap + L"\\" : speciale_map(CSIDL_PERSONAL);
  if (SUCCEEDED(SHCreateItemFromParsingName(b.c_str(), nullptr, IID_PPV_ARGS(&begin)))) {
    d->SetFolder(begin);
    begin->Release();
  }
  wstring keus;
  IShellItem *i = nullptr;
  if (SUCCEEDED(d->Show(hoofd)) && SUCCEEDED(d->GetResult(&i))) {
    LPWSTR p = nullptr;
    if (SUCCEEDED(i->GetDisplayName(SIGDN_FILESYSPATH, &p))) {
      keus = p;
      CoTaskMemFree(p);
    }
    i->Release();
  }
  d->Release();
  while (!keus.empty() && keus.back() == L'\\') keus.pop_back();  // "E:\\"
  if (keus.empty()) return;
  if (!kan_bewaren(keus)) {
    MessageBoxW(hoofd, (L"In deze map mag niet opgeslagen worden:\n\n" + keus + L"\n\nKies een andere map.").c_str(), NAAM, MB_ICONINFORMATION);
    return;
  }
  uitmap = keus;
  onthoud_map();
  toon_map();
}

static void stel_in(vector<wstring> v) {
  if (bezig || bijwerken) return;
  v.erase(std::remove_if(v.begin(), v.end(), [](const wstring &p) { return !is_invoer(p); }), v.end());
  if (v.empty()) {
    MessageBoxW(hoofd, L"Kies een pdf-bestand of foto's van de bladzijden.", NAAM, MB_ICONINFORMATION);
    return;
  }
  std::sort(v.begin(), v.end(), [](const wstring &a, const wstring &b) { return StrCmpLogicalW(a.c_str(), b.c_str()) < 0; });
  gekozen.clear();
  vector<wstring> fotos;
  for (auto &p : v) if (is_pdf(p)) gekozen.push_back({p}); else fotos.push_back(p);
  if (!fotos.empty()) gekozen.push_back(fotos);
  laatste = Uitslag();
  wstring t;
  if (gekozen.size() > 1) t = std::to_wstring(gekozen.size()) + L" boeken gekozen";
  else {
    t = PathFindFileNameW(v[0].c_str());
    if (v.size() > 1) t += L"  en nog " + std::to_wstring(v.size() - 1) + L" foto's (samen \x00e9\x00e9n boek)";
  }
  SetWindowTextW(keuze, t.c_str());
  SendMessageW(balk, PBM_SETPOS, 0, 0);
  zeg(L"Klik nu op knop 2.");
  schakel();
  SetFocus(zet);
}

static void kies_boek() {
  vector<wchar_t> buf(65536, 0);
  OPENFILENAMEW o{};
  o.lStructSize = sizeof o;
  o.hwndOwner = hoofd;
  o.lpstrTitle = L"Kies een of meer boeken";
  o.lpstrFilter = L"Scans (pdf of foto's)\0*.pdf;*.jpg;*.jpeg;*.png;*.tif;*.tiff;*.bmp\0";
  o.lpstrFile = buf.data();
  o.nMaxFile = (DWORD)buf.size();
  o.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_ALLOWMULTISELECT | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
  if (!GetOpenFileNameW(&o)) {
    if (CommDlgExtendedError() == FNERR_BUFFERTOOSMALL)
      MessageBoxW(hoofd, L"Dat zijn te veel bestanden tegelijk. Kies er minder.", NAAM, MB_ICONINFORMATION);
    return;
  }
  vector<wstring> v;
  wstring map = buf.data();
  const wchar_t *p = buf.data() + map.size() + 1;
  if (!*p) v.push_back(map);
  for (; *p; p += lstrlenW(p) + 1) v.push_back(map + (map.back() == L'\\' ? L"" : L"\\") + p);
  stel_in(v);
}

static void vraag_update() {
  if (bezig || bijwerken || !IsWindowEnabled(hoofd)) { nieuw_wacht = true; return; }
  nieuw_wacht = false;
  const TASKDIALOG_BUTTON knop[] = {{IDYES, L"Nu bijwerken\nDit duurt ongeveer een minuut. Uw teksten blijven bewaard."},
                                    {IDNO, L"Later\nDe volgende keer wordt het opnieuw gevraagd."}};
  TASKDIALOGCONFIG d{};
  d.cbSize = sizeof d;
  d.hwndParent = hoofd;
  d.dwFlags = TDF_USE_COMMAND_LINKS | TDF_ALLOW_DIALOG_CANCELLATION | TDF_POSITION_RELATIVE_TO_WINDOW;
  d.pszWindowTitle = NAAM;
  d.pszMainIcon = TD_INFORMATION_ICON;
  d.pszMainInstruction = L"Er is een nieuwe versie van Boekletter";
  d.cButtons = 2;
  d.pButtons = knop;
  d.nDefaultButton = IDYES;
  int keus = 0;
  if (FAILED(TaskDialogIndirect(&d, &keus, nullptr, nullptr)) || keus != IDYES || bezig) return;
  bijwerken = true;
  zeg(L"De nieuwe versie wordt opgehaald...");
  SendMessageW(balk, PBM_SETRANGE32, 0, 100);
  SendMessageW(balk, PBM_SETPOS, 0, 0);
  schakel();
  std::thread([] {
    nieuwe_setup = update::download(nieuwe, [](int p) { PostMessageW(hoofd, WM_HAALT, p, 0); });
    PostMessageW(hoofd, WM_OPGEHAALD, 0, 0);
  }).detach();
}

static void update_opgehaald() {
  bijwerken = false;
  SendMessageW(balk, PBM_SETPOS, 0, 0);
  // De installer wacht tot dit venster dicht is en start Boekletter daarna opnieuw.
  if (!nieuwe_setup.empty() && (INT_PTR)ShellExecuteW(nullptr, L"open", nieuwe_setup.c_str(), L"/BIJWERKEN", nullptr, SW_SHOWNORMAL) > 32) {
    DestroyWindow(hoofd);
    return;
  }
  schakel();
  zeg(gekozen.empty() ? L"Klik op knop 1 om te beginnen." : L"Klik nu op knop 2.");
  MessageBoxW(hoofd, L"Het bijwerken is niet gelukt. Is er internet?\n\nU kunt Boekletter gewoon blijven gebruiken.", NAAM, MB_ICONINFORMATION);
}

static void begin() {
  if (bezig) {
    stop = true;
    zeg(L"Even geduld, het programma stopt...");
    schakel();
    return;
  }
  if (werker.joinable()) werker.join();
  if (!kan_bewaren(uitmap)) {  // nu al zeggen, niet pas na uren lezen
    MessageBoxW(hoofd, (L"In deze map kan niet opgeslagen worden:\n\n" + uitmap +
                        L"\n\nZit de USB-stick er nog in? Klik anders op \"Andere map\".").c_str(), NAAM, MB_ICONINFORMATION);
    return;
  }
  bool proef = Button_GetCheck(proefvak) == BST_CHECKED;
  stop = false;
  bezig = true;
  laatste = Uitslag();
  laatste_fout.clear();
  oogst = Oogst();
  boek_nr = boek_tal = 1;
  begin_tijd = GetTickCount();
  zeg(L"Het boek wordt geopend...");
  schakel();
  SetThreadExecutionState(ES_CONTINUOUS | ES_SYSTEM_REQUIRED);  // pc niet laten slapen
  werker = std::thread([proef, v = gekozen] {
    try {
      oogst = verwerk_alles(v, proef, uitmap, stop, [](int nr, int tal) {
        boek_nr = nr;
        boek_tal = tal;
        begin_tijd = GetTickCount();
      }, [](int k, int t, int nieuw) {
        PostMessageW(hoofd, WM_STAP, MAKEWPARAM(k, nieuw), t);
      });
    } catch (const Fout &f) { laatste_fout = f.tekst; }
    catch (...) { laatste_fout = L"Er ging iets mis. Probeer het opnieuw."; }
    PostMessageW(hoofd, WM_KLAAR, 0, 0);
  });
}

static void stap(int k, int nieuw, int t) {
  SendMessageW(balk, PBM_SETRANGE32, 0, t);
  SendMessageW(balk, PBM_SETPOS, k, 0);
  if (stop) return;
  wstring s = boek_tal > 1 ? L"Boek " + std::to_wstring(boek_nr) + L" van " + std::to_wstring(boek_tal) + L": " + std::to_wstring(k) + L" van " + std::to_wstring(t) + L" scans gelezen."
                           : L"Bezig: " + std::to_wstring(k) + L" van " + std::to_wstring(t) + L" scans gelezen.";
  if (nieuw >= 3 && k < t) {
    int m = int((GetTickCount() - begin_tijd) / 60000.0 / nieuw * (t - k) + 0.5);
    s += m < 1 ? wstring(boek_tal > 1 ? L"\nDit boek nog" : L"\nNog") + L" minder dan een minuut."
       : m < 90 ? wstring(boek_tal > 1 ? L"\nDit boek nog" : L"\nNog") + L" ongeveer " + std::to_wstring(m) + (m == 1 ? L" minuut." : L" minuten.")
                : wstring(boek_tal > 1 ? L"\nDit boek nog" : L"\nNog") + L" ongeveer " + std::to_wstring((m + 30) / 60) + L" uur.";
  }
  zeg(s);
}

#include "voorbeeld.h"

static void klaar() {
  if (werker.joinable()) werker.join();
  SetThreadExecutionState(ES_CONTINUOUS);
  bezig = false;
  laatste = std::move(oogst.laatste);
  laatste.gestopt = oogst.gestopt;
  if (wil_sluiten) { DestroyWindow(hoofd); return; }
  schakel();
  if (!laatste_fout.empty()) {
    zeg(L"Het is niet gelukt.");
    MessageBoxW(hoofd, laatste_fout.c_str(), NAAM, MB_ICONWARNING);
  } else if (laatste.gestopt) {
    zeg(L"Gestopt. Klik weer op knop 2 om verder te gaan waar u gebleven was.");
  } else {
    wstring s = L"Klaar! Klik op knop 3 om de tekst te bekijken.";
    if (gekozen.size() > 1 && laatste.kijkjes.empty()) {
      s = L"Klaar! " + std::to_wstring(oogst.klaar + oogst.al_klaar) + L" van " + std::to_wstring(gekozen.size()) + L" boeken zijn omgezet.";
      if (oogst.al_klaar) s += L" (" + std::to_wstring(oogst.al_klaar) + L" waren al klaar)";
      s += L"\nKlik op \"Open de map\".";
      if (oogst.mislukt) MessageBoxW(hoofd, (L"Deze boeken zijn niet gelukt:\n" + oogst.fouten).c_str(), NAAM, MB_ICONWARNING);
    }
    if (laatste.mislukt) s += L"\n" + std::to_wstring(laatste.mislukt) + L" scan(s) konden niet gelezen worden.";
    zeg(s);
    MessageBeep(MB_OK);
    if (GetForegroundWindow() != hoofd) FlashWindow(hoofd, TRUE);
    SetFocus(IsWindowEnabled(open_lees) ? open_lees : open_map);
    if (!laatste.kijkjes.empty()) open_voorbeeld(std::move(laatste.kijkjes));
    laatste.kijkjes.clear();
  }
  if (nieuw_wacht) PostMessageW(hoofd, WM_NIEUW, 0, 0);
}

static void open(const wstring &p) {
  if ((INT_PTR)ShellExecuteW(hoofd, nullptr, p.c_str(), nullptr, nullptr, SW_SHOWNORMAL) <= 32)
    MessageBoxW(hoofd, (L"Dit bestand kan niet geopend worden. Open het vanuit WordPerfect:\n\n" + p).c_str(), NAAM, MB_ICONINFORMATION);
}

static HWND maak(const wchar_t *klasse, const wchar_t *tekst, DWORD stijl, int x, int y, int b, int h, int id, HFONT f) {
  HWND w = CreateWindowExW(0, klasse, tekst, WS_CHILD | WS_VISIBLE | stijl, S(x), S(y), S(b), S(h), hoofd,
                           (HMENU)(INT_PTR)id, GetModuleHandleW(nullptr), nullptr);
  SendMessageW(w, WM_SETFONT, (WPARAM)f, TRUE);
  return w;
}

static LRESULT CALLBACK venster(HWND w, UINT m, WPARAM a, LPARAM l) {
  switch (m) {
    case WM_CREATE: {
      hoofd = w;
      const DWORD K = WS_TABSTOP | BS_PUSHBUTTON;
      kopje = maak(L"STATIC", L"Oude boeken omzetten naar gewone tekst", 0, 24, 18, 592, 32, 0, groot);
      kies = maak(L"BUTTON", L"1.  Kies het boek of de boeken", K, 24, 64, 592, 62, KIES, groot);
      keuze = maak(L"STATIC", L"Nog geen boek gekozen.", SS_NOPREFIX | SS_ENDELLIPSIS, 28, 134, 584, 28, 0, gewoon);
      andere_map = maak(L"BUTTON", L"Andere map...", K, 456, 170, 160, 40, ANDERE_MAP, gewoon);
      zet = maak(L"BUTTON", L"", K, 24, 222, 592, 62, ZET, groot);
      opslaan = maak(L"STATIC", L"", SS_NOPREFIX | SS_PATHELLIPSIS, 28, 179, 420, 28, 0, gewoon);
      proefvak = maak(L"BUTTON", L" Alleen de eerste 5 scans, om te proberen", WS_TABSTOP | BS_AUTOCHECKBOX, 28, 292, 584, 30, PROEFVAK, gewoon);
      balk = maak(PROGRESS_CLASSW, L"", 0, 24, 334, 592, 22, 0, gewoon);
      status = maak(L"STATIC", L"Klik op knop 1 om te beginnen.", SS_NOPREFIX, 28, 364, 584, 56, 0, gewoon);
      open_lees = maak(L"BUTTON", L"3.  Bekijk de tekst", K, 24, 426, 592, 62, OPEN_LEES, groot);
      open_nu = maak(L"BUTTON", L"Spelling van nu", K, 24, 498, 190, 44, OPEN_NU, gewoon);
      open_boek = maak(L"BUTTON", L"Zoals in het boek", K, 225, 498, 190, 44, OPEN_BOEK, gewoon);
      open_map = maak(L"BUTTON", L"Open de map", K, 426, 498, 190, 44, OPEN_MAP, gewoon);
      toon_map();
      schakel();
      DragAcceptFiles(w, TRUE);
      return 0;
    }
    case WM_CTLCOLORSTATIC:
      SetBkMode((HDC)a, TRANSPARENT);
      return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
    case WM_COMMAND:
      switch (LOWORD(a)) {
        case IDOK: {  // Enter drukt op de knop die gekozen is
          HWND f = GetFocus();
          if (f && GetParent(f) == w && IsWindowEnabled(f)) SendMessageW(f, BM_CLICK, 0, 0);
          break;
        }
        case KIES: kies_boek(); break;
        case ANDERE_MAP: kies_map(); break;
        case PROEFVAK: schakel(); break;
        case ZET: begin(); break;
        case OPEN_LEES: open(laatste.lees); break;
        case OPEN_NU: open(laatste.nu); break;
        case OPEN_BOEK: open(laatste.boek); break;
        case OPEN_MAP:
          SHCreateDirectoryExW(nullptr, uitmap.c_str(), nullptr);
          open(uitmap + L"\\");
          break;
      }
      return 0;
    case WM_DROPFILES: {
      vector<wstring> v;
      for (UINT i = 0, n = DragQueryFileW((HDROP)a, ~0u, nullptr, 0); i < n; i++) {
        wstring p(DragQueryFileW((HDROP)a, i, nullptr, 0), 0);
        DragQueryFileW((HDROP)a, i, &p[0], (UINT)p.size() + 1);
        v.push_back(p);
      }
      DragFinish((HDROP)a);
      stel_in(v);
      return 0;
    }
    case WM_STAP: stap(LOWORD(a), HIWORD(a), (int)l); return 0;
    case WM_KLAAR: klaar(); return 0;
    case WM_NIEUW: vraag_update(); return 0;
    case WM_HAALT: SendMessageW(balk, PBM_SETPOS, a, 0); return 0;
    case WM_OPGEHAALD: update_opgehaald(); return 0;
    case WM_CLOSE:
      if (!bezig) DestroyWindow(w);
      else if (MessageBoxW(w, L"Het boek is nog niet klaar. Toch stoppen?\n\nU kunt later verdergaan.", NAAM,
                           MB_YESNO | MB_ICONQUESTION) == IDYES) {
        if (!bezig) DestroyWindow(w);  // ondertussen toch klaar geraakt
        else { wil_sluiten = true; if (!stop) begin(); }
      }
      return 0;
    case WM_DESTROY: PostQuitMessage(0); return 0;
  }
  return DefWindowProcW(w, m, a, l);
}

int WINAPI WinMain(HINSTANCE hi, HINSTANCE, LPSTR, int) {
  SetProcessDPIAware();
  CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
  ULONG_PTR gt;
  Gdiplus::GdiplusStartupInput gi;
  Gdiplus::GdiplusStartup(&gt, &gi, nullptr);
  if (!laad_pdfium()) {
    MessageBoxW(nullptr, L"Er ontbreekt een onderdeel. Installeer Boekletter opnieuw.", NAAM, MB_ICONERROR);
    return 1;
  }
  uitmap = onthouden_map();

  int n = 0;
  LPWSTR *arg = CommandLineToArgvW(GetCommandLineW(), &n);
  if (n == 4 && !lstrcmpiW(arg[1], L"/tekst")) {  // om de regels te proberen: overgetypte oude tekst, zonder scan
    string t, w;
    Spelling sp;
    if (!lees_bestand(arg[2], t) || !lees_bestand(programmamap() + L"\\woorden.txt", w) || !sp.laad(w)) return 1;
    Blad b;
    b.emplace_back();
    for (size_t p = 0, e; p < t.size(); p = e + 1) {
      e = min(t.find('\n', p), t.size());
      Regel r;
      wstring l = breed(t.substr(p, e - p));
      for (size_t q = 0, f; q < l.size(); q = f + 1) { f = min(l.find(L' ', q), l.size()); if (f > q) r.push_back({l.substr(q, f - q), 90}); }
      if (r.empty()) { if (!b.back().empty()) b.emplace_back(); } else b.back().push_back(r);
    }
    if (b.back().empty()) b.pop_back();
    nabewerken(b);
    Blad k = hertaal(b, sp);
    return !schrijf_bestand(wstring(arg[3]) + L"-nu.txt", naar_txt({k}, false)) || !schrijf_bestand(wstring(arg[3]) + L"-leesbaar.txt", leesbaar_txt(Leesbaar(sp).boek({k})));
  }
  if (n == 4 && !lstrcmpiW(arg[1], L"/stil")) {  // zonder venster: /stil "boek.pdf|boek2.pdf" uitmap
    try {
      vector<vector<wstring>> v;
      wstring l = arg[2];
      for (size_t p = 0, e; p <= l.size(); p = e + 1) { e = min(l.find(L'|', p), l.size()); v.push_back({l.substr(p, e - p)}); }
      auto o = verwerk_alles(v, false, arg[3], stop, [](int, int) {}, [](int, int, int) {});
      return o.mislukt || o.laatste.mislukt ? 2 : 0;
    } catch (...) { return 1; }
  }

  INITCOMMONCONTROLSEX ic{sizeof ic, ICC_PROGRESS_CLASS | ICC_STANDARD_CLASSES};
  InitCommonControlsEx(&ic);
  HDC dc = GetDC(nullptr);
  dpi = GetDeviceCaps(dc, LOGPIXELSY);
  ReleaseDC(nullptr, dc);
  RECT wa;
  SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
  dpi = min(dpi, int((wa.bottom - wa.top - 40) * 96 / 562));  // past ook op een klein scherm
  auto font = [](int px, int dik) {
    return CreateFontW(-S(px), 0, 0, 0, dik, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
  };
  gewoon = font(19, FW_NORMAL);
  groot = font(23, FW_SEMIBOLD);

  WNDCLASSW k{};
  k.lpfnWndProc = venster;
  k.hInstance = hi;
  k.hIcon = LoadIconW(hi, MAKEINTRESOURCEW(1));
  k.hCursor = LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW);
  k.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
  k.lpszClassName = L"BoekletterVenster";
  RegisterClassW(&k);
  const DWORD stijl = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
  RECT r{0, 0, S(640), S(562)};
  AdjustWindowRect(&r, stijl, FALSE);
  int b = r.right - r.left, h = r.bottom - r.top;
  HWND w = CreateWindowExW(0, k.lpszClassName, L"Boekletter " VERSIE, stijl, wa.left + (wa.right - wa.left - b) / 2,
                           max((int)wa.top, int(wa.top + (wa.bottom - wa.top - h) / 2)), b, h, nullptr, nullptr, hi, nullptr);
  ShowWindow(w, SW_SHOW);
  if (n > 1) stel_in(vector<wstring>(arg + 1, arg + n));
  std::thread([] {  // op de achtergrond; zonder internet merkt niemand er iets van
    if (update::zoek(VERSIE, nieuwe)) PostMessageW(hoofd, WM_NIEUW, 0, 0);
  }).detach();
  MSG m;
  while (GetMessageW(&m, nullptr, 0, 0) > 0)
    if (!IsDialogMessageW(voorbeeld ? voorbeeld : w, &m)) {
      TranslateMessage(&m);
      DispatchMessageW(&m);
    }
  if (werker.joinable()) werker.join();
  return 0;
}
