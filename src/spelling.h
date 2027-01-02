// Oude Nederlandse spelling (ca. 1550-1850) naar hedendaagse spelling.
// Vaste regels en een woordenlijst; geen internet. Zinsbouw en woordkeus veranderen niet.
#pragma once
#include <algorithm>
#include <cstring>
#include <map>
#include <mutex>
#include <queue>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

class Spelling {
  typedef std::string S;
  S lijst;                                 // gesorteerd: "woord cijfer\n"
  std::unordered_map<S, S> vast;           // hele woorden
  struct Regel { const char *van, *naar; float prijs; char plek; };  // plek: ^ begin, $ eind, - overal
  std::unordered_map<S, std::pair<S, float>> geheugen;
  std::mutex slot;

  static const std::vector<Regel> &regels() {
    static const std::vector<Regel> r = {
      {"gh","g",.1f,'-'}, {"ck","k",.1f,'-'}, {"ae","aa",.1f,'-'}, {"ae","a",.15f,'-'}, {"uy","ui",.1f,'-'}, {"uij","ui",.1f,'-'},
      {"ey","ei",.1f,'-'}, {"ey","ij",.8f,'-'}, {"y","ij",.15f,'-'}, {"y","i",.2f,'-'}, {"ij","i",.8f,'-'}, {"ij","ei",1.1f,'-'},
      {"dt","d",.1f,'-'}, {"dt","t",.2f,'-'}, {"sch","s",.3f,'-'}, {"s","z",.25f,'^'}, {"s","z",.5f,'-'}, {"z","s",.8f,'^'},
      {"oo","o",.25f,'-'}, {"ee","e",.25f,'-'}, {"aa","a",.3f,'-'}, {"uu","u",.25f,'-'}, {"ue","u",.3f,'-'}, {"ue","uu",.3f,'-'},
      {"ph","f",.4f,'-'}, {"th","t",.25f,'-'}, {"c","k",.35f,'-'}, {"qu","kw",.3f,'-'}, {"x","ks",.4f,'-'}, {"ch","g",.4f,'-'}, {"g","ch",.7f,'-'},
      {"cx","ks",.3f,'-'}, {"inghe","ing",.2f,'$'}, {"inge","ing",.3f,'$'}, {"isse","is",.3f,'$'}, {"e","",.7f,'$'}, {"en","",1.5f,'$'}, {"t","d",.6f,'$'},
      {"d","t",.6f,'$'}, {"ts","ds",.4f,'$'}, {"ts","d",.6f,'$'}, {"dts","ds",.2f,'$'}, {"t","dt",.6f,'$'}, {"te","de",.9f,'$'},
      {"v","f",.9f,'$'}, {"eer","aar",.8f,'-'}, {"er","ar",1.1f,'-'}, {"ei","e",1.2f,'-'}, {"ie","i",.7f,'-'}, {"i","ie",.7f,'-'},
      {"oi","oo",.6f,'-'}, {"oey","oei",.1f,'-'}, {"ay","aai",.3f,'-'}, {"aey","aai",.1f,'-'}, {"oy","ooi",.2f,'-'}, {"ooy","ooi",.1f,'-'},
      {"au","ou",.9f,'-'}, {"ou","au",1.f,'-'}, {"eu","u",1.2f,'-'}, {"ll","l",.8f,'$'}, {"ff","f",.4f,'$'}, {"ss","s",.4f,'$'}, {"nn","n",.5f,'$'},
      {"sz","s",.3f,'-'}, {"vv","w",.3f,'-'}, {"uw","uw",.1f,'-'}, {"-","",.1f,'-'}, {"tt","t",.7f,'-'}, {"pp","p",.8f,'-'}, {"nd","n",1.3f,'$'}, {"den","de",.6f,'$'}, {"ff","f",.4f,'-'}, {"gee","ge\u00eb",.3f,'^'},
      {"mb","m",.6f,'$'}, {"mpt","mt",.4f,'$'}, {"ght","cht",.3f,'-'}, {"cht","gt",.45f,'$'}, {"veer","vaar",.5f,'-'}, {"weer","waar",.6f,'-'},
      {"i","j",.3f,'^'}, {"v","u",.7f,'^'}, {"u","v",.7f,'-'}, {"lijck","lijk",.05f,'-'}, {"chlijck","glijk",.1f,'-'}, {"cheyt","gheid",.1f,'-'}, {"cheydt","gheid",.1f,'-'}, {"heyt","heid",.05f,'$'}, {"heydt","heid",.05f,'$'}, {"heijt","heid",.1f,'$'}};
    return r;
  }

