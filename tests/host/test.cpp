// Host-side test for the firmware: runs the sketch against fake Arduino/MIDIUSB/EEPROM
// and checks the MIDI it sends and the SysEx configuration protocol.
// Build & run:  g++ -std=c++17 -Wall -I tests/host/stubs tests/host/test.cpp -o /tmp/fc_test && /tmp/fc_test
#include <cstdio>
#include <cassert>
#include "Arduino.h"
#include "MIDIUSB.h"
#include "EEPROM.h"
unsigned long fakeMillis=0; int pinLevel[32]; FakeMidi MidiUSB; FakeEEPROM EEPROM;
#include "../../MidiFootcontroller/MidiFootcontroller.ino"

static int fails=0;
#define CHECK(c) do{ if(!(c)){ printf("FAIL line %d: %s\n",__LINE__,#c); fails++; } }while(0)

void tick(int ms=1){ for(int i=0;i<ms;i++){ fakeMillis++; loop(); } }
void press(int b){ pinLevel[BUTTON_PINS[b]]=LOW; tick(40); }
void release(int b){ pinLevel[BUTTON_PINS[b]]=HIGH; tick(40); }
// Host->device sysex, chunked per USB-MIDI spec
void hostSysex(std::vector<uint8_t> m){
  size_t i=0; while(m.size()-i>3){ MidiUSB.in.push_back({0x04,m[i],m[i+1],m[i+2]}); i+=3; }
  size_t r=m.size()-i; MidiUSB.in.push_back({(uint8_t)(0x04+r),m[i],(uint8_t)(r>1?m[i+1]:0),(uint8_t)(r>2?m[i+2]:0)}); tick();
}
std::vector<uint8_t> cmd(uint8_t c, std::vector<uint8_t> d={}){ std::vector<uint8_t> m={0xF0,0x7D,0x46,0x43,c}; m.insert(m.end(),d.begin(),d.end()); m.push_back(0xF7); return m; }
// Reassemble device->host sysex
std::vector<std::vector<uint8_t>> takeSysex(){ std::vector<std::vector<uint8_t>> res; std::vector<uint8_t> cur;
  for(auto&p:MidiUSB.out){ int c=p.header&0xF; int n= c==4||c==7?3: c==6?2: c==5?1:0; uint8_t b[3]={p.byte1,p.byte2,p.byte3};
    for(int k=0;k<n;k++){ if(b[k]==0xF0) cur.clear(); cur.push_back(b[k]); if(b[k]==0xF7) res.push_back(cur);} }
  MidiUSB.out.clear(); return res; }
std::vector<midiEventPacket_t> takeOut(){ auto o=MidiUSB.out; MidiUSB.out.clear(); return o; }

