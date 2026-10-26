// Host test for the Delta R stream (B): heading, rows "216.56, 1123.09" until ENTER, then "menu: >".
//   c++ -std=c++11 -Wall -Isrc tools/test_st51_delta.cpp src/st51_session.cpp src/st51_parse.cpp -o /tmp/test_st51_delta && /tmp/test_st51_delta
#include "st51_session.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
using namespace st51;

static uint32_t clk = 0;
static char pend[512]; static size_t pendN = 0;
static char sentLog[128]; static size_t sentN = 0;
static size_t rd(void *, char *b, size_t max) { size_t n = pendN < max ? pendN : max; memcpy(b, pend, n); pendN -= n; memmove(pend, pend + n, pendN); return n; }
static void wr(void *, const char *b, size_t n) { for (size_t i = 0; i < n && sentN < sizeof sentLog - 1; i++) sentLog[sentN++] = b[i]; sentLog[sentN] = 0; }
static uint32_t nw(void *) { return clk; }
static void feed(const char *t) { size_t n = strlen(t); memcpy(pend + pendN, t, n); pendN += n; }
static int fails = 0;
#define CHECK(c, ...) do { bool ok_ = (c); printf("%s ", ok_ ? "ok  " : "FAIL"); printf(__VA_ARGS__); printf("\n"); if (!ok_) fails++; } while (0)

int main() {
  Session s(Io{ nullptr, rd, wr, nw });
  s.startDelta();
  CHECK(s.op() == Session::OP_DELTA && !strcmp(sentLog, "B\r"), "B sent, stream op active (sent [%s])", sentLog);
  feed("B: Delta_r, Ref_r\r\n\x1b" "T\r216.56, 1123.09    \r216.54, 1123.04    \r216.52, 1123.00    \r");
  for (int i = 0; i < 200; i++) { clk++; s.service(); }
  CHECK(s.delta().rows == 3, "three rows parsed, heading and ESC ignored (%u)", (unsigned)s.delta().rows);
  CHECK(fabsf(s.delta().delta - 216.52f) < 0.005f && fabsf(s.delta().ref - 1123.00f) < 0.005f,
        "latest pair is Delta_r %.2f, Ref_r %.2f", s.delta().delta, s.delta().ref);
  s.stopDelta();
  CHECK(!strcmp(sentLog + strlen(sentLog) - 1, "\r"), "stop sends one ENTER");
  feed("\r\nmenu: >");
  for (int i = 0; i < 200; i++) { clk++; s.service(); }
  CHECK(s.op() == Session::OP_IDLE && s.conn() == Session::C_READY, "back at the menu after the ENTER (op %d conn %d)", (int)s.op(), (int)s.conn());
  printf("\n%d failure(s)\n", fails);
  return fails ? 1 : 0;
}
