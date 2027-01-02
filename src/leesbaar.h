// Van "spelling van nu" naar een tekst die vlotter leest: vaste uitdrukkingen, naamvallen,
// dubbele ontkenning en leestekens. Alleen vaste regels. De volgorde van de woorden blijft meestal staan.
// Wordt in main.cpp ingevoegd na hertaal().
#pragma once

struct Lw {            // een woord met de leestekens eromheen
  wstring voor, w, na;
  string bron;         // zoals in het boek, kleine letters
  float z = 100;
  int blad = 0;        // > 0: hier begint deze bladzijde
};
struct Lal {           // een alinea van de leesbare tekst
  bool titel = false;
  vector<Lw> w;
};

class Leesbaar {
  const Spelling &sp;
  typedef vector<Lw> V;

  static bool in(const string &w, const char *l) { return Spelling::in(w, l); }
  static string kl(const Lw &x) { return smal(klein(x.w)); }
  static string op(const V &v, size_t i) { return i < v.size() ? kl(v[i]) : string(); }
  static bool los(const V &v, size_t i) { return i < v.size() && v[i].na.empty(); }  // geen leesteken erachter
  static void zet(Lw &x, const string &n) { x.w = als(x.w, breed(n)); }
  static bool einde(const wstring &na) { return na.find_first_of(L".?!") != wstring::npos; }

  // Korte woorden en werkwoorden die geen zelfstandig naamwoord zijn.
  static bool functie(const string &w) {
    static const char *F =
      " de het een den der des dat die dit deze dezen deser dien gene geen geene zijn haar hun uw mijn onze ons mij hem hen u zij wij ik hij gij men zich "
      " en of maar want doch toch ook als dan noch nog niet niets nooit wel zo zodat opdat omdat daarom daar waar hier er toen nu al alle alles elk elke ieder iedere "
      " in op aan van voor door uit met bij tot te ten ter om over onder tegen na naar zonder tussen binnen buiten boven achter naast sinds tijdens behalve jegens "
      " wie wat welke welk wanneer hoe eer voordat indien hoewel dewijl terwijl "
      " is was waren zijt bent ben heeft hebben had hadden hebt heb wordt worden werd werden zal zullen zult zou zouden kan kunnen kon konden moet moeten moest "
      " mag mogen mocht wil willen wilde doet doen deed deden gaat gaan ging gingen komt komen kwam kwamen staat staan stond zegt zeggen zei zeide zeiden ziet zien zag zagen "
      " laat laten liet liete geeft geven gaf weet weten wist kent maakt maken houdt houden neemt nemen nam ligt leggen legt blijft blijven bleef roept leert spreekt sprak hoort gelooft wezen ";
    return in(w, F);
  }
  static bool het_woord(const string &w) {
    static const char *H =
      " leven lichaam huis woord geloof vlees bloed hart volk kind land boek licht oordeel verbond evangelie koninkrijk rijk gebod zaad einde begin werk water vuur brood "
      " kwaad goed gebed leger dier geweten verderf offer altaar kruis graf oog oor hoofd lijf zwaard schip paard middel ogenblik gevaar deel jaar uur feit getal gezicht "
      " hemelrijk schepsel voorbeeld recht onrecht verdriet lijden sterven verstand gemoed gevoel vermaak verlangen verlies bevel antwoord gezag ambt testament sacrament "
      " avondmaal zaakje dorp veld bos eiland gras kruid goud zilver geld loon leed heil sieraad kleed bed venster dak gebouw paleis slot stuk werktuig vaartuig gewicht "
      " ding lot nut doel plan gevolg bewijs besluit beeld beginsel onderscheid verschil gesprek gerucht geluid lied gedicht verhaal geschrift schrift papier blad vers kapittel hoofdstuk "
      " lam schaap kalf varken gedrag gebrek gezin geslacht huwelijk maagdom vaderland kwade goede genot gerecht vonnis bestuur bewind gericht ongeluk geluk ongeloof bijgeloof zwijgen spreken bidden ";
    if (in(w, H)) return true;
    for (auto e : {"schap", "heid", "ing", "nis"}) if (w.size() > 5 && !w.compare(w.size() - strlen(e), string::npos, e)) return false;
    return w.size() > 4 && (!w.compare(w.size() - 2, 2, "je") || (w.size() > 5 && !w.compare(w.size() - 4, 4, "isme")));
  }
  // Een naamwoord zou hier kunnen staan (voor "der", "des" en "Gods").
  static bool naamwoord(const V &v, size_t i) { return los(v, i) && kl(v[i]).size() > 2 && !functie(kl(v[i])); }

