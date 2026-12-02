#pragma once
#include "Arduino.h"
struct FakeEEPROM { uint8_t mem[1024]; int writes=0; FakeEEPROM(){memset(mem,0xFF,sizeof mem);}
  uint8_t read(int a){return mem[a];} void update(int a,uint8_t v){ if(mem[a]!=v){mem[a]=v;writes++;} } };
extern FakeEEPROM EEPROM;
