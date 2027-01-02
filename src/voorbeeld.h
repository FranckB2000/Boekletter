// Voorbeeldvenster na "alleen de eerste 5 scans": links de scan, rechts de tekst.
// Wordt in main.cpp ingevoegd na de gedeelde vensterfuncties.
#pragma once
#include <richedit.h>

enum { V_VORIGE = 201, V_VOLGENDE, V_LEES, V_SPEL, V_BOEK, V_HEEL, V_DICHT };

static HWND voorbeeld, v_vorige, v_volgende, v_nummer, v_soort[3], v_tekst, v_uitleg, v_rood, v_heel, v_dicht;
static vector<Kijkje> kijkjes;
static size_t v_nu = 0;
static int v_keus = 0;  // 0 leesbaar, 1 spelling van nu, 2 zoals in het boek
static bool v_groot = false;
static RECT v_vlak;          // hier staat de scan
static POINT v_muis;

struct Bron { const string *s; size_t p; };
static DWORD CALLBACK v_lees(DWORD_PTR c, LPBYTE uit, LONG n, LONG *gelezen) {
  Bron &b = *(Bron *)c;
  size_t k = min((size_t)n, b.s->size() - b.p);
  memcpy(uit, b.s->data() + b.p, k);
  b.p += k;
  *gelezen = (LONG)k;
  return 0;
}

static void v_toon() {
  const Kijkje &k = kijkjes[v_nu];
  SetWindowTextW(v_nummer, (L"Scan " + std::to_wstring(v_nu + 1) + L" van " + std::to_wstring(kijkjes.size())).c_str());
  for (int i = 0; i < 3; i++) Button_SetCheck(v_soort[i], i == v_keus ? BST_CHECKED : BST_UNCHECKED);
  EnableWindow(v_vorige, v_nu > 0);
  EnableWindow(v_volgende, v_nu + 1 < kijkjes.size());
  Bron b{v_keus == 0 ? &k.lees : v_keus == 1 ? &k.nu : &k.boek, 0};
  EDITSTREAM e{};
  e.dwCookie = (DWORD_PTR)&b;
  e.pfnCallback = v_lees;
  SendMessageW(v_tekst, EM_STREAMIN, SF_RTF, (LPARAM)&e);
  SendMessageW(v_tekst, EM_SETSEL, 0, 0);
  SendMessageW(v_tekst, WM_VSCROLL, SB_TOP, 0);
  InvalidateRect(voorbeeld, &v_vlak, FALSE);
}

static void v_indeling() {
  RECT r;
  GetClientRect(voorbeeld, &r);
  // De regelhoogte verschilt per Windows en lettertype: opmeten, niet gokken.
  HDC dc = GetDC(voorbeeld);
  HGDIOBJ oud = SelectObject(dc, gewoon);
  TEXTMETRICW t{};
  GetTextMetricsW(dc, &t);
  SelectObject(dc, oud);
  ReleaseDC(voorbeeld, dc);
  const int regel = t.tmHeight + S(2);
  const int R = S(12), K = S(44), b = r.right, h = r.bottom;
  const int rij = max(K, regel * 2), midden = b * 45 / 100, onder = h - R - rij;
  auto zet_op = [](HWND w, int x, int y, int b, int h) { MoveWindow(w, x, y, max(1, b), max(1, h), TRUE); };
  zet_op(v_vorige, R, R, S(120), K);
  zet_op(v_nummer, R + S(120), R + (K - regel) / 2, midden - R * 2 - S(240), regel);
  zet_op(v_volgende, midden - R - S(120), R, S(120), K);
  const int tb = (b - midden - R) / 3;
  for (int i = 0; i < 3; i++) zet_op(v_soort[i], midden + i * tb, R, tb - S(4), K);
  v_vlak = {R, R * 2 + K, midden - R, onder - R};
  zet_op(v_tekst, midden, R * 2 + K, b - midden - R, onder - R * 3 - K);
  zet_op(v_uitleg, R, onder, b - R * 4 - S(390), regel);
  zet_op(v_rood, R, onder + regel, b - R * 4 - S(390), regel);
  zet_op(v_dicht, b - R - S(120), onder + (rij - K) / 2, S(120), K);
  zet_op(v_heel, b - R * 2 - S(390), onder + (rij - K) / 2, S(270), K);
  InvalidateRect(voorbeeld, nullptr, TRUE);
}

