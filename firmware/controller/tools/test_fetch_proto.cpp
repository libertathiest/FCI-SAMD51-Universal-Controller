// Host test of the PC fetch commands (src/fetch_proto.cpp) on the fake flash of dump_store.
//   cd firmware/controller && c++ -std=c++11 -Wall -DDUMP_STORE_HOST -Isrc tools/test_fetch_proto.cpp src/fetch_proto.cpp src/dump_store.cpp -o /tmp/test_fp && /tmp/test_fp
#include "fetch_proto.h"
#include <stdio.h>
#include <string.h>
#include <string>
namespace dump_store { extern uint8_t g_flash[]; }
using namespace dump_store;
static int fails = 0;
#define CHECK(cond, ...) do { bool ok_ = (cond); printf("%s ", ok_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)
struct G { int k; };
static void gen(Sink sink, void *sc, void *gc) { char b[80]; int k = ((G *)gc)->k; for (int i = 0; i < 60; i++) { int n = snprintf(b, sizeof b, "%d,Param%d,%d.%07d\r\n", i, i, k, i); sink(sc, b, n); } }
static void collect(void *c, const char *t, size_t n) { ((std::string *)c)->append(t, n); }
static std::string run(const char *line, bool *isCmd = nullptr) { std::string s; bool r = fetch_proto::handle(line, collect, &s, "0.1.0 Oct 21 2026"); if (isCmd) *isCmd = r; return s; }
static std::string expected(int k) { std::string s; G g = { k }; gen(collect, &s, &g); return s; }

int main() {
  memset(g_flash, 0xFF, 8 * 8192);
  CHECK(run("PING") == "FCI-UC 0.1.0 Oct 21 2026\r\n", "PING -> firmware line");
  CHECK(run("list") == "LIST 0\r\nEND\r\n", "LIST on an empty store (case does not matter)");
  CHECK(run("GET 1") == "ERR no such file\r\n", "GET on an empty store -> error");
  for (int k = 1; k <= 3; k++) { G g = { k }; char ser[16]; snprintf(ser, sizeof ser, "65063%d", k); save(ser, k == 2 ? "2026-10-21 12:00:00" : "clock not set", gen, &g); }
  std::string l = run("LIST");
  CHECK(l.compare(0, 8, "LIST 3\r\n") == 0 && l.find("3\t650633\tclock not set\t") != std::string::npos && l.find("2\t650632\t2026-10-21 12:00:00\t") != std::string::npos, "LIST shows 3 files, tab separated");
  CHECK(l.find("3\t") < l.find("2\t") && l.find("2\t") < l.find("1\t") && l.substr(l.size() - 5) == "END\r\n", "newest first, ends with END");
  std::string g2 = run("GET 2"); size_t exp = expected(2).size();
  char head[40]; snprintf(head, sizeof head, "FILE 2 %zu\r\n", exp);
  CHECK(g2.compare(0, strlen(head), head) == 0 && g2.substr(strlen(head), exp) == expected(2) && g2.substr(strlen(head) + exp) == "\r\nEND\r\n", "GET 2 -> header with the byte count, the exact file, END");
  CHECK(run("GET 99") == "ERR no such file\r\n" && run("GET") == "ERR no such file\r\n" && run("GET abc") == "ERR no such file\r\n", "unknown or missing number -> error, no crash");
  bool isCmd = true; std::string x = run("hello there", &isCmd);
  CHECK(!isCmd && x.empty(), "a line that is not a command sends nothing");
  CHECK(run("  get   3  ").compare(0, 7, "FILE 3 ") == 0, "extra spaces tolerated");
  printf("\n%d failure(s)\n", fails); return fails ? 1 : 0;
}
