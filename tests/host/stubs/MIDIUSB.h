#pragma once
#include <vector>
#include <deque>
#include "Arduino.h"
struct midiEventPacket_t { uint8_t header, byte1, byte2, byte3; };
struct FakeMidi {
  std::deque<midiEventPacket_t> in; std::vector<midiEventPacket_t> out;
  midiEventPacket_t read(){ if(in.empty()) return {0,0,0,0}; auto p=in.front(); in.pop_front(); return p; }
  void sendMIDI(midiEventPacket_t p){ out.push_back(p); }
  void flush(){}
};
extern FakeMidi MidiUSB;
