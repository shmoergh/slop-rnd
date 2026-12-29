// Builds the sounds that are drawn in the UI or written as "synth" in the code.
// The UI sends what to build as a flat list, see Patch::description() in
// ui/patch.hpp. Knobs come with every note as numbers from 0 to 1, so a sound
// is built again only when its modules or wires change.
(
var dirt = ~dirt;

// A knob, with everything it follows added.
var dial = { |m, name, movers|
	var d = m[\dials][name];
	var amount = NamedControl.kr(d[\arg], 0.5);
	d[\follows].do { |f| amount = amount + (NamedControl.kr(f[1], 0) * movers[f[0]]) };
	amount = amount.clip(0, 1);
	switch(d[\curve],
		0, { amount.linlin(0, 1, d[\low], d[\high]) },
		1, { amount.linexp(0, 1, d[\low], d[\high]) },
		2, { amount.linlin(0, 1, d[\low], d[\high]).round }
	)
};

// Up, down, wait for the key and out. Short notes still go all the way up.
var envelope = { |get, held, doneAction = 0|
	var a = get.(\attack), d = get.(\decay), s = get.(\sustain), r = get.(\release);
	EnvGen.kr(Env([0, 1, s, s, 0], [a, d, (held - a - d).max(0), r], [0, -3, 0, -3]), doneAction: doneAction)
};

var movers = (
	env: { |get, m, x| envelope.(get, x[\held]) },
	// In step with the bars, whenever the note starts.
	lfo: { |get, m, x|
		var bars = get.(\lfo), phase = (x[\cycle] / bars) + Sweep.kr(0, x[\cps] / bars);
		var turn = phase.frac;
		switch(m[\choices][\shape],
			\tri, { (turn * 4 - 2).abs - 1 },
			\saw, { turn * 2 - 1 },
			\square, { (turn < 0.5) * 2 - 1 },
			\random, { (phase.floor * 78.233).sin * 43758.5453 % 1 * 2 - 1 },
			{ (turn * 2pi).sin }
		)
	},
	drift: { |get, m, x| LFNoise2.kr(x[\cps] / get.(\drift)) }
);

var pitch = { |get, m, x|
	var semitones = 0;
	if(m[\dials][\octave].notNil) { semitones = get.(\octave) * 12 };
	if(m[\dials][\tune].notNil) { semitones = semitones + get.(\tune) };
	if(m[\dials][\detune].notNil) { semitones = semitones + get.(\detune) };
	x[\freq] * semitones.midiratio
};

var sources = (
	saw: { |get, m, x| Saw.ar(pitch.(get, m, x)) },
	pulse: { |get, m, x| Pulse.ar(pitch.(get, m, x), get.(\width)) * 0.8 },
	tri: { |get, m, x| LFTri.ar(pitch.(get, m, x)) },
	sine: { |get, m, x| SinOsc.ar(pitch.(get, m, x)) },
	super: { |get, m, x|
		var freq = pitch.(get, m, x), spread = get.(\spread);
		Mix([-1, -0.62, -0.23, 0, 0.21, 0.64, 1].collect { |by| Saw.ar(freq * (by * spread * 0.6).midiratio) }) * 0.35
	},
	fm: { |get, m, x|
		var freq = pitch.(get, m, x), over = freq * get.(\ratio);
		SinOsc.ar(freq + (SinOsc.ar(over) * over * get.(\depth)))
	},
	noise: { |get, m, x| LPF.ar(WhiteNoise.ar, get.(\colour).linexp(0, 1, 80, 18000)) },
	sample: { |get, m, x|
		var event = dirt.soundLibrary.getEvent(m[\choices][\sample], m[\choices][\n].asInteger);
		var buffer = event !? { event[\bufferObject] };
		if(buffer.isNil) { Silent.ar } {
			var from = get.(\begin) * BufFrames.ir(buffer);
			var rate = BufRateScale.ir(buffer) * pitch.(get, m, x) / 60.midicps;
			var to = get.(\end), speed = rate * SampleRate.ir, passed = Sweep.ar(0, speed);
			// Short fades where it is cut.
			var fades = (((to * BufFrames.ir(buffer)) - from - passed) / (speed * 0.002)).max((to > 0.9999) * 2).clip(0, 1)
				* (passed / (speed * 0.001)).max((from < 1) * 2).clip(0, 1);
			PlayBuf.ar(buffer.numChannels ? 1, buffer, rate, 1, from) * fades
		}
	}
);

// A synth of SuperDirt as it is, but without its output, and without the end of
// it freeing everything. It takes the settings of a part that have no knob here.
var ready = { |get, m, x|
	var func = SynthDescLib.at(m[\kind]).def.func, usual = func.def.prototypeFrame ? [];
	var before = UGen.buildSynthDef.children.size, pan = DirtPan.defaultPanningFunction, sound, added;
	var semitones = if(m[\dials][\octave].notNil) { (get.(\octave) * 12) + get.(\tune) } { 0 };
	var given = (out: 0, pan: 0, freq: x[\played] * semitones.midiratio, speed: x[\speed], accelerate: x[\accelerate],
		sustain: x[\held], cycle: x[\cycle], cps: x[\cps]);
	var args = (func.def.argNames ? []).collect { |name, i|
		if(m[\dials][name].notNil) { get.(name) } { given[name] ?? { NamedControl.kr(name, usual[i] ? 0) } }
	};
	DirtPan.defaultPanningFunction = { |signals, numChannels, pan, mul| signals * mul };
	{ SynthDef.wrap(func, nil, args.asArray) }.protect { DirtPan.defaultPanningFunction = pan };
	added = UGen.buildSynthDef.children.drop(before);
	added.do { |u| if(u.isKindOf(EnvGen)) { u.inputs[4] = 0 } };
	added.select { |u| u.class == Out }.do { |u|
		sound = (sound ? 0) + u.inputs.drop(1).asArray.unbubble;
		UGen.buildSynthDef.children.remove(u)
	};
	sound
};

var effects = (
	lpf: { |in, get, m| if(m[\choices][\slope] == \soft) {
		RLPF.ar(in, get.(\lpf).clip(20, 18000), get.(\res).linexp(0, 1, 1, 0.001))    // as SuperDirt has it
	} { MoogFF.ar(in, get.(\lpf).clip(20, 18000), get.(\res) * 3.6) * (1 + (get.(\res) * 1.2)) } },
	hpf: { |in, get| RHPF.ar(in, get.(\hpf).clip(20, 18000), get.(\res).linexp(0, 1, 1, 0.08)) },
	bpf: { |in, get| BPF.ar(in, get.(\bpf).clip(20, 18000), get.(\res).linexp(0, 1, 1.5, 0.05)) * get.(\res).linlin(0, 1, 1, 2.5) },
	drive: { |in, get| var by = get.(\drive); (in * by.linexp(0, 1, 1, 30)).tanh * by.linlin(0, 1, 1, 0.55) },
	fold: { |in, get| var by = get.(\fold); (in * (1 + (by * 7))).fold2(1) * by.linlin(0, 1, 1, 0.7) },
	crush: { |in, get| in.round(2 ** (1 - get.(\crush))) },
	chorus: { |in, get|
		var by = get.(\chorus), rate = get.(\rate);
		var copies = 3.collect { |i| DelayC.ar(in, 0.05, SinOsc.kr(rate * (1 + (i * 0.17)), i * 2pi / 3).range(0.008, 0.008 + 0.008)) };
		in + (copies.sum * by * 0.6) * (1 - (by * 0.4))
	}
);

var read = { |list|
	var modules = List.new, m, d, i = 0;
	var next = { var v = list[i]; i = i + 1; v };
	var word;
	while { word = next.(); word.notNil and: { word != \end } } {
		switch(word,
			\module, {
				m = (kind: next.(), id: next.(), into: next.(), dials: (), choices: ());
				modules.add(m)
			},
			\choice, { var name = next.(); m[\choices][name] = next.().asSymbol },
			\dial, {
				var name = next.();
				d = (arg: next.(), low: next.(), high: next.(), curve: next.().asInteger, follows: List.new);
				m[\dials][name] = d
			},
			\follow, { d[\follows].add([next.(), next.()]) }
		)
	};
	modules
};

var build = { |name, modules|
	SynthDef(name, { |out, pan = 0, freq = 261.6, speed = 1, held = 0.5, cycle = 0, cps = 0.5, accelerate = 0, sustain = 1|
		var x = (played: freq, speed: speed, accelerate: accelerate, held: held, cycle: cycle, cps: cps, freq: freq * DirtFreqScale.kr(speed, accelerate, sustain));
		var moving = (), inputs = (), sound = nil, last;
		var getter = { |m| { |name| dial.(m, name, moving) } };
		var at = { |role, kind| role[kind] };
		modules.do { |m|
			var get = getter.(m);
			case
			{ movers[m[\kind]].notNil } { moving[m[\id]] = movers.at(m[\kind]).(get, m, x) }
			{ sources[m[\kind]].notNil } {
				var in = sources.at(m[\kind]).(get, m, x) * get.(\level).squared;
				inputs[m[\into]] = (inputs[m[\into]] ? 0) + in
			}
			{ SynthDescLib.at(m[\kind]).notNil and: { effects[m[\kind]].isNil } and: { m[\kind] != \out } } {
				inputs[m[\into]] = (inputs[m[\into]] ? 0) + (ready.(get, m, x) * get.(\level).squared)
			}
			{ effects[m[\kind]].notNil } {
				sound = [sound, inputs[m[\id]]].reject(_.isNil);
				sound = if(sound.isEmpty) { nil } { effects.at(m[\kind]).(sound.sum, get, m) }
			}
			{ m[\kind] == \out } {
				sound = [sound, inputs[m[\id]], DC.ar(0)].reject(_.isNil).sum;
				sound = (LeakDC.ar(sound, 0.9995) / 4).softclip * 7.2 * envelope.(get, held, 2) * get.(\level).squared
			}
		};
		OffsetOut.ar(out, DirtPan.ar(sound, dirt.numChannels, pan))
	}).add
};

// The bing that says that the sound is up: a small bell. Its echoes come from
// SuperDirt's delay, see begin() in ui/play.hpp.
SynthDef(\bing, { |out, pan = 0|
	var sound = [[1, 0.5, 2.6], [2, 0.16, 1.5], [2.76, 0.1, 0.7], [5.4, 0.05, 0.25]].collect { |p|
		SinOsc.ar(1046.5 * p[0], 0, p[1] * EnvGen.kr(Env.perc(0.002, p[2], 1, -5)))
	}.sum;
	Line.kr(0, 0, 2.7, doneAction: 2);
	OffsetOut.ar(out, DirtPan.ar(sound, dirt.numChannels, pan))
}).add;

OSCdef(\slop2Synth, { |msg|
	var name = msg[1], started = Main.elapsedTime;
	try {
		build.(name, read.(msg[2..]));
		"SYNTH % in % ms".format(name, ((Main.elapsedTime - started) * 1000).round(0.1)).postln
	} { |error|
		"SYNTH % FAILED".format(name).postln;
		error.reportError
	}
}, '/slop2/synth');
)
