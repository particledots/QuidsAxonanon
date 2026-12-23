// Quids Axonanon Mapper, for Logic's Scripter (MIDI FX). Version 0.1.0.
//
// Quids Axonanon sends its four stages as 14-bit MIDI CC on MIDI channel 9 (unless you changed it),
// once their lamps under CC OUTPUTS are on:
//   Stage 1   CC 20 (coarse) + CC 52 (fine)
//   Stage 2   CC 21 (coarse) + CC 53 (fine)
//   Stage 3   CC 22 (coarse) + CC 54 (fine)
//   Stage 4   CC 23 (coarse) + CC 55 (fine)
// If you changed a CC number in the plugin, set the same (coarse) number in this script's first settings.
// This script turns them into movements of knobs on any plugin BELOW it on the same channel strip (the instrument, or
// an audio effect).
//
// Setup, once per Mac (and again after each new version of this script):
//   Add Scripter in a MIDI FX slot below Quids Axonanon, click "Open Script in Editor", delete everything, paste this
//   whole file, click "Run Script", close the editor, and in Scripter's preset menu choose "Save As..." and call it
//   "Quids Axonanon Mapper". From then on it is in Scripter's preset menu.
// Per track:
//   Quids Axonanon in a MIDI FX slot, Scripter with the "Quids Axonanon Mapper" preset in a slot below it.
//   For each lane you want: pick a Source, open its Target menu, choose "Learn plug-in parameter" and move the knob
//   you want to modulate. Min and Max set the range the knob will sweep (Max below Min turns it upside down).
//   Need more than 8 lanes? Add a second Scripter with the same preset below the first.
//
// Quids Axonanon's CC messages stop here, so they never reach the instrument. Everything else passes through unchanged:
// the notes, and every other plugin's CC. Two particledots plugins on one track must be set to different MIDI channels
// (they are, unless you change them).

var PluginParameters = [
    { name: "Quids MIDI channel", type: "lin", minValue: 1, maxValue: 16, numberOfSteps: 15, defaultValue: 9 },
    { name: "Stage 1 CC", type: "lin", minValue: 0, maxValue: 31, numberOfSteps: 31, defaultValue: 20 },
    { name: "Stage 2 CC", type: "lin", minValue: 0, maxValue: 31, numberOfSteps: 31, defaultValue: 21 },
    { name: "Stage 3 CC", type: "lin", minValue: 0, maxValue: 31, numberOfSteps: 31, defaultValue: 22 },
    { name: "Stage 4 CC", type: "lin", minValue: 0, maxValue: 31, numberOfSteps: 31, defaultValue: 23 }
];

var LANES = 8;
// This order is fixed: saved lanes keep their source.
var SOURCES = ["Off", "Stage 1", "Stage 2", "Stage 3", "Stage 4"];

for (var lane = 1; lane <= LANES; lane++) {
    PluginParameters.push({ name: "Lane " + lane + " source", type: "menu", valueStrings: SOURCES, defaultValue: 0 });
    PluginParameters.push({ name: "Lane " + lane + " target", type: "target" });
    PluginParameters.push({ name: "Lane " + lane + " min %", type: "lin", minValue: 0, maxValue: 100, numberOfSteps: 1000, defaultValue: 0 });
    PluginParameters.push({ name: "Lane " + lane + " max %", type: "lin", minValue: 0, maxValue: 100, numberOfSteps: 1000, defaultValue: 100 });
}

var FIRST_LANE = 5;                  // the settings before the lanes: the channel and four CC numbers
var ccOf = [-1, 20, 21, 22, 23];     // source -> its coarse CC number; the fine part is 32 higher

function sourceOf(number) {
    for (var s = 1; s <= 4; s++) if (ccOf[s] == number) return s;
    return 0;
}

var channel = 9;
var laneSource = [], laneMin = [], laneMax = [], laneTarget = [], laneLast = [];
var coarse = [0, 0, 0, 0, 0];         // the latest coarse part of each value (index = source)
var ready = false;

for (var i = 0; i < LANES; i++) {
    laneSource.push(0); laneMin.push(0); laneMax.push(1); laneLast.push(-1);
    laneTarget.push("Lane " + (i + 1) + " target");
}

function readAll() {
    channel = Math.round(GetParameter("Quids MIDI channel"));
    for (var s = 1; s <= 4; s++) ccOf[s] = Math.round(GetParameter("Stage " + s + " CC"));
    for (var i = 0; i < LANES; i++) {
        laneSource[i] = Math.round(GetParameter("Lane " + (i + 1) + " source"));
        laneMin[i] = GetParameter("Lane " + (i + 1) + " min %") / 100;
        laneMax[i] = GetParameter("Lane " + (i + 1) + " max %") / 100;
        laneLast[i] = -1;
    }
    ready = true;
}

function ParameterChanged(index, value) {
    if (index == 0) { channel = Math.round(value); return; }
    if (index < FIRST_LANE) { ccOf[index] = Math.round(value); return; }
    var lane = Math.floor((index - FIRST_LANE) / 4), which = (index - FIRST_LANE) % 4;
    if (lane < 0 || lane >= LANES) return;
    if (which == 0) laneSource[lane] = Math.round(value);
    else if (which == 2) laneMin[lane] = value / 100;
    else if (which == 3) laneMax[lane] = value / 100;
    laneLast[lane] = -1;
}

function moveLanes(source, v) {
    for (var lane = 0; lane < LANES; lane++) {
        if (laneSource[lane] != source) continue;
        var x = laneMin[lane] + (laneMax[lane] - laneMin[lane]) * v;
        if (x == laneLast[lane]) continue;
        laneLast[lane] = x;
        var t = new TargetEvent();
        t.target = laneTarget[lane];
        t.value = x;
        t.send();
    }
}

function HandleMIDI(event) {
    if (!ready) readAll();
    if (event instanceof ControlChange && event.channel == channel) {
        var src = sourceOf(event.number);
        if (src > 0) {
            coarse[src] = event.value;              // wait for the fine part
            return;
        }
        src = sourceOf(event.number - 32);
        if (src > 0) {
            moveLanes(src, (coarse[src] * 128 + event.value) / 16383);
            return;
        }
    }
    event.send();
}