  // Lettervergissingen bij het lezen van gotische druk.
  static const std::vector<Regel> &vergissingen() {
    static const std::vector<Regel> r = {
      {"f","s",.8f,'-'}, {"p","y",.8f,'-'}, {"y","p",.8f,'-'}, {"y","v",1.f,'^'}, {"nu","mi",.9f,'-'}, {"tu","in",.9f,'^'}, {"2","r",.2f,'-'}, {"!","r",.2f,'-'}, {"?","r",.2f,'-'}, {"z","r",.9f,'-'}, {"y","r",1.3f,'-'}, {"e","r",1.5f,'-'},
      {"ff","ss",.8f,'-'}, {"fl","ss",1.1f,'-'}, {"n","u",1.3f,'-'}, {"u","n",1.3f,'-'}, {"c","e",1.2f,'-'}, {"k","r",1.1f,'^'}, {"r","k",1.3f,'^'},
      {"v","y",1.1f,'-'}, {"yp","y",.6f,'-'}, {"py","y",.6f,'-'}, {"m","in",1.5f,'-'}, {"in","m",1.5f,'-'}, {"b","h",1.4f,'-'}, {"b","v",1.4f,'^'}, {"l","t",1.5f,'-'},
      {"i","l",1.5f,'-'}, {"0","o",.3f,'-'}, {"1","i",.3f,'-'}, {"o","d",1.6f,'^'}, {"s","",1.f,'$'}, {"ys","s",1.f,'-'}};
    return r;
  }

  int rang(const S &w) const {  // -1 = onbekend, anders 0 (zeldzaam) - 9 (heel gewoon)
    size_t a = 0, b = lijst.size();
    while (a < b) {
      size_t m = (a + b) / 2, l = lijst.rfind('\n', m ? m - 1 : 0);
      l = (m == 0 || l == S::npos) ? 0 : l + 1;
      size_t sp = lijst.find(' ', l), e = lijst.find('\n', l);
      if (e == S::npos) return -1;
      int c = lijst.compare(l, sp - l, w);
      if (!c) return lijst[sp + 1] - '0';
      if (c < 0) a = e + 1; else b = l;
    }
    return -1;
  }

  template <class F> static void pas_toe(const S &w, const std::vector<Regel> &rs, F f) {
    for (auto &r : rs) {
      size_t n = strlen(r.van);
      if (r.plek == '^') { if (!w.compare(0, n, r.van) && w.size() > n) f(S(r.naar) + w.substr(n), r.prijs); }
      else if (r.plek == '$') { if (w.size() > n + 1 && !w.compare(w.size() - n, n, r.van)) f(w.substr(0, w.size() - n) + r.naar, r.prijs); }
      else for (size_t p = 0; (p = w.find(r.van, p)) != S::npos; p++) f(w.substr(0, p) + r.naar + w.substr(p + n), r.prijs);
    }
  }

  // Goedkoopste reeks regels die op een bestaand woord uitkomt.
  bool zoek(const S &w, S &beste, float &prijs, float max_prijs = 2.6f) const {
    auto v = vast.find(w);
    if (v != vast.end()) { beste = v->second; prijs = 0; return true; }
    typedef std::pair<float, S> K;
    std::priority_queue<K, std::vector<K>, std::greater<K>> rij;
    std::set<S> klaar;
    rij.push({0, w});
    float top = 1e9f;
    for (int stappen = 0; !rij.empty() && stappen < 5000;) {
      K k = rij.top(); rij.pop();
      if (k.first > max_prijs || k.first - .1f > top) break;
      if (!klaar.insert(k.second).second) continue;
      stappen++;
      int r = rang(k.second);
      if (r >= 0) {
        float s = k.first + (9 - r) * .13f;  // gewone woorden gaan voor
        if (s < top) top = s, beste = k.second, prijs = k.first;
      }
      pas_toe(k.second, regels(), [&](const S &n, float p) { if (n.size() > 1 && !klaar.count(n)) rij.push({k.first + p, n}); });
    }
    return top < 1e8f;
  }

