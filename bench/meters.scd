// What the screen shows of the sound: how loud each part is, and the wave
// itself. The UI reads it from the audio server, see ui/meters.hpp.
//   control buses 15600 to 15611   how loud each orbit is
//                 15612            how far the wave has been written
//                 15620 to 15632   set by the UI: how much of each orbit, and of
//                                  everything together, is in the wave
//   buffer 262143                  the last 43 ms of it, 512 points
(
var dirt = ~dirt, server = dirt.server, channels = dirt.numChannels, buffer = 262143, size = 512;
SynthDef(\slop2Meters, {
	var each = dirt.orbits.collect { |o| (In.ar(o.dryBus, channels) + In.ar(o.globalEffectBus, channels)).sum / channels };
	var all = In.ar(0, channels).sum / channels;
	var wave = LPF.ar((each * In.kr(15620, each.size)).sum + (all * In.kr(15632)), 5000);
	var place = Phasor.ar(0, 12000 / SampleRate.ir, 0, size);
	BufWr.ar(wave, buffer, place);
	Out.kr(15600, Amplitude.kr(each, 0.005, 0.25));
	Out.kr(15612, A2K.kr(place))
}).add;
server.sendMsg("/b_alloc", buffer, size, 1);
if(thisThread.isKindOf(Routine)) { server.sync };
Synth(\slop2Meters, nil, RootNode(server), \addToTail);
)
