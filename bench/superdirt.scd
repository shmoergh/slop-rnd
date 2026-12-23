// Boots the audio server and SuperDirt, listening for Tidal on port 57120.
(
s.options.numBuffers = 1024 * 256;
s.options.memSize = 8192 * 32;
s.options.numWireBufs = 128;
s.options.maxNodes = 1024 * 32;
s.options.numOutputBusChannels = 2;
s.options.numInputBusChannels = 0;
s.waitForBoot {
	~dirt = SuperDirt(2, s);
	~dirt.loadSoundFiles;
	s.sync;
	~dirt.start(57120, 0 ! 12);

	// Bench controls, sent by bench.py.
	OSCdef(\benchRecord, { |msg|
		s.recSampleFormat = "int16";
		s.record(msg[1].asString, numChannels: 2);
	}, '/bench/record');
	OSCdef(\benchStop, { s.stopRecording }, '/bench/stop');
	OSCdef(\benchCpu, {
		"BENCH_CPU avg % peak %".format(s.avgCPU.round(0.1), s.peakCPU.round(0.1)).postln;
	}, '/bench/cpu');

	File.use("/tmp/superdirt-ready", "w", { |f| f.write("ready") });
	"SUPERDIRT_READY".postln;
};
s.latency = 0.3;
)