  // "rechten" voor een naamwoord is "rechte". Leeg als het geen bijvoeglijk naamwoord lijkt.
  string bijvoeglijk(const string &w) const {
    static const char *NIET = " zonde aarde vreugde genade liefde vrede gedachte belofte ziele weide heide einde waarde eerde hoogte diepte lengte breedte ziekte gemeente "
                              " schade kudde bende bode rede wijze vrouwe here heere straffe bruidegomme getuige dode heide bedrijve lasteringe woninge beginne mense menige zake "
                              " name plage wonde wolke stemme tonge sterre duive ";
    if (w.size() < 5 || w.compare(w.size() - 2, 2, "en")) return "";
    string s = w.substr(0, w.size() - 1);
    return sp.rangorde(s) >= 2 && !in(s, NIET) ? s : "";
  }

  // ---- vaste uitdrukkingen: "oud=nieuw", in de spelling van nu
  static const std::map<string, vector<std::pair<vector<string>, vector<string>>>> &uitdrukkingen() {
    static const auto T = [] {
      const char *t =
        "alle het gene dat=alles wat|al het gene dat=alles wat|alle het geen dat=alles wat|alle het gene=alles wat|al het gene=alles wat|het gene dat=wat|het geen dat=wat|het gene=wat|hetgene dat=wat|hetgene=wat|"
        "de gene die=degene die|die gene die=degene die|die gene=degene|alle gene die=allen die|"
        "zo wie dat=wie|zo wie=wie|wie dat=wie|zo wat=wat|zo wanneer=wanneer|zo dat=zodat|al hoewel=hoewel|alhoewel=hoewel|hoe wel=hoewel|"
        "in alzo=in zo|alzo grote=zo grote|grote perikel=groot gevaar|groot perikel=groot gevaar|perikel=gevaar|perikelen=gevaren|"
        "ten eersten=ten eerste|ten anderen=ten tweede|ten derden=ten derde|ten vierden=ten vierde|ten vijfden=ten vijfde|ten laatsten=ten slotte|ten laatste=ten slotte|ten leste=ten slotte|"
        "nu reeds=nu al|alreeds=al|ter dood verwezen=ter dood veroordeeld|van wegen=vanwege|daar en boven=bovendien|daarenboven=bovendien|daar benevens=daarnaast|daarbenevens=daarnaast|"
        "niettegenstaande=ondanks|overmits=omdat|vermits=omdat|nademaal=omdat|naardien=omdat|dewijl=omdat|dewijle=omdat|alwaar=waar|aleer=voordat|voor en aleer=voordat|eer dat=voordat|"
        "mitsgaders=en ook|benevens=naast|nochtans=toch|evenwel=toch|derhalve=daarom|derhalven=daarom|mitsdien=daarom|alsdan=dan|alsnu=nu|alhier=hier|aldaar=daar|"
        "somtijds=soms|altoos=altijd|allewege=altijd|altemaal=allemaal|altegader=allemaal|geduriglijk=voortdurend|gedurige=voortdurende|gedurig=voortdurend|dikmaals=vaak|dikwijls=vaak|menigmaal=vaak|"
        "terstond=meteen|aanstonds=meteen|geenszins=helemaal niet|geenzins=helemaal niet|gewisselijk=zeker|waarachtiglijk=werkelijk|waarlijk=werkelijk|zekerlijk=zeker|eertijds=vroeger|weleer=vroeger|"
        "heden ten dage=tegenwoordig|desgelijks=net zo|dewelke=die|hetwelk=wat|het welk=wat|murmureren=morren|penitentie=boete|geëxecuteerd=terechtgesteld|geexecuteerd=terechtgesteld|"
        "richter=rechter|naarstig=ijverig|naarstige=ijverige|naarstiglijk=ijverig|eeuwiglijk=eeuwig|lichtelijk=gemakkelijk|kortelijk=kort|inzonderheid=vooral|bijzonderlijk=vooral|nopende=over|belangende=over|aangaande=over|"
        "ellendigheid=ellende|betrachting=beoefening|ter dege=terdege|gieriglijk=gretig|deerlijk=jammerlijk|voorgemelde=eerder genoemde|voornoemde=eerder genoemde|voorzegde=eerder genoemde|gemelde=genoemde|"
        "alle ogenblik=elk ogenblik|te vernemen naar=te vragen naar|zo gans=zo geheel|gans en gaar=helemaal|te wezen=te zijn|te samen=samen|tezamen=samen|"
        "daar in dat=waarin|daar door dat=waardoor|daardoor dat=waardoor|daarin dat=waarin|"
        "gij zijt=u bent|zijt gij=bent u|gij waart=u was|waart gij=was u|gijlieden=jullie|ulieden=jullie|gij=u|hadt=had|"
        "dien is=voor hem is|dien=die|de zulke=zulke mensen|iegelijk=ieder|zo lief heeft=zo lief heeft|alzo lief=zo lief|dezen=deze|genen=gene|ja zelfs=zelfs|niemendal=helemaal niets|niet met allen=helemaal niets|van node=nodig|van noden=nodig|te niet=teniet|"
        "jesus=Jezus|ende=en|";
      std::map<string, vector<std::pair<vector<string>, vector<string>>>> m;
      auto knip = [](const string &s) { vector<string> v; for (size_t p = 0, e; p <= s.size(); p = e + 1) { e = s.find(' ', p); if (e == string::npos) e = s.size(); v.push_back(s.substr(p, e - p)); } return v; };
      string s = t;
      for (size_t p = 0, e; (e = s.find('|', p)) != string::npos; p = e + 1) {
        string d = s.substr(p, e - p);
        size_t k = d.find('=');
        auto a = knip(d.substr(0, k));
        m[a[0]].push_back({a, knip(d.substr(k + 1))});
      }
      for (auto &q : m) std::stable_sort(q.second.begin(), q.second.end(), [](auto &a, auto &b) { return a.first.size() > b.first.size(); });
      return m;
    }();
    return T;
  }
  static void vervang_uitdrukkingen(V &v) {
    for (size_t i = 0; i < v.size(); i++) {
      auto t = uitdrukkingen().find(kl(v[i]));
      if (t == uitdrukkingen().end()) continue;
      for (auto &r : t->second) {
        const size_t n = r.first.size();
        bool past = i + n <= v.size();
        for (size_t k = 0; past && k < n; k++) past = kl(v[i + k]) == r.first[k] && (k + 1 == n || (v[i + k].na.empty() && v[i + k + 1].voor.empty()));
        // "wie dat" alleen aan het begin van een zinsdeel; "gemelde" en "die" niet als er niets op volgt
        if (past && r.first[0] == "wie" && n == 2 && i && los(v, i - 1)) past = false;
        if (!past) continue;
        V nieuw;
        float z = 100;
        for (size_t k = 0; k < n; k++) z = min(z, v[i + k].z);
        for (auto &w : r.second) { Lw x; x.w = breed(w); x.bron = w; x.z = z; nieuw.push_back(x); }
        nieuw[0].w = als(v[i].w, nieuw[0].w);
        nieuw[0].voor = v[i].voor;
        nieuw[0].blad = v[i].blad;
        nieuw.back().na = v[i + n - 1].na;
        for (size_t k = 1; k < n; k++) if (v[i + k].blad) nieuw[0].blad = v[i + k].blad;
        v.erase(v.begin() + i, v.begin() + i + n);
        v.insert(v.begin() + i, nieuw.begin(), nieuw.end());
        i += nieuw.size() - 1;
        break;
      }
    }
  }

