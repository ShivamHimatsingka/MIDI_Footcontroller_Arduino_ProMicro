#pragma once
#include <stdint.h>
#include <string.h>
#include <algorithm>
using std::min; using std::max;
#define LOW 0
#define HIGH 1
#define INPUT_PULLUP 2
extern unsigned long fakeMillis; extern int pinLevel[32];
inline unsigned long millis(){return fakeMillis;}
inline void delay(unsigned long ms){fakeMillis+=ms;}
inline void pinMode(int,int){}
inline int digitalRead(int p){return pinLevel[p];}