  static S zeker(S w) {  // onbekend woord: alleen de regels die bijna altijd kloppen
    static const char *R[][2] = {{"lijck","lijk"},{"heydt","heid"},{"heyt","heid"},{"gh","g"},{"ck","k"},{"aey","aai"},{"ae","aa"},{"uy","ui"},{"oey","oei"},{"ooy","ooi"},{"ey","ei"},{"y","ij"},{"dt","d"}};
    for (auto &r : R) for (size_t p = 0; (p = w.find(r[0], p)) != S::npos; p += strlen(r[1])) w.replace(p, strlen(r[0]), r[1]);
    return w;
  }

 public:
  bool klaar() const { return !lijst.empty(); }
  bool laad(S woorden) {
    lijst = std::move(woorden);
    static const char *V =
      "ende en|en en|soo zo|so zo|sooveel zoveel|alsoo alzo|also alzo|oock ook|ooc ook|hy hij|sy zij|zy zij|wy wij|gy gij|ghy gij|ghij gij|my mij|by bij|ick ik|ic ik|"
      "ofte of|vande van de|vanden van den|inde in de|inden in den|opde op de|opden op den|totte tot de|totten tot den|aende aan de|aenden aan den|"
      "voorde voor de|metten met den|mette met de|uytten uit den|uytte uit de|byden bij den|byde bij de|dese deze|desen dezen|deser dezer|"
      "daer daar|waer waar|haer haar|hare haar|haren haar|haerder haar|haere haar|sijn zijn|sijne zijn|sijnen zijn|sijns zijns|syn zijn|syne zijn|synen zijn|zijne zijn|zijnen zijn|"
      "jae ja|neen nee|geene geen|gheen geen|gheene geen|geenen geen|gheenen geen|een een|eene een|eenen een|eens eens|de de|te te|het het|dat dat|die die|is is|"
      "wert werd|wiert werd|wierdt werd|wierden werden|wort wordt|wordt wordt|worden worden|werden werden|zijt zijt|zynde zijnde|sijnde zijnde|zijnde zijnde|"
      "mensche mens|menschen mensen|mensch mens|sonde zonde|sonden zonden|sondigen zondigen|gesondicht gezondigd|ghesondicht gezondigd|sondaer zondaar|sondaers zondaars|"
      "god god|godt god|gode god|godts gods|gods gods|goddelijck goddelijk|heere heere|heeren heeren|heer heer|christi christus|jesus jezus|jesu jezus|christo christus|"
      "herte hart|herten harten|hert hart|sulcke zulke|sulcken zulke|sulck zulk|sulcks zulks|welcke welke|welcken welke|welck welk|elck elk|elcke elke|"
      "sal zal|sullen zullen|soude zou|souden zouden|sult zult|wilde wilde|wille wille|sien zien|siet ziet|sach zag|saghen zagen|seyde zei|seyden zeiden|seght zegt|segghen zeggen|seggen zeggen|"
      "seer zeer|selve zelf|selven zelf|selfs zelfs|sich zich|sonder zonder|sin zin|altijt altijd|altijdt altijd|altijts altijd|altijdts altijd|altoos altoos|noyt nooit|oyt ooit|noch nog|"
      "nochte noch|weereldt wereld|werelt wereld|werelts werelds|hebt hebt|heeft heeft|hadde had|hadden hadden|gaet gaat|gaen gaan|staet staat|staen staan|doen doen|laet laat|laten laten|"
      "somtijdts somtijds|somtijts somtijds|somtyts somtijds|nae naar|na naar|ter ter|der der|des des|den den|ten ten|eer eer|dan dan|alle alle|als als|doch doch|wat wat|onse onze|onsen onze|"
      "ons ons|u u|uwe uw|uwen uw|uyt uit|wt uit|wten uit den|goet goed|quaet kwaad|quade kwade|broot brood|doot dood|heylighe heilige|heylige heilige|heyligen heiligen|"
      "helle hel|eewigh eeuwig|eeuwighe eeuwige|vloeck vloek|perijckel perikel|perijckelen perikelen|ware ware|liete liete|vergave vergave|aerde aarde|hemel hemel|geest geest|gheest geest|"
      "leven leven|besmettende besmettende|kennisse kennis|verlossinghe verlossing|verlossinge verlossing|zyn zijn|syde zijde|tijdt tijd|tijt tijd|tyt tijd|heyl-meester heelmeester|heylmeester heelmeester|"
      "misdadighe misdadige|gantsch gans|gantsche ganse|gansch gans|gansche ganse|natueren nature|nature nature|overtredet overtreedt|moordadige moorddadige|ginck ging|gingh ging|ginghen gingen|vingh ving|hingh hing|ontfingh ontving|ontfangen ontvangen|ontfanghen ontvangen|yegelick iegelijk|yegelijck iegelijk|iegelick iegelijk|yeghelick iegelijk|yeder ieder|yemant iemand|yemandt iemand|niemant niemand|niemandt niemand|yet iets|yets iets|niet niet|nederliggen neerliggen|sachtkens zachtjes|sachtkins zachtjes|sone zoon|soon zoon|straffe straf|verderve verderve|hebbe hebbe|eenichgeboren eniggeboren|eenigh enig|eenige enige|eenighe enige|quaet kwaad|voorgaenden voorgaanden|voorgaende voorgaande|navolgenden navolgenden|volgenden volgenden|hoofdelinghe hoofdelings|hoofdelinge hoofdelings|reede reeds|moordadighe moorddadige|deghe dege|grooten grote|groote grote|groot groot|heyr heir|sulcx zulks|verde ver|bestaet bestaat|teghen tegen|tegen tegen|hun hun|hen hen|meer meer|maer maar|daerom daarom|waerom waarom|hier hier|alhier alhier|";
    S s = V;
    for (size_t p = 0, e; (e = s.find('|', p)) != S::npos; p = e + 1) {
      S d = s.substr(p, e - p);
      size_t k = d.find(' ');
      vast.emplace(d.substr(0, k), d.substr(k + 1));
    }
    return !lijst.empty();
  }