  static void wis(V &v, size_t i) {  // woord weg, leestekens en bladzijde blijven
    if (i) v[i - 1].na += v[i].na;
    if (v[i].blad && i + 1 < v.size()) v[i + 1].blad = v[i].blad;
    v.erase(v.begin() + i);
  }

  // "hij en is niet", "wie niet en kent": het losse "en" van de oude ontkenning valt weg.
  static void ontkenning(V &v) {
    static const char *NEE = " niet niets geen nooit niemand nergens noch nauwelijks ";
    for (size_t i = 1; i + 1 < v.size(); i++) {
      if (v[i].bron != "en" || !los(v, i - 1) || !los(v, i)) continue;
      bool weg = in(op(v, i - 1), NEE);
      if (!weg && functie(op(v, i + 1)))  // "hij en is niet", niet "brood en is"
        for (size_t k = i + 2; k < v.size() && k < i + 8 && !weg; k++) {
          weg = in(op(v, k), NEE);
          if (!los(v, k)) break;
        }
      if (!weg) for (size_t k = i - 1, n = 0; n < 4 && !weg; n++, k--) {  // "geen mens en weet"
        if (!los(v, k)) break;
        weg = in(op(v, k), " geen niemand nooit ") && functie(op(v, i + 1));
        if (!k) break;
      }
      if (weg) wis(v, i--);
    }
    for (size_t i = 0; i + 2 < v.size(); i++)  // "anders niet is, dan": niets anders is dan
      if (op(v, i) == "anders" && op(v, i + 1) == "niet" && los(v, i))
        for (size_t k = i + 2; k < v.size() && k < i + 7; k++)
          if (op(v, k) == "dan") { zet(v[i], "niets"); v[i + 1].w = L"anders"; v[k - 1].na.clear(); break; }
  }

