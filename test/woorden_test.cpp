// Controleert de omzetting van oude naar hedendaagse spelling.
#include <fstream>
#include <iostream>
#include <sstream>
#include "spelling.h"
int main(int n, char **a) {
  std::ifstream f(n > 1 ? a[1] : "data/woorden.txt", std::ios::binary);
  std::stringstream s;
  s << f.rdbuf();
  Spelling sp;
  if (!sp.laad(s.str())) { std::cerr << "woordenlijst ontbreekt\n"; return 1; }
  const char *t[][3] = {  // gelezen, zoals in het boek, nu
      {"ghebroken", "ghebroken", "gebroken"}, {"hy", "hy", "hij"}, {"soo", "soo", "zo"}, {"ende", "ende", "en"},
      {"verlossinghe", "verlossinghe", "verlossing"}, {"salicheydt", "salicheydt", "zaligheid"}, {"wesen", "wesen", "wezen"},
      {"menschen", "menschen", "mensen"}, {"yy", "hy", "hij"}, {"tn", "in", "in"}, {"weereldt", "weereldt", "wereld"}};
  int fout = 0;
  for (auto &r : t) {
    std::string g, m;
    sp.woord(r[0], g, m);
    if (g != r[1] || m != r[2]) std::cerr << r[0] << ": " << g << " / " << m << ", verwacht " << r[1] << " / " << r[2] << "\n", fout++;
  }
  if (!Spelling::is_latijn({"gallia", "est", "omnis", "divisa", "in", "partes", "tres"})) std::cerr << "Latijn niet herkend\n", fout++;
  if (Spelling::zichzelf("sijn", "selven") != "zichzelf" || !Spelling::zichzelf("hy", "selve").empty()) std::cerr << "zichzelf\n", fout++;
  if (!Spelling::tegenwoordig({"die", "is", "ende", "gaet"}) || Spelling::tegenwoordig({"god", "sach", "ende", "was"})) std::cerr << "tijd\n", fout++;
  std::cout << (fout ? "FOUT" : "goed") << "\n";
  return fout != 0;
}