int main(){
  for(int i=0;i<32;i++) pinLevel[i]=HIGH;
  setup();
  // defaults: button 0 -> PC 0 ch1, button 7 -> PC 7
  press(0); auto o=takeOut(); CHECK(o.size()==1 && o[0].header==0x0C && o[0].byte1==0xC0 && o[0].byte2==0);
  release(0); CHECK(takeOut().empty());
  press(7); o=takeOut(); CHECK(o.size()==1 && o[0].byte2==7); release(7); takeOut();
  // bounce shorter than debounce: no event
  pinLevel[2]=LOW; tick(5); pinLevel[2]=HIGH; tick(40); CHECK(takeOut().empty());

  hostSysex(cmd(0x01)); auto s=takeSysex(); CHECK(s.size()==1 && s[0].size()==10 && s[0][4]==0x41 && s[0][5]==2 && s[0][7]==8 && s[0].back()==0xF7);
  hostSysex(cmd(0x02)); s=takeSysex(); CHECK(s.size()==1 && s[0].size()==48 && s[0][5]==1 && s[0][6]==20);

  // New config
  std::vector<uint8_t> c={5 /*ch*/, 30};
  uint8_t btn[8][5]={{5,0,64,127,0},{4,3,11,100,10},{7,0,60,90,0},{8,16,62,80,0},{2,0,0,2,5},{3,0,0,2,5},{6,0,20,99,0},{0,0,0,0,0}};
  for(auto&b:btn) for(int k=0;k<5;k++) c.push_back(b[k]);
  hostSysex(cmd(0x03,c)); s=takeSysex(); CHECK(s.size()==1 && s[0][4]==0x42);
  CHECK(std::vector<uint8_t>(s[0].begin()+5,s[0].end()-1)==c);
  // toggle CC64 on ch5
  press(0); o=takeOut(); CHECK(o.size()==1 && o[0].byte1==0xB4 && o[0].byte2==64 && o[0].byte3==127); release(0); CHECK(takeOut().empty());
  press(0); o=takeOut(); CHECK(o[0].byte3==0); release(0); takeOut();
  // momentary CC11 ch3
  press(1); o=takeOut(); CHECK(o[0].byte1==0xB2 && o[0].byte3==100); release(1); o=takeOut(); CHECK(o.size()==1&&o[0].byte3==10);
  // note momentary
  press(2); o=takeOut(); CHECK(o[0].header==0x09 && o[0].byte1==0x94 && o[0].byte2==60 && o[0].byte3==90);
  release(2); o=takeOut(); CHECK(o[0].header==0x08 && o[0].byte1==0x84);
  // note toggle ch16
  press(3); o=takeOut(); CHECK(o[0].header==0x09 && o[0].byte1==0x9F); release(3); takeOut();
  // PC up range 2..5 from 0 -> 2,3,4,5,2 ; down -> 5? from 2: cur<=lo -> hi=5
  int seq[]={2,3,4,5,2}; for(int v:seq){ press(4); o=takeOut(); CHECK(o.size()==1 && o[0].byte2==v && o[0].byte1==0xC4); release(4); takeOut(); }
  press(5); o=takeOut(); CHECK(o[0].byte2==5); release(5); press(5); o=takeOut(); CHECK(o[0].byte2==4); release(5); takeOut();
  // trigger
  press(6); o=takeOut(); CHECK(o.size()==1 && o[0].byte3==99); release(6); CHECK(takeOut().empty());
  // off
  press(7); CHECK(takeOut().empty()); release(7);

  // monitor events
  hostSysex(cmd(0x05,{1})); press(3); s=takeSysex(); CHECK(s.size()==1 && s[0][4]==0x50 && s[0][5]==3 && s[0][6]==1 && s[0][7]==0);
  release(3); takeOut();
  tick(6000); press(7); s=takeSysex(); CHECK(s.empty()); release(7);

  // note toggle on, then config change sends note off
  press(3); release(3); takeOut();  // toggled on
  hostSysex(cmd(0x03,c)); o=takeOut(); CHECK(o.size()>0 && o[0].header==0x08 && o[0].byte2==62);

  // bad length -> error
  hostSysex(cmd(0x03,{1,2,3})); s=takeSysex(); CHECK(s.size()==1 && s[0][4]==0x7F && s[0][5]==0x03);
  // foreign sysex ignored
  hostSysex({0xF0,0x41,0x10,0x42,0xF7}); CHECK(takeOut().empty());

  // persistence
  memset(&cfg,0,sizeof cfg); loadConfig(); CHECK(cfg.globalChannel==5 && cfg.buttons[1].number==11);
  // sanitize junk
  std::vector<uint8_t> bad(42,127); hostSysex(cmd(0x03,bad)); s=takeSysex(); CHECK(cfg.globalChannel==1 && cfg.buttons[0].mode==0 && cfg.buttons[0].channel==0);
  // factory reset
  hostSysex(cmd(0x04)); s=takeSysex(); CHECK(cfg.buttons[3].mode==1 && cfg.buttons[3].number==3 && cfg.globalChannel==1);
  // reset via held button at boot
  hostSysex(cmd(0x03,c)); takeOut(); pinLevel[2]=LOW; setup(); CHECK(cfg.globalChannel==1); tick(50); CHECK(takeOut().empty()); pinLevel[2]=HIGH; tick(50); takeOut();
  printf(fails? "%d FAILURES\n":"ALL PASSED\n", fails); return fails!=0;
}