  // ---- naamvallen
  // Maakt van "den rechten middel" of "een verkeerden zin" gewone vormen; i is het lidwoord.
  void groep(V &v, size_t i, bool den) const {
    size_t j = i + 1;
    while (j + 1 < v.size() && los(v, j) && !functie(op(v, j + 1))) {
      string b = bijvoeglijk(op(v, j));
      if (b.empty()) break;
      zet(v[j], b);
      j++;
    }
    if (j < v.size() && op(v, j) == "wille") zet(v[j], "wil");
    if (j < v.size() && den) {
      // naamwoord: j, of een verder als j al een gewoon bijvoeglijk woord op -e is
      size_t n = j;
      if (los(v, j) && j + 1 < v.size() && op(v, j).size() > 3 && op(v, j).back() == 'e' && !functie(op(v, j + 1))) n = j + 1;
      zet(v[i], het_woord(op(v, n)) ? "het" : "de");
    }
  }

  void naamvallen(V &v) const {
    for (size_t i = 0; i + 1 < v.size(); i++) {
      const string w = op(v, i);
      if (!los(v, i)) continue;
      if (w == "den") { groep(v, i, true); continue; }
      if (in(w, " een zijn haar hun uw mijn onze geen die deze ")) groep(v, i, false);
      if (w == "de" && het_woord(op(v, i + 1)) && !in(op(v, i + 1), " goede kwade recht schrift slot graf blad ")) zet(v[i], "het");
      if (w == "de" && op(v, i + 1) == "hellen") zet(v[i + 1], "hel");
      if (in(w, " de het ") && op(v, i + 1) == "wille") zet(v[i + 1], "wil");
      if (w == "deze" && het_woord(op(v, i + 1))) zet(v[i], "dit");

      if (w == "der") {
        if (op(v, i + 1) == "hellen") zet(v[i + 1], "hel");
        if (i && op(v, i - 1) == "van" && los(v, i - 1)) v[i].w = L"de";
        else if (i && naamwoord(v, i - 1)) {
          Lw x = v[i];
          x.w = L"van"; x.na.clear();
          v[i].w = L"de"; v[i].blad = 0;
          v.insert(v.begin() + i, x);
          i++;
        }
        continue;
      }
      if (w == "des" && !in(op(v, i + 1), " te avonds morgens nachts tijds middags anderen ")) {
        size_t j = i + 1;
        if (op(v, j) != "harten" && op(v, j) != "mensen" && j + 1 < v.size() && los(v, j) && !functie(op(v, j + 1))) {
          string b = bijvoeglijk(op(v, j));
          if (!b.empty()) zet(v[j], b), j++;
        }
        const string kaal = zonder_naamval(op(v, j));
        if (kaal.empty()) continue;
        const char *lid = het_woord(kaal) ? "het" : "de";
        if (i && op(v, i - 1) == "van" && los(v, i - 1) && los(v, j) && j + 1 < v.size() && (j + 2 == v.size() || !los(v, j + 1)) && !functie(op(v, j + 1))) {
          // "van des mensen verlossing": van de verlossing van de mens
          Lw y = v[j + 1], a = v[i], x = v[j];
          v[i].w = het_woord(kl(y)) ? L"het" : L"de";
          wstring na = y.na;
          y.na.clear();
          a.w = L"van"; a.blad = 0;
          Lw l = a;
          l.w = breed(lid);
          zet(x, kaal);
          x.na = na;
          V n{v[i], y, a, l};
          for (size_t k = i + 1; k < j; k++) n.push_back(v[k]);
          n.push_back(x);
          v.erase(v.begin() + i, v.begin() + j + 2);
          v.insert(v.begin() + i, n.begin(), n.end());
          i += n.size() - 1;
        } else if (i && naamwoord(v, i - 1)) {
          zet(v[j], kaal);
          Lw x = v[i];
          x.w = L"van"; x.na.clear();
          v[i].w = breed(lid); v[i].blad = 0;
          v.insert(v.begin() + i, x);
          i++;
        }
        continue;
      }
    }
    // "de middel haerder verlossinge": van haar verlossing
    for (size_t i = 1; i < v.size(); i++) {
      if (!in(v[i].bron, " haerder haarder sijner zijner onser onzer uwer hunner mijner ") || !naamwoord(v, i - 1)) continue;
      const string w = op(v, i);
      if (w == "zijner" || w == "hunner" || w == "mijner") zet(v[i], w.substr(0, w.size() - (w == "hunner" ? 3 : 2)));
      if (w == "onzer") zet(v[i], "onze");
      if (w == "uwer") zet(v[i], "uw");
      Lw x = v[i];
      x.w = L"van"; x.na.clear(); x.bron = "van";
      v[i].blad = 0;
      v[i].bron.clear();
      v.insert(v.begin() + i, x);
      i++;
    }
    // "de vloek Gods": de vloek van God. "Gods gebod" blijft.
    for (size_t i = 1; i < v.size(); i++) {
      const string w = op(v, i);
      const char *n = w == "gods" ? "God" : w == "christi" ? "Christus" : nullptr;
      if (!n || !naamwoord(v, i - 1)) continue;
      // Na "de vloek" is het naamwoord compleet en hoort Gods daarbij; anders alleen voor een werkwoord of leesteken.
      const bool compleet = i > 1 && los(v, i - 2) && in(op(v, i - 2), " de het een den dit deze die dat zijn haar ");
      if (!compleet && los(v, i) && i + 1 < v.size() && !functie(op(v, i + 1))) continue;
      if (op(v, i - 1) == "jezus") continue;
      Lw x = v[i];
      x.w = L"van"; x.na.clear();
      v[i].w = breed(n); v[i].blad = 0; v[i].voor.clear();
      v.insert(v.begin() + i, x);
      i++;
    }
  }
  string zonder_naamval(const string &w) const {  // mensen -> mens, vaders -> vader, lichaams -> lichaam
    if (w == "mensen") return "mens";
    if (w == "harten") return "hart";
    if (w == "heren" || w == "heeren") return w == "heren" ? "heer" : "heere";
    if (w == "huizes") return "huis";
    if (w.size() > 3 && w.back() == 's') {
      string s = w.substr(0, w.size() - 1);
      if (sp.rangorde(s) >= 1) return s;
      if (s.size() > 3 && s.back() == 'e' && sp.rangorde(s.substr(0, s.size() - 1)) >= 1) return s.substr(0, s.size() - 1);
    }
    return "";
  }

