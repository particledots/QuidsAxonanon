// The factory presets: Init and twelve of our own, from calm canons to full chaos. Their names and order are fixed (the Preset
// control's menu).
//
// A preset sets the clock, the source, the two feedback knobs, the notes' range and choice, the voices' switches, octaves and
// velocities, and how they play. It never touches Scale or Key, nor what belongs to the track: the MIDI channels, the CC
// outputs, the zoom. Built like 8-Bit Cyfucked's.

#pragma once

#include "quids/Engine.h"

namespace quids
{
namespace presets
{
    inline constexpr int kNum = 13;
    inline constexpr const char* kNames[kNum] = { "Init", "Plain Canon", "Slow Tide", "Falling Echo", "Soft Fold", "Glass Turns", "Low Loop",
                                                  "Classic Drift", "Under Your Hand", "Five Bar Wheel", "Dice Canon", "Standing Wave", "Giant Axon" };

    inline Settings make (int preset)
    {
        Settings s;                                              // Init: every default
        auto clock = [&s] (int step, int restart, int order = orderModule) { s.step = step; s.restart = restart; s.order = order; };
        auto lfo = [&s] (int shape, int rate, int level, int offset) { s.shape = shape; s.rate = rate; s.level = level; s.offset = offset; };
        auto back = [&s] (int linear, int nonlinear) { s.linear = linear; s.nonlinear = nonlinear; };
        auto notes = [&s] (int choice, int lowest, int range) { s.notes = choice; s.lowest = lowest; s.range = range; };
        auto octaves = [&s] (int a, int b, int c, int d) { s.octave[0] = a; s.octave[1] = b; s.octave[2] = c; s.octave[3] = d; };
        auto velocities = [&s] (int a, int b, int c, int d) { s.velocity[0] = a; s.velocity[1] = b; s.velocity[2] = c; s.velocity[3] = d; };
        switch (preset)
        {
            case 1:  // Plain Canon: no feedback at all; the LFO's tune handed from voice to voice
                clock (step16, restart8); lfo (shapeTriangle, rate5Bars, 100, 0); back (0, 0);
                notes (notesScale, 48, 4); octaves (0, 0, 0, 0); velocities (100, 84, 70, 58);
                break;
            case 2:  // Slow Tide: whole-bar notes of a seventh chord that overlap
                clock (step4, restart16); lfo (shapeSine, rate5Bars, 100, 5); back (45, 0);
                notes (notesSeventh, 36, 5); octaves (0, 1, -1, 0); velocities (66, 60, 72, 56);
                break;
            case 3:  // Falling Echo: Linear alone, each phrase sinking onto the one before
                clock (step16, restart8); lfo (shapeSawDown, rate3Bars, 60, 0); back (65, 0);
                notes (notesScale, 36, 5); octaves (0, 0, 1, 1); velocities (98, 82, 70, 60);
                break;
            case 4:  // Soft Fold: the push just begins to bend the tops
                clock (step8, restart8); lfo (shapeTriangle, rate5Bars, 70, 15); back (65, 25);
                notes (notesScale, 36, 4); octaves (0, 1, 0, 1); velocities (92, 74, 84, 68);
                break;
            case 5:  // Glass Turns: short high sixteenths, every turn struck
                clock (step16, restart4); lfo (shapeSine, rate3Bars, 60, 10); back (60, 45);
                notes (notesTriad, 60, 3); octaves (0, 0, 1, 0); velocities (88, 72, 80, 66);
                s.plays = playsOnTurn; s.lengthPercent = 25;
                break;
            case 6:  // Low Loop: two voices, a bass line that folds back on itself
                clock (step8, restart8); lfo (shapeSine, rate5Bars, 60, 20); back (80, 50);
                notes (notesScale, 36, 2); octaves (0, 0, -1, 0); velocities (104, 90, 100, 90);
                s.on[1] = s.on[3] = false;
                break;
            case 7:  // Classic Drift: every stage moves on every step
                clock (step4, restart8, orderClassic); lfo (shapeSine, rate5Bars, 60, 10); back (70, 35);
                notes (notesSeventh, 36, 4); octaves (0, 1, -1, 0); velocities (82, 70, 88, 64);
                break;
            case 8:  // Under Your Hand: your last key moves the whole pattern
                clock (step16, restart4); s.source = sourceLfoAndKeys; lfo (shapeTriangle, rate3Bars, 40, 0); back (45, 30);
                notes (notesScale, 48, 3); octaves (0, 1, -1, 0); velocities (100, 80, 90, 72);
                break;
            case 9:  // Five Bar Wheel: triplets against a five-bar wave
                clock (step8T, restart16); lfo (shapeSine, rate5Bars, 70, 15); back (85, 45);
                notes (notesScale, 36, 4); octaves (0, 1, 0, -1); velocities (92, 76, 84, 96);
                break;
            case 10: // Dice Canon: a fixed row of random voltages, half remembered
                clock (step16, restart8); s.source = sourceRandom; lfo (shapeSine, rate4Bars, 100, 5); back (45, 30);
                notes (notesScale, 48, 3); octaves (0, 0, 1, -1); velocities (96, 78, 70, 90);
                break;
            case 11: // Standing Wave: a still input; everything that moves is the loop itself
                clock (step8, restart16); lfo (shapeSine, rate4Bars, 0, 22); back (90, 60);
                notes (notesScale, 36, 5); octaves (0, 1, -1, 0); velocities (94, 78, 98, 72);
                break;
            case 12: // Giant Axon: both knobs almost full up, sixteenths, no restart for 32 bars
                clock (step16, restart32); lfo (shapeSine, rate6Bars, 60, 15); back (100, 85);
                notes (notesScale, 36, 5); octaves (0, 1, -1, 0); velocities (100, 84, 104, 80);
                break;
            default: break;
        }
        return s;
    }

    // The preset laid over the present settings: what a preset leaves alone stays.
    inline Settings apply (int preset, const Settings& now)
    {
        Settings s = make (preset);
        s.scale = now.scale;
        s.key = now.key;
        s.ccChannel = now.ccChannel;
        for (int i = 0; i < kVoices; ++i) { s.channel[i] = now.channel[i]; s.ccOn[i] = now.ccOn[i]; s.cc[i] = now.cc[i]; }
        return s;
    }
}
}