static void v_teken(HDC dc) {
  const Beeld &im = kijkjes[v_nu].scan;
  const int b = v_vlak.right - v_vlak.left, h = v_vlak.bottom - v_vlak.top;
  if (b < 1 || h < 1) return;
  HDC g = CreateCompatibleDC(dc);
  HBITMAP m = CreateCompatibleBitmap(dc, b, h), oud = (HBITMAP)SelectObject(g, m);
  RECT r{0, 0, b, h};
  FillRect(g, &r, GetSysColorBrush(COLOR_BTNFACE));
  if (im.b && im.h) {
    double s = min(double(b) / im.b, double(h) / im.h);
    int x, y, w, v;
    if (v_groot) s = max(s * 1.5, 1.0);
    w = int(im.b * s);
    v = int(im.h * s);
    if (v_groot) {  // het beeld schuift mee met de muis
      double mx = min(1.0, max(0.0, double(v_muis.x - v_vlak.left) / b)), my = min(1.0, max(0.0, double(v_muis.y - v_vlak.top) / h));
      x = w > b ? -int((w - b) * mx) : (b - w) / 2;
      y = v > h ? -int((v - h) * my) : (h - v) / 2;
    } else x = (b - w) / 2, y = (h - v) / 2;
    struct { BITMAPINFOHEADER h; RGBQUAD k[256]; } i{};
    i.h.biSize = sizeof i.h;
    i.h.biWidth = im.b;
    i.h.biHeight = -im.h;
    i.h.biPlanes = 1;
    i.h.biBitCount = 8;
    for (int k = 0; k < 256; k++) i.k[k] = {BYTE(k), BYTE(k), BYTE(k), 0};
    SetStretchBltMode(g, HALFTONE);
    SetBrushOrgEx(g, 0, 0, nullptr);
    StretchDIBits(g, x, y, w, v, 0, 0, im.b, im.h, im.px.data(), (BITMAPINFO *)&i, DIB_RGB_COLORS, SRCCOPY);
  }
  FrameRect(g, &r, GetSysColorBrush(COLOR_BTNSHADOW));
  BitBlt(dc, v_vlak.left, v_vlak.top, b, h, g, 0, 0, SRCCOPY);
  SelectObject(g, oud);
  DeleteObject(m);
  DeleteDC(g);
}

static void v_sluit() {
  EnableWindow(hoofd, TRUE);  // eerst dit, anders springt een ander programma naar voren
  DestroyWindow(voorbeeld);
}

static LRESULT CALLBACK v_venster(HWND w, UINT m, WPARAM a, LPARAM l) {
  switch (m) {
    case WM_SIZE: if (v_dicht) v_indeling(); return 0;
    case WM_GETMINMAXINFO: ((MINMAXINFO *)l)->ptMinTrackSize = {S(840), S(420)}; return 0;
    case WM_CTLCOLORSTATIC:
      SetBkMode((HDC)a, TRANSPARENT);
      if ((HWND)l == v_rood) SetTextColor((HDC)a, RGB(192, 0, 0));
      return (LRESULT)GetSysColorBrush(COLOR_WINDOW);
    case WM_PAINT: {
      PAINTSTRUCT p;
      HDC dc = BeginPaint(w, &p);
      if (v_nu < kijkjes.size()) v_teken(dc);
      EndPaint(w, &p);
      return 0;
    }
    case WM_LBUTTONDOWN: {
      v_muis = {GET_X_LPARAM(l), GET_Y_LPARAM(l)};
      if (PtInRect(&v_vlak, v_muis)) v_groot = !v_groot, InvalidateRect(w, &v_vlak, FALSE);
      return 0;
    }
    case WM_MOUSEMOVE:
      if (v_groot) v_muis = {GET_X_LPARAM(l), GET_Y_LPARAM(l)}, InvalidateRect(w, &v_vlak, FALSE);
      return 0;
    case WM_SETCURSOR: {
      POINT p;
      GetCursorPos(&p);
      ScreenToClient(w, &p);
      if (LOWORD(l) == HTCLIENT && PtInRect(&v_vlak, p)) { SetCursor(LoadCursorW(nullptr, (LPCWSTR)IDC_HAND)); return TRUE; }
      break;
    }
    case WM_COMMAND:
      switch (LOWORD(a)) {
        case IDOK: {
          HWND f = GetFocus();
          if (f && GetParent(f) == w && f != v_tekst && IsWindowEnabled(f)) SendMessageW(f, BM_CLICK, 0, 0);
          break;
        }
        case V_VORIGE: if (v_nu > 0) v_nu--, v_toon(); break;
        case V_VOLGENDE: if (v_nu + 1 < kijkjes.size()) v_nu++, v_toon(); break;
        case V_LEES: case V_SPEL: case V_BOEK: if (v_keus != LOWORD(a) - V_LEES) v_keus = LOWORD(a) - V_LEES, v_toon(); break;
        case V_HEEL:
          v_sluit();
          Button_SetCheck(proefvak, BST_UNCHECKED);
          schakel();
          begin();
          break;
        case IDCANCEL:
        case V_DICHT: v_sluit(); break;
      }
      return 0;
    case WM_CLOSE: v_sluit(); return 0;
    case WM_DESTROY:
      voorbeeld = v_dicht = nullptr;
      kijkjes.clear();
      if (nieuw_wacht && !bezig) PostMessageW(hoofd, WM_NIEUW, 0, 0);
      return 0;
  }
  return DefWindowProcW(w, m, a, l);
}