  // ---- losse gevallen die van de plaats in de zin afhangen
  static void zinsdelen(V &v) {
    bool begin = true, bijzin = false;
    for (size_t i = 0; i < v.size(); i++) {
      if (begin) bijzin = in(op(v, i), " omdat als indien wanneer hoewel aangezien terwijl ");
      if (bijzin && i && v[i - 1].na == L"," && op(v, i) == "zo" && functie(op(v, i + 1)) && los(v, i)) { wis(v, i); bijzin = false; }
      const string w = op(v, i), n = op(v, i + 1);
      if (w == "doch") zet(v[i], begin || (i && !los(v, i - 1)) ? "maar" : "toch");
      if (w == "eer" && los(v, i) && in(n, " hij zij wij ik u men het de dat er ") && (begin || !los(v, i - 1))) zet(v[i], "voordat");
      if (w == "op" && n == "dat" && los(v, i) && in(op(v, i + 2), " hij zij wij ik u men niemand alle de het een er zijn ") && (begin || !los(v, i - 1))) { zet(v[i], "opdat"); wis(v, i + 1); }
      if (w == "ziet" && begin && los(v, i)) { zet(v[i], "zie"); v[i].na = L","; }
      if (w == "wezen" && !los(v, i) && i && !in(op(v, i - 1), " de het een zijn haar hun uw elk "))
        for (size_t k = i, t = 0; k-- > 0 && t < 10; t++) if (in(op(v, k), " laat zal zullen zult zou zouden moet moeten kan kunnen mag mogen wil willen ")) { v[i].w = L"zijn"; break; }
      if (i && w == "dan" && v[i - 1].na == L",") v[i - 1].na.clear();
      begin = einde(v[i].na);
    }
  }