  // w: kleine letters. gezien = zoals het in het boek staat (leesfout hersteld), nu = hedendaags.
  // Geeft terug hoe zeker: 2 gewoon, 1 leesfout hersteld, 0 onbekend.
  int woord(const S &w, S &gezien, S &nu) {
    gezien = nu = w;
    static const std::map<S, S> KORT = {{"yy","hy"},{"yp","hy"},{"hp","hy"},{"bp","by"},{"sp","sy"},{"gp","gy"},{"wp","wy"},{"mp","my"},{"tu","in"},{"tn","in"},{"iu","in"}};
    auto kort = KORT.find(w);  // korte woorden die bij gotische druk altijd zo misgaan
    if (kort != KORT.end()) { S x; woord(kort->second, x, nu); gezien = kort->second; return 2; }
    {
      std::lock_guard<std::mutex> g(slot);
      auto i = geheugen.find(w);
      if (i != geheugen.end()) {
        size_t t = i->second.first.find('\t');
        gezien = i->second.first.substr(0, t);
        nu = i->second.first.substr(t + 1);
        return int(i->second.second);
      }
    }
    int uit = 0;
    float p;
    S b;
    if (w.size() > 24) uit = 0;
    else if (zoek(w, b, p) && p <= .5f) nu = b, uit = 2;
    else {
      // Vergezocht of onbekend: misschien is er een letter verkeerd gelezen.
      const bool kon = !b.empty();
      const float eigen = kon ? p + (9 - std::max(0, rang(b))) * .13f - .3f : 2.9f;
      float top = eigen;
      auto probeer = [&](const S &v, float prijs) {
        S c; float q;
        if (v.size() > 1 && prijs < top && zoek(v, c, q, 1.6f)) {
          float t = prijs + q + (vast.count(v) ? 0 : (9 - std::max(0, rang(c))) * .13f);
          if (t < top) top = t, gezien = v, nu = c;
        }
      };
      if (w.size() > 1) pas_toe(w, vergissingen(), [&](const S &v, float q) {
        probeer(v, q);
        if (q < .5f || (q < 1 && w.size() < 14)) pas_toe(v, vergissingen(), [&](const S &v2, float q2) { if (q2 < 1) probeer(v2, q + q2); });
      });
      if (!kon && w.size() > 5) for (size_t k = 2; k + 2 <= w.size(); k++) {  // twee woorden aan elkaar gelezen
        S l = w.substr(0, k), r = w.substr(k), cl, cr; float a, c;
        static const std::set<S> EIND = {"lijck","lijk","lyck","lijcke","lijcken","heyt","heydt","heid","inghe","inge","elinghe","nisse","schap","schappe","achtigh","achtig"};
        if (EIND.count(r)) continue;
        if ((k < 4 && !vast.count(l)) || (w.size() - k < 4 && !vast.count(r))) continue;
        if (zoek(l, cl, a, .8f) && zoek(r, cr, c, .8f)) {
          float t = 1.2f + a + c + (18 - std::max(0, rang(cl)) - std::max(0, rang(cr))) * .1f;
          if (t < top) top = t, gezien = l + " " + r, nu = cl + " " + cr;
        }
      }
      if (top < eigen) uit = 1;
      else gezien = w, nu = kon ? b : zeker(w), uit = kon ? 2 : 0;
    }
    std::lock_guard<std::mutex> g(slot);
    if (geheugen.size() < 200000) geheugen[w] = {gezien + "\t" + nu, float(uit)};
    return uit;
  }