static void open_voorbeeld(vector<Kijkje> k) {
  static const HMODULE rijk = LoadLibraryW(L"Msftedit.dll");  // hoort bij Windows
  if (k.empty() || !rijk || voorbeeld) return;
  kijkjes = std::move(k);
  v_nu = 0;
  v_keus = 0;
  v_groot = false;
  HINSTANCE hi = GetModuleHandleW(nullptr);
  static ATOM klasse = 0;
  if (!klasse) {
    WNDCLASSW c{};
    c.lpfnWndProc = v_venster;
    c.hInstance = hi;
    c.hIcon = LoadIconW(hi, MAKEINTRESOURCEW(1));
    c.hCursor = LoadCursorW(nullptr, (LPCWSTR)IDC_ARROW);
    c.hbrBackground = GetSysColorBrush(COLOR_WINDOW);
    c.lpszClassName = L"BoekletterVoorbeeld";
    klasse = RegisterClassW(&c);
  }
  RECT wa;
  SystemParametersInfoW(SPI_GETWORKAREA, 0, &wa, 0);
  voorbeeld = CreateWindowExW(0, L"BoekletterVoorbeeld", L"Boekletter - voorbeeld", WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                              wa.left, wa.top, wa.right - wa.left, wa.bottom - wa.top, hoofd, nullptr, hi, nullptr);
  if (!voorbeeld) { kijkjes.clear(); return; }
  auto mk = [&](const wchar_t *kl, const wchar_t *t, DWORD st, int id, DWORD ex = 0) {
    HWND w = CreateWindowExW(ex, kl, t, WS_CHILD | WS_VISIBLE | st, 0, 0, 10, 10, voorbeeld, (HMENU)(INT_PTR)id, hi, nullptr);
    SendMessageW(w, WM_SETFONT, (WPARAM)gewoon, TRUE);
    return w;
  };
  const DWORD K = WS_TABSTOP | BS_PUSHBUTTON;
  v_vorige = mk(L"BUTTON", L"Vorige", K, V_VORIGE);
  v_nummer = mk(L"STATIC", L"", SS_CENTER, 0);
  v_volgende = mk(L"BUTTON", L"Volgende", K, V_VOLGENDE);
  const DWORD W = BS_AUTORADIOBUTTON | BS_PUSHLIKE;
  v_soort[0] = mk(L"BUTTON", L"Leesbaar", W | WS_TABSTOP | WS_GROUP, V_LEES);
  v_soort[1] = mk(L"BUTTON", L"Spelling van nu", W, V_SPEL);
  v_soort[2] = mk(L"BUTTON", L"Zoals in het boek", W, V_BOEK);
  v_tekst = mk(MSFTEDIT_CLASS, L"", WS_GROUP | WS_TABSTOP | WS_VSCROLL | ES_MULTILINE | ES_READONLY | ES_AUTOVSCROLL, 0, WS_EX_CLIENTEDGE);
  SendMessageW(v_tekst, EM_EXLIMITTEXT, 0, 8 << 20);
  SendMessageW(v_tekst, EM_SETMARGINS, EC_LEFTMARGIN | EC_RIGHTMARGIN, MAKELPARAM(S(12), S(12)));
  v_uitleg = mk(L"STATIC", L"Klik op de scan om hem groter te zien.", SS_NOPREFIX | SS_ENDELLIPSIS, 0);
  v_rood = mk(L"STATIC", L"Rode woorden zijn onzeker: kijk die na.", SS_NOPREFIX | SS_ENDELLIPSIS, 0);
  v_heel = mk(L"BUTTON", gekozen.size() > 1 ? L"Goed, doe alle boeken" : L"Goed, doe het hele boek", K, V_HEEL);
  v_dicht = mk(L"BUTTON", L"Sluiten", K, V_DICHT);
  v_indeling();
  v_toon();
  EnableWindow(hoofd, FALSE);
  ShowWindow(voorbeeld, SW_SHOWMAXIMIZED);
  SetFocus(v_volgende && IsWindowEnabled(v_volgende) ? v_volgende : v_dicht);
}