  // Zinnen van een halve bladzijde opknippen op de plaatsen waar dat zeker kan.
  static void knip_zinnen(V &v) {
    size_t begin = 0;
    for (size_t i = 0; i < v.size(); i++) {
      if (einde(v[i].na)) { begin = i + 1; continue; }
      const bool pk = v[i].na == L";", dp = v[i].na == L":";
      if ((!pk && !dp) || i + 1 >= v.size()) continue;
      size_t e = i + 1;
      while (e < v.size() && !einde(v[e].na)) e++;
      if (i + 1 - begin < 6 || e - i < 6) continue;
      if (dp && !in(op(v, i + 1), " maar want daarom toch zo wie ")) continue;
      v[i].na = L".";
      CharUpperBuffW(&v[i + 1].w[0], 1);
      begin = i + 1;
    }
  }

 public:
  explicit Leesbaar(const Spelling &s) : sp(s) {}

  void zin(V &v) const {
    // Een losse onzekere letter na de laatste punt is een vlekje.
    if (v.size() > 2 && v.back().w.size() == 1 && v.back().z < TWIJFEL && einde(v[v.size() - 2].na)) v.pop_back();
    ontkenning(v);
    vervang_uitdrukkingen(v);
    naamvallen(v);
    zinsdelen(v);
    knip_zinnen(v);
    // "de de", "van van" na het omzetten
    for (size_t i = 1; i < v.size(); i++) if (los(v, i - 1) && op(v, i) == op(v, i - 1) && in(op(v, i), " de het van in ")) wis(v, i--);
  }

