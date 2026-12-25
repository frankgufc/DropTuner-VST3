#pragma once
#include <array>

// MIDI notes, string 6 -> string 1
struct Tuning { const char* name; std::array<int, 6> midi; };
inline const std::array<Tuning, 10> kTunings {{
    {"E Standard",  {40,45,50,55,59,64}}, {"Eb Standard", {39,44,49,54,58,63}},
    {"D Standard",  {38,43,48,53,57,62}}, {"Drop D",      {38,45,50,55,59,64}},
    {"Drop C#",     {37,44,49,54,58,63}}, {"Drop C",      {36,43,48,53,57,62}},
    {"Drop B",      {35,42,47,52,56,61}}, {"Drop Bb",     {34,41,46,51,55,60}},
    {"Drop A",      {33,40,45,50,54,59}}, {"Drop G",      {31,38,43,48,52,57}} }};

// One shift for the whole signal, taken from strings 5..1.
inline int shiftSemitones(int src, int dst) { return kTunings[dst].midi[1] - kTunings[src].midi[1]; }
// False when string 6 would need a different interval (Standard <-> Drop).
inline bool isExact(int src, int dst) {
    return kTunings[dst].midi[0] - kTunings[src].midi[0] == shiftSemitones(src, dst);
}
