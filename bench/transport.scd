// Pause, go on and stop, as ui/player.hpp asks for them, and the buses of the
// knobs. A message comes with the moment that it is about. See docs/engine.md.
(
var dirt = ~dirt, server = dirt.server, group = dirt.group.asNodeID;

// Trying a sound works in a pause too, so the last orbit is not in the group
// that stands still.
var apart = {
	var last = dirt.orbits.last;
	server.listSendMsg(["/n_order", 3, group, last.group.asNodeID] ++ last.globalEffects.collect { |x| x.synth.nodeID })
};
var fade = 0.01;                               // against clicks
var until = { |time| (time - thisThread.seconds).max(0) };
var master, stopping;

OSCdef(\slop2Pause, { |msg, time|
	server.sendMsg("/clearSched");             // the notes to come, the UI sends them again later
	server.sendMsg("/n_set", master.nodeID, \open, 0);
	server.sendBundle(until.(time), ["/n_run", group, 0], ["/n_set", master.nodeID, \open, 1])
}, '/slop2/pause');

OSCdef(\slop2Go, { |msg, time|
	var wait = until.(time);
	server.sendBundle((wait - fade).max(0), ["/n_set", master.nodeID, \open, 0]);
	server.sendBundle(wait, ["/n_run", group, 1], ["/n_set", master.nodeID, \open, 1])
}, '/slop2/go');

// Everything goes, also the echoes and the rooms, and is made anew. One orbit
// after the other, as all at once is too much for the audio server. It is done
// before the first note after a start, which comes 120 ms later.
OSCdef(\slop2Stop, {
	server.sendMsg("/clearSched");
	server.sendMsg("/n_set", master.nodeID, \open, 0);
	stopping !? { stopping.stop };
	stopping = fork {
		(fade * 1.2).wait;
		server.sendMsg("/n_run", group, 1);
		dirt.clearFlotsam;
		dirt.orbits.do { |orbit|
			server.sendMsg("/g_freeAll", orbit.group.asNodeID);
			orbit.globalEffects.do { |x| x.synth !? { server.sendMsg("/n_free", x.synth.nodeID) } };
			orbit.initNodeTree;
			0.007.wait
		};
		apart.value;
		server.sendMsg("/n_set", master.nodeID, \open, 1)
	}
}, '/slop2/stop');

// Knobs. The UI sets control buses from 15700 on, whenever a knob is
// turned. Smoothed, so that no steps are heard, they are read from 16000 on.
SynthDef(\slop2Knobs, { Out.kr(16000, Lag.kr(In.kr(15700, 256), 0.012)) }).add;

// The last step before the speakers. SuperDirt has a limiter on every channel
// that delays all sound by 20 ms, and nothing for their sum. This one is for
// the sum, and delays it by 3 ms.
SynthDef(\slop2Master, { |open = 1|
	ReplaceOut.ar(0, Limiter.ar(In.ar(0, dirt.numChannels), 0.98, 0.0015) * VarLag.kr(open, fade))
}).add;
dirt.orbits.do(_.set(\limitertype, 0));
if(thisThread.isKindOf(Routine)) { server.sync };
Synth(\slop2Knobs, nil, RootNode(server), \addToHead);
master = Synth(\slop2Master, nil, RootNode(server), \addToTail);
apart.value;
)