  // Het hele boek als doorlopende tekst: zonder kolommen, paginacijfers, kopregels en custoden.
  vector<Lal> boek(const vector<Blad> &nu) const {
    auto kaal = [](const Alinea &a) { wstring s; for (auto &r : a) for (auto &w : r) for (wchar_t c : w.t) if (IsCharAlphaW(c)) s += c; return klein(s); };
    auto lengte = [](const Alinea &a) { size_t n = 0; for (auto &r : a) n += r.size(); return n; };
    std::map<wstring, int> koppen;
    for (auto &b : nu) for (size_t i = 0; i < b.size() && i < 2; i++) if (lengte(b[i]) < 9) koppen[kaal(b[i])]++;
    vector<Lal> uit;
    bool titel_open = false;
    for (size_t p = 0; p < nu.size(); p++) {
      auto &b = nu[p];
      bool eerste = true;
      for (size_t i = 0; i < b.size(); i++) {
        const wstring k = kaal(b[i]);
        const size_t n = lengte(b[i]);
        if (!n) continue;
        if (i < 2 && ((k.size() < 6 && n < 3) || (n < 9 && koppen[k] >= 3))) continue;             // paginacijfer, kopregel
        if (i + 1 == b.size() && i && n < 3 && (k.size() < 5 || !IsCharAlphaW(b[i].back().back().t.back()) || p + 1 < nu.size())) {
          // custode (eerste woord van de volgende bladzijde) of katernteken, tenzij het een zin afsluit
          const wstring &t = b[i].back().back().t;
          if (t.back() != L'.' || k.size() < 4) continue;
        }
        V v;
        bool midden = true;
        size_t laatste = b[i].size();
        // Staat de custode nog aan de laatste alinea vast: een los woord op de laatste regel.
        if (i + 1 == b.size() && laatste > 1 && b[i].back().size() == 1) {
          const wstring t = b[i].back()[0].t;
          string volgt;
          if (p + 1 < nu.size()) for (auto &a : nu[p + 1]) { if (lengte(a) > 2) { volgt = smal(klein(a[0].empty() ? L"" : a[0][0].t)); break; } }
          const string c = smal(klein(t.back() == L'-' ? t.substr(0, t.size() - 1) : t));
          if (t.back() == L'-' || (!volgt.empty() && !volgt.compare(0, c.size(), c))) laatste--;
        }
        for (size_t ri = 0; ri < laatste; ri++) {
          auto &r = b[i][ri];
          midden &= r.midden || r.empty();
          for (auto &w : r) {
            size_t a = 0;
            while (a < w.t.size()) {  // "van de" is een Woord, maar twee woorden
              size_t e = w.t.find(L' ', a);
              if (e == wstring::npos) e = w.t.size();
              if (e > a) {
                Lw x;
                wstring s = w.t.substr(a, e - a);
                size_t l = 0, q = s.size();
                while (l < q && !IsCharAlphaNumericW(s[l]) && s[l] != L'\'') l++;
                while (q > l && !IsCharAlphaNumericW(s[q - 1])) q--;
                x.voor = s.substr(0, l);
                x.w = s.substr(l, q - l);
                x.na = s.substr(q);
                x.bron = w.bron;
                x.z = w.z;
                if (x.w.empty()) { if (!v.empty()) v.back().na += x.voor; }
                else v.push_back(x);
              }
              a = e + 1;
            }
          }
        }
        if (i == 0 && v.size() > 2 && v[0].w.find_first_not_of(L"0123456789") == wstring::npos && v[0].na.empty()) v.erase(v.begin());  // paginacijfer
        if (v.empty()) continue;
        if (midden && v.back().na == L",") v.back().na.clear();
        if (eerste) v[0].blad = int(p) + 1, eerste = false;
        // Loopt de zin door van de vorige bladzijde of kolom, dan is het dezelfde alinea.
        const bool verder = !uit.empty() && uit.back().titel == midden && !uit.back().w.empty() &&
                            (midden ? titel_open : IsCharLowerW(v[0].w[0]) && uit.back().w.back().na.find_first_of(L".?!:") == wstring::npos);
        if (!verder) uit.push_back({midden, {}});
        uit.back().w.insert(uit.back().w.end(), v.begin(), v.end());
        titel_open = midden && v.back().na.empty() && functie(kl(v.back()));
      }
    }
    for (auto &a : uit) {
      vector<string> ws;
      for (auto &x : a.w) ws.push_back(kl(x));
      if (!Spelling::is_latijn(ws)) zin(a.w);
    }
    return uit;
  }
};

static string leesbaar_txt(const vector<Lal> &v) {
  string s = "\xEF\xBB\xBF";
  for (auto &a : v) {
    for (size_t i = 0; i < a.w.size(); i++) {
      if (a.w[i].blad) s += "[" + std::to_string(a.w[i].blad) + "] ";
      s += smal(a.w[i].voor + a.w[i].w + a.w[i].na) + (i + 1 < a.w.size() ? " " : "");
    }
    s += "\r\n\r\n";
  }
  return s;
}
static string leesbaar_rtf(const vector<Lal> &v, bool kijk = false) {
  string s = string("{\\rtf1\\ansi\\ansicpg1252\\deff0\\uc1{\\fonttbl{\\f0\\froman Times New Roman;}}"
                    "{\\colortbl;\\red192\\green0\\blue0;\\red120\\green120\\blue120;}\\paperw11906\\paperh16838\\margl1417\\margr1417\\margt1417\\margb1417\\f0") +
             (kijk ? "\\fs28\r\n" : "\\fs24\r\n");
  for (auto &a : v) {
    s += a.titel ? "\\pard\\qc\\sb120\\sa120\\b " : "\\pard\\ql\\sa140\\sl288\\slmult1 ";
    for (size_t i = 0; i < a.w.size(); i++) {
      const Lw &x = a.w[i];
      if (i) s += ' ';
      if (x.blad && !kijk) s += "{\\cf2\\fs16 [" + std::to_string(x.blad) + "]} ";
      const string t = rtf(x.voor + x.w + x.na);
      s += x.z < TWIJFEL ? "{\\cf1 " + t + "}" : t;
    }
    s += a.titel ? "\\b0\\par\r\n" : "\\par\r\n";
  }
  return s + "}";
}
