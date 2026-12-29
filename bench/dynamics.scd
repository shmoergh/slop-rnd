// Compressor and sidechain of the parts. Each orbit has two more effects of the
// kind that SuperDirt knows, right before its output. They sleep until a note
// asks for them, so a part without them costs nothing, and they stop, pause and
// start again with everything else.
//   control bus 15615   how far the parts that dip are pushed down, 0 to 1
(
var dirt = ~dirt, server = dirt.server, channels = dirt.numChannels, dip = 15615;
var orElse = { |value, usual| Select.kr(value > 0, [usual, value]) };       // without a value there comes a 0

// The part that has "sidechain control" writes down a single number for all the
// others. "sidekey" is another number at every note, and that starts the dip: at
// once, however loud the note is, and exactly as long as "release" says. It stays
// down for the first quarter, and comes back in the rest.
SynthDef("slop2_control" ++ channels, { |dryBus, effectBus, gate = 1, sidekey = 0, siderelease = 0|
	var sound = (In.ar(dryBus, channels) + In.ar(effectBus, channels)).sum * 0.5;
	var long = orElse.(siderelease, 0.25).clip(0.02, 3.5);
	var shape = Env([0, 1, 1, 0], [0.003, long * 0.25, long * 0.75 - 0.003], [\lin, \lin, \sin]);
	Out.kr(dip, EnvGen.kr(shape, (Changed.kr(sidekey) + Impulse.kr(0)) * (sidekey > 0)));
	DirtPause.ar(sound, graceTime: 4);
	EnvGen.kr(Env.asr, gate, doneAction: 2)
}, [\ir, \ir]).add;

// A part turns itself down: by that number, and by how loud it is itself.
SynthDef("slop2_squeeze" ++ channels, { |dryBus, effectBus, gate = 1, compress = 0, compattack = 0, comprelease = 0, sidechain = 0|
	var dry = In.ar(dryBus, channels), wet = In.ar(effectBus, channels), sound = (dry + wet).sum * 0.5;
	var amount = compress.clip(0, 1), most = amount.linlin(0, 1, -12, -36), ratio = amount.linlin(0, 0.25, 0, 0.75);
	var loud = Amplitude.kr(sound, orElse.(compattack, 0.01).clip(0.0005, 1), orElse.(comprelease, 0.15).clip(0.01, 4)).max(0.0001).ampdb;
	var made = (-14 - most).max(0) * ratio * 0.7;          // about as loud as before
	var turn = (made - ((loud - most).max(0) * ratio)).dbamp * (1 - (Lag.kr(In.kr(dip), 0.003) * sidechain.clip(0, 1)));
	ReplaceOut.ar(dryBus, dry * turn);
	ReplaceOut.ar(effectBus, wet * turn);
	DirtPause.ar(sound, graceTime: 4);
	EnvGen.kr(Env.asr, gate, doneAction: 2)
}, [\ir, \ir]).add;

if(thisThread.isKindOf(Routine)) { server.sync };
dirt.orbits.do { |orbit|
	var all = orbit.globalEffects;
	orbit.globalEffects = all.drop(-1) ++ [
		GlobalDirtEffect(\slop2_control, [\sidekey, \siderelease]),
		GlobalDirtEffect(\slop2_squeeze, [\compress, \compattack, \comprelease, \sidechain])
	] ++ all.keep(-1);
	orbit.initNodeTree;
	if(thisThread.isKindOf(Routine)) { 0.007.wait }
};
)
