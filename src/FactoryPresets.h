#pragma once
#include <array>
#include <string_view>
namespace ocr::rupture {
struct Preset {
    const char* name;
    float lowPunch, highPunch, body, tight, boost, sizzle, heat, clipDrive, ceiling, width, output;
    int heatMode, clipMode; bool subLock;
};
inline constexpr std::array<Preset, 18> factoryPresets {{
  {"01 / Modern Drum Knock",      48,52,22,25,17,13, 7, 3,-1.0f,100,-7,2,1,true},
  {"02 / Clean Punch",           55,42,13,23,12, 6, 0, 0,-1.0f,100,-5,0,1,true},
  {"808 CRUSH",        38,18,48,42,27, 8, 9, 2,-1.5f,100,-8,1,1,true},
  {"04 / Drill Kick Impact",     67,35,19,54,22,10,12, 5,-1.5f,100,-9,2,0,true},
  {"05 / Snare Crack",           20,88,11,32, 8,35, 8, 2,-1.0f,118,-7,2,1,true},
  {"06 / Crisp Percussion",      13,52,10,10, 7,49, 5, 2,-1.0f,139,-6,1,1,true},
  {"07 / Dusty Boom Bap",        29,37,45,30,13,12,10, 2,-2.0f, 91,-7,1,1,true},
  {"08 / Tape Crunch",          22,30,38,39, 8, 9,15, 4,-2.0f, 96,-9,1,1,true},
  {"09 / Distorted Rage",       44,66,25,56,16,33,20, 9,-2.0f,112,-11,3,0,true},
  {"10 / Wide Percussion Bus",   17,39,16,18, 9,37, 6, 1,-1.0f,157,-7,1,1,true},
  {"11 / Drum Bus Glue",         26,28,36,38,14, 7, 6, 2,-1.0f,103,-6,1,1,true},
  {"12 / Parallel Fire",         65,73,32,45,20,21,14, 6,-1.0f,106,-9,2,1,true},
  {"13 / Clean 808 Bite",        23,10,32,28,12,76, 2, 0,-1.0f,100,-8,0,1,true},
  {"14 / Trunk Blower 808",      30,14,35,30,16,88, 3, 1,-1.5f,100,-9,1,1,true},
  {"15 / 808 Harmonic GRIT",      0, 0, 0, 0, 0,100,0, 0,-1.0f,100,-3,0,1,false},
  {"16 / Sizzle GRIT Isolated", 0,0,0,0,0,75,0,0,-1,100,-6,0,1,false},
  {"17 / Sizzle CRUSH Isolated", 0,0,0,0,0,75,0,0,-1,100,-6,0,1,false},
  {"18 / Sizzle EXCITER Isolated", 0,0,0,0,0,75,0,0,-1,100,-6,0,1,false}
}};
}