  int rangorde(const S &w) const { return rang(w); }
  std::unordered_map<S, int> boekwoorden;  // hoe vaak elk woord in dit boek voorkomt
  // Een onbekend woord dat telkens terugkomt is een naam of vakwoord, geen leesfout.
  bool vaak(const S &w) const { auto i = boekwoorden.find(w); return w.size() > 3 && i != boekwoorden.end() && i->second >= 4; }
  // Een heel gewoon woord, ook zonder dat er iets aan veranderd hoeft te worden.
  bool gewoon(const S &w) const { return vast.count(w) || rang(w) >= 5; }
  bool is_vast(const S &w) const { return vast.count(w) > 0; }
  // Welke versierde beginletter hoort voor deze rest? 0 als dat niet te zeggen is.
  char beginletter(const S &rest) const {
    char beste = 0; int top = 2;
    for (char c = 'a'; c <= 'z'; c++) {
      int p = vast.count(c + rest) ? 10 : rang(c + rest);
      if (p > top) top = p, beste = c;
    }
    return beste;
  }

  static bool in(const S &w, const char *lijst) {  // lijst: " een twee drie "
    return !w.empty() && strstr(lijst, (" " + w + " ").c_str()) != nullptr;
  }
  // Vertelt deze alinea in de tegenwoordige tijd? "Wert" betekent dan wordt, anders werd.
  static bool tegenwoordig(const std::vector<S> &ws) {
    int nu = 0, toen = 0;
    for (auto &w : ws) {
      nu += in(w, " is heeft hebben wort wordt worden gaet gaat kent weet moet moeten kan konnen sal zal sullen siet doet staet staat seght spreeckt leert wil willen ");
      toen += in(w, " was waren had hadde hadden sach zag saghen seyde zeide seyden ginck ging gingen quam quamen sprack antwoorde dede deden stont nam gaf riep ");
    }
    return nu > toen;
  }
  // "sijn selven" is zichzelf. Leeg als het niet bij elkaar hoort.
  static S zichzelf(const S &voor, const S &w) {
    if (!in(w, " selven zelven ")) return "";
    if (in(voor, " sijn zijn syn hun haer haar hem sich zich ")) return "zichzelf";
    if (in(voor, " my mij ")) return "mijzelf";
    if (voor == "u") return "uzelf";
    if (voor == "ons") return "onszelf";
    return "";
  }

  static bool is_latijn(const std::vector<S> &ws) {
    static const std::set<S> L = {"et","est","non","qui","quod","quae","quæ","cum","ad","ut","ex","per","sed","aut","sunt","esse","hoc","enim","autem","ab","pro","nec","si","quam","eius","ejus",
        "deus","dei","deo","deum","dominus","domini","tuum","nos","vos","sicut","ita","atque","ac","sub","inter","quia","ergo","omnes","omnia","omnis","ipse","tres","vel","nobis","vobis","quo"};
    static const std::set<S> N = {"de","het","ende","en","van","dat","die","is","te","een","niet","met","hy","hij","den","der","soo","zo","op","voor","als","maer","maar","daer","door","sijn","zijn","tot","om"};
    int l = 0, n = 0;
    for (auto &w : ws) l += L.count(w), n += N.count(w);
    return l > n && (l >= 2 || ws.size() <= 6);
  }
};
