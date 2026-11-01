#include "fs10_banks.h"
#include <assert.h>
#include <string>
#include <vector>
#include <iostream>
uint32_t clockMs = 1000;
uint32_t millis() { return clockMs; }
using fs10banks::Session;
Session *session;
std::string values[11][fs10banks::COUNT]; // 10 = active RAM
std::vector<std::string> commands;
bool auth, denyRecall, denySave, dropRead, staleOnly, corruptPersist;
void sendCommand(const char *s) {
  commands.push_back(s);
  std::string c(s);
  if (c == "*PASSWD 19113") { auth=true; return; }
  if (c == "*EXIT") {
    if (auth) for(unsigned i=0;i<fs10banks::COUNT;i++) values[0][i]=values[10][i];
    if (corruptPersist) values[0][1]="999";
    auth=false; return;
  }
  if (c.find("*RCL ")==0) {
    int bank=atoi(s+5);
    if(auth && (!denyRecall || bank==0)) for(unsigned i=0;i<fs10banks::COUNT;i++) values[10][i]=values[bank][i];
    return;
  }
  if (c.find("*SAVE ")==0) {
    int bank=atoi(s+6);
    if(auth && !denySave) for(unsigned i=0;i<fs10banks::COUNT;i++) values[bank][i]=values[10][i];
    return;
  }
  if(dropRead) return;
  int bank=-1,item=0;
  if(sscanf(s,"*%d:%d",&bank,&item)!=2) {bank=-1;item=atoi(s+1);}
  unsigned i=0; for(;i<fs10banks::COUNT;i++) if(fs10banks::ITEMS[i]==item) break;
  if(i==fs10banks::COUNT) return;
  std::string val=values[bank<0?10:bank][i];
  // Interleaved wrong-bank and wrong-item responses must never satisfy a read.
  std::string wrong="9:"+std::to_string(item)+">WRONG";
  session->line(wrong.c_str());
  session->line("238>77.8");
  if(staleOnly) return;
  std::string r=(bank<0?"":std::to_string(bank)+":")+std::to_string(item)+">"+val;
  session->line(r.c_str());
}
void reset(Session &s) {
  s=Session(); session=&s; commands.clear();
  auth=denyRecall=denySave=dropRead=staleOnly=corruptPersist=false;
  for(int b=0;b<11;b++) for(unsigned i=0;i<fs10banks::COUNT;i++)
    values[b][i]=i==0?"BANK "+std::to_string(b):std::to_string(b*10+i);
  for(unsigned i=0;i<fs10banks::COUNT;i++) values[10][i]=values[0][i];
}
void runUntil(Session &s, Session::State end) {
  for(int n=0;n<30000 && s.state!=end;n++) {clockMs+=10;s.tick(true,sendCommand);}
  assert(s.state==end);
}
void ready(Session &s) {s.browse(1);runUntil(s,Session::READY);assert(s.currentKnown&&s.targetKnown);}
bool has(const char *c) {for(auto &x:commands) if(x==c)return true;return false;}
int main() {
  Session s;
  reset(s); ready(s); assert(std::string(s.currentId)=="BANK 0" && std::string(s.targetId)=="BANK 1");
  assert(!has("*PASSWD 19113")); // browsing is read only
  s.start(false);runUntil(s,Session::RESULT);assert(s.success);
  for(unsigned i=0;i<fs10banks::COUNT;i++) assert(values[10][i]==values[1][i]&&values[0][i]==values[1][i]);
  assert(has("*RCL 1")&&!has("*SAVE 1")&&!auth);
  reset(s);ready(s);s.start(true);runUntil(s,Session::RESULT);assert(s.success&&has("*SAVE 1")&&!has("*RCL 1")&&!auth);
  for(unsigned i=0;i<fs10banks::COUNT;i++) assert(values[1][i]==values[10][i]);
  reset(s);ready(s);denyRecall=true;s.start(false);runUntil(s,Session::RESULT);
  assert(!s.success&&has("*RCL 0")&&!auth&&values[10][0]=="BANK 0");
  reset(s);ready(s);denySave=true;s.start(true);runUntil(s,Session::RESULT);assert(!s.success&&!auth);
  reset(s);ready(s);dropRead=true;s.start(false);runUntil(s,Session::RESULT);assert(!s.success&&!has("*PASSWD 19113"));
  reset(s);ready(s);staleOnly=true;s.start(true);runUntil(s,Session::RESULT);assert(!s.success&&!has("*SAVE 1"));
  reset(s);ready(s);corruptPersist=true;s.start(false);runUntil(s,Session::RESULT);assert(!s.success);
  reset(s);s.browse(2);s.browse(1);runUntil(s,Session::READY);assert(std::string(s.targetId)=="BANK 1");
  reset(s);ready(s);s.start(false);s.interrupted();assert(s.state==Session::RESULT&&!s.success&&!has("*RCL 1"));
  std::cout<<"PASS: browse, recall, save, rollback, refused save, timeout, wrong-bank replies, persistence failure, reselection, interruption\n";
}
